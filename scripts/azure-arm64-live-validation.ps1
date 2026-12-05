#Requires -Version 7.4
<#
.SYNOPSIS
    Creates an ephemeral Entra-only Azure SQL target, runs ARM64 validation,
    and deletes its dedicated resource group and scoped role assignments.
.DESCRIPTION
    Plan is read-only. Run uses the signed-in Azure subscription and GitHub CLI.
    No SQL password, client secret, repository secret, or permanent identity is
    created. Serverless compute/storage can be billed until verified deletion.
    Cleanup recovers a previous interrupted run using its receipt.
#>
[CmdletBinding(SupportsShouldProcess)]
param(
    [ValidateSet('Plan','Run','Cleanup')][string]$Action = 'Plan',
    [string]$SubscriptionId,
    [ValidatePattern('^[a-z0-9-]+$')][string]$Location = 'eastus2',
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9._/-]*$')][string]$Ref = '1.1.0',
    [string]$ReceiptPath,
    [string]$OutputDirectory = (Join-Path $HOME 'sqlsimtools-validation-results')
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$purpose = 'sqlsimtools-arm64-ephemeral'
$repository = 'microsoft/sqlsimtools'

function Invoke-Azure {
    param([string[]]$Arguments)
    $out = & az @Arguments --subscription $SubscriptionId --only-show-errors -o json
    if ($LASTEXITCODE -ne 0) { throw "Azure CLI failed: $($Arguments[0..1] -join ' '). See diagnostics above." }
    if ($out) { ($out -join "`n") | ConvertFrom-Json }
}

function Save-Receipt {
    $receipt | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ReceiptPath -Encoding utf8
}

function Remove-ValidationTarget {
    if ($receipt.purpose -ne $purpose -or $receipt.run_id -notmatch '^[a-f0-9]{32}$' -or
        $receipt.resource_group -ne "rg-sqlsim-arm64-$($receipt.run_id)" -or
        $receipt.server -ne "sqlsim-arm64-$($receipt.run_id)" -or
        $receipt.identity -ne "sqlsim-arm64-$($receipt.run_id)" -or
        $receipt.subscription_id -notmatch '^[0-9a-fA-F-]{36}$') {
        throw 'Invalid receipt; refusing resource deletion.'
    }
    $scope = "/subscriptions/$SubscriptionId/resourceGroups/$($receipt.resource_group)"
    $serverId = "$scope/providers/Microsoft.Sql/servers/$($receipt.server)"
    $groupExists = Invoke-Azure @('group','exists','--name',$receipt.resource_group)
    if ($groupExists) {
        $group = Invoke-Azure @('group','show','--name',$receipt.resource_group)
        if ($group.tags.'sqlsimtools-purpose' -ne $purpose -or $group.tags.'sqlsimtools-run' -ne $receipt.run_id) {
            throw 'Resource group ownership mismatch; refusing deletion.'
        }
        $identityId = "$scope/providers/Microsoft.ManagedIdentity/userAssignedIdentities/$($receipt.identity)"
        $resources = @(Invoke-Azure @('resource','list','--resource-group',$receipt.resource_group))
        foreach ($resource in $resources) {
            if ($resource.id -ne $serverId -and -not $resource.id.StartsWith("$serverId/", [StringComparison]::OrdinalIgnoreCase) -and
                $resource.id -ne $identityId -and -not $resource.id.StartsWith("$identityId/", [StringComparison]::OrdinalIgnoreCase)) {
                throw "Unrelated resource found; refusing group deletion: $($resource.id)"
            }
        }
    }
    if ($receipt.principal_id) {
        $roles = @(Invoke-Azure @('role','assignment','list','--all','--fill-principal-name','false',
            '--assignee-object-id',$receipt.principal_id))
        foreach ($role in $roles) {
            if ($role.scope -ne $scope -and $role.scope -ne $serverId) { throw 'Unexpected identity role scope; refusing deletion.' }
            Invoke-Azure @('role','assignment','delete','--ids',$role.id) | Out-Null
        }
    }
    if ($groupExists) { Invoke-Azure @('group','delete','--name',$receipt.resource_group,'--yes') | Out-Null }
    if (Invoke-Azure @('group','exists','--name',$receipt.resource_group)) { throw 'Resource group deletion was not verified.' }
    if ($receipt.principal_id) {
        $remaining = @(Invoke-Azure @('role','assignment','list','--all','--fill-principal-name','false',
            '--assignee-object-id',$receipt.principal_id))
        if ($remaining.Count) { throw 'Identity role assignments remain after teardown.' }
    }
    $receipt.teardown = 'verified_deleted'
    $receipt.deleted_at = [DateTime]::UtcNow.ToString('o')
    Save-Receipt
    Write-Host 'Verified deletion: dedicated SQL server/database, managed identity/federation, firewall, and scoped RBAC.'
}

if ($Action -eq 'Cleanup') {
    if (-not $ReceiptPath) { throw 'Cleanup requires -ReceiptPath from the original run.' }
    $ReceiptPath = (Resolve-Path -LiteralPath $ReceiptPath).Path
    $receipt = Get-Content -LiteralPath $ReceiptPath -Raw | ConvertFrom-Json -AsHashtable
    if ($SubscriptionId -and $SubscriptionId -ne $receipt.subscription_id) { throw 'Receipt subscription mismatch.' }
    $SubscriptionId = $receipt.subscription_id
    if ($PSCmdlet.ShouldProcess($receipt.resource_group, 'Delete ephemeral validation resources')) { Remove-ValidationTarget }
    return
}

$account = & az account show --only-show-errors -o json
if ($LASTEXITCODE -ne 0) { throw 'Azure CLI sign-in is required.' }
$account = ($account -join "`n") | ConvertFrom-Json
if (-not $SubscriptionId) { $SubscriptionId = $account.id }
$account = Invoke-Azure @('account','show')
$SubscriptionId = $account.id
$editions = @(Invoke-Azure @('sql','db','list-editions','--location',$Location,'--edition','GeneralPurpose',
    '--service-objective','GP_S_Gen5_2'))
if (-not ($editions.supportedServiceLevelObjectives | Where-Object { $_.name -eq 'GP_S_Gen5_2' -and $_.status -eq 'Available' })) {
    throw 'Requested 2-vCore serverless SQL SKU is not available in this subscription/location.'
}
Write-Host "Plan: new dedicated Entra-only Azure SQL server/database in $Location; serverless 0.5-2 vCores, 32 GiB, LRS backup."
Write-Host 'Temporary compute/storage is billable. Run always attempts complete teardown; recover interruptions with Cleanup and its receipt.'
Write-Host 'GitHub OIDC trusts only this repository/branch; no passwords or repository credentials are stored.'
if ($Action -eq 'Plan' -or -not $PSCmdlet.ShouldProcess("new ephemeral SQL target in $Location", 'Provision, run ARM64 live tests, and delete')) { return }

$runId = [guid]::NewGuid().ToString('N')
$runDirectory = Join-Path ($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)) "arm64-$runId"
New-Item -ItemType Directory -Path $runDirectory | Out-Null
$ReceiptPath = Join-Path $runDirectory 'ephemeral-target.json'
$receipt = [ordered]@{
    purpose = $purpose; run_id = $runId; subscription_id = $SubscriptionId
    tenant_id = $account.tenantId; resource_group = "rg-sqlsim-arm64-$runId"
    server = "sqlsim-arm64-$runId"; identity = "sqlsim-arm64-$runId"; database = 'validation'
    ref = $Ref; status = 'running'; teardown = 'pending'; started_at = [DateTime]::UtcNow.ToString('o')
}
Save-Receipt
Write-Host "Recovery receipt: $ReceiptPath"
$cleanupRequired = $false
try {
    $sha = & gh api "repos/$repository/commits/$Ref" --jq '.sha'
    if ($LASTEXITCODE -ne 0 -or $sha -notmatch '^[a-f0-9]{40}$') { throw 'Cannot resolve published source ref.' }
    $receipt.source_commit = $sha
    $oidc = & gh api "repos/$repository/actions/oidc/customization/sub"
    if ($LASTEXITCODE -ne 0) { throw 'Cannot read repository OIDC security configuration.' }
    $oidc = ($oidc -join "`n") | ConvertFrom-Json
    if ($oidc.use_default -ne $true -or $oidc.sub_claim_prefix -notmatch '^repo:[a-zA-Z0-9_.@/-]+$') {
        throw 'Unsupported repository OIDC subject template; refusing to configure speculative trust.'
    }
    $receipt.oidc_subject = "$($oidc.sub_claim_prefix):ref:refs/heads/$Ref"
    if (Invoke-Azure @('group','exists','--name',$receipt.resource_group)) { throw 'Generated resource group already exists; refusing reuse.' }
    $cleanupRequired = $true
    Invoke-Azure @('group','create','--name',$receipt.resource_group,'--location',$Location,
        '--tags',"sqlsimtools-purpose=$purpose","sqlsimtools-run=$runId") | Out-Null
    $identity = Invoke-Azure @('identity','create','--name',$receipt.identity,'--resource-group',$receipt.resource_group,'--location',$Location)
    $receipt.principal_id = $identity.principalId
    $receipt.client_id = $identity.clientId
    Save-Receipt
    Invoke-Azure @('identity','federated-credential','create','--name','github-arm64','--identity-name',$receipt.identity,
        '--resource-group',$receipt.resource_group,'--issuer','https://token.actions.githubusercontent.com',
        '--subject',$receipt.oidc_subject,'--audiences','api://AzureADTokenExchange') | Out-Null
    $server = Invoke-Azure @('sql','server','create','--name',$receipt.server,'--resource-group',$receipt.resource_group,
        '--location',$Location,'--enable-ad-only-auth','--external-admin-principal-type','Application',
        '--external-admin-name',$receipt.identity,'--external-admin-sid',$identity.clientId,'--minimal-tls-version','1.2')
    Invoke-Azure @('sql','server','conn-policy','update','--resource-group',$receipt.resource_group,
        '--server',$receipt.server,'--connection-type','Proxy') | Out-Null
    $groupId = "/subscriptions/$SubscriptionId/resourceGroups/$($receipt.resource_group)"
    Invoke-Azure @('role','assignment','create','--assignee-object-id',$identity.principalId,
        '--assignee-principal-type','ServicePrincipal','--role','Reader','--scope',$groupId) | Out-Null
    Invoke-Azure @('role','assignment','create','--assignee-object-id',$identity.principalId,
        '--assignee-principal-type','ServicePrincipal','--role','SQL Server Contributor','--scope',$server.id) | Out-Null
    Invoke-Azure @('sql','db','create','--resource-group',$receipt.resource_group,'--server',$receipt.server,
        '--name',$receipt.database,'--edition','GeneralPurpose','--family','Gen5','--capacity','2',
        '--compute-model','Serverless','--min-capacity','0.5','--auto-pause-delay','15','--max-size','32GB',
        '--backup-storage-redundancy','Local') | Out-Null
    $policy = Invoke-Azure @('sql','server','ad-only-auth','get','--resource-group',$receipt.resource_group,'--name',$receipt.server)
    if ($policy.azureADOnlyAuthentication -ne $true) { throw 'Entra-only server policy was not verified.' }
    $config = @{
        subscription_id = $SubscriptionId; tenant_id = $receipt.tenant_id; client_id = $identity.clientId
        resource_group = $receipt.resource_group; server = $receipt.server; database = $receipt.database
        run_id = $runId; ref = $Ref
    } | ConvertTo-Json -Compress
    $dispatch = & gh workflow run studio-private-preview.yml --repo $repository --ref $Ref `
        -f arm64_engines_only=true -f "arm64_live_config=$config"
    if ($LASTEXITCODE -ne 0 -or ($dispatch -join "`n") -notmatch '/actions/runs/(\d+)') { throw 'ARM64 workflow dispatch failed or did not return a run ID.' }
    $receipt.github_run = $Matches[1]
    Save-Receipt
    Write-Host "Live runner: https://github.com/$repository/actions/runs/$($receipt.github_run)"
    & gh run watch $receipt.github_run --repo $repository --exit-status --interval 30
    $watchExit = $LASTEXITCODE
    & gh run download $receipt.github_run --repo $repository --name native-arm64-validation --dir (Join-Path $runDirectory 'runner')
    if ($LASTEXITCODE -ne 0) { throw 'Runner evidence download failed.' }
    $log = & gh run view $receipt.github_run --repo $repository --log
    if ($LASTEXITCODE -ne 0) { throw 'Runner log download failed.' }
    [IO.File]::WriteAllLines((Join-Path $runDirectory 'runner\runner.log'), [string[]]$log)
    if ($watchExit -ne 0) { throw 'Native ARM64 live validation did not pass; inspect the retained runner log.' }
    $result = Get-Content -LiteralPath (Join-Path $runDirectory 'runner\arm64-validation.json') -Raw | ConvertFrom-Json
    if ($watchExit -ne 0 -or $result.status -ne 'passed' -or $result.live_status -ne 'passed_scale_excluded' -or
        $result.source_commit -ne $receipt.source_commit -or $result.process_architecture -ne 'Arm64') {
        throw 'Native ARM64 live validation did not pass on the requested source.'
    }
    $receipt.status = 'passed'
} catch {
    $receipt.status = 'failed'
    $receipt.error = $_.Exception.Message
    throw
} finally {
    try { Save-Receipt }
    finally {
        if ($cleanupRequired) {
            try { Remove-ValidationTarget }
            catch {
                $receipt.teardown = 'failed'
                $receipt.teardown_error = $_.Exception.Message
                Save-Receipt
                throw
            }
        }
    }
}

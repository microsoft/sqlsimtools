#Requires -Version 7.4
<#
.SYNOPSIS
    Creates an ephemeral SQL target, runs ARM64 validation,
    and deletes its dedicated resource group and scoped role assignments.
.DESCRIPTION
    Plan is read-only. Run uses the signed-in Azure subscription and GitHub CLI.
    AzureSql uses Entra-only/OIDC. SqlServerVm uses a separate SQL Server 2025
    fixture with a run-only SQL password/GitHub secret, both deleted afterward.
    AzureSqlSqlAuth uses a fresh Azure SQL target with run-only SQL credentials.
    Neither mode changes tenant security policies. Resources are billable.
    Cleanup recovers a previous interrupted run using its receipt.
.PARAMETER RetryCount
    Opt-in native sqlsim ODBC recovery count for SQL-auth fixtures.
    Zero preserves driver defaults; this does not rerun tests.
.PARAMETER RetryDelay
    Seconds between native ODBC recovery attempts, used with RetryCount.
.PARAMETER CompareArchitectures
    Run bounded native x64/ARM64 connection diagnostics instead of live suites,
    against one dedicated AzureSqlSqlAuth target.
.PARAMETER ComputeModel
    Azure SQL General Purpose Gen5 compute: Serverless (0.5-2 vCores) or
    Provisioned (2 vCores). Serverless remains the default.
.PARAMETER ConnectionPolicy
    Azure SQL routing: Proxy (default) or Redirect. Redirect requires outbound
    access to Azure SQL backend ports as well as gateway port 1433.
#>
[CmdletBinding(SupportsShouldProcess)]
param(
    [ValidateSet('Plan','Run','Cleanup')][string]$Action = 'Plan',
    [ValidateSet('AzureSql','SqlServerVm','AzureSqlSqlAuth')][string]$Target = 'AzureSql',
    [string]$SubscriptionId,
    [ValidatePattern('^[a-z0-9-]+$')][string]$Location = 'eastus2',
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9._/-]*$')][string]$Ref = '1.1.0',
    [string]$ReceiptPath,
    [string]$OutputDirectory = (Join-Path $HOME 'sqlsimtools-validation-results'),
    [ValidateRange(0,255)][int]$RetryCount = 0,
    [ValidateRange(1,60)][int]$RetryDelay = 5,
    [switch]$CompareArchitectures,
    [ValidateSet('Serverless','Provisioned')][string]$ComputeModel = 'Serverless',
    [ValidateSet('Proxy','Redirect')][string]$ConnectionPolicy = 'Proxy',
    [ValidateSet('WindowsArm64','MacOSArm64')][string]$RunnerPlatform = 'WindowsArm64',
    [ValidatePattern('^\d+$')][string]$MacOSBuildRun
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$purpose = 'sqlsimtools-arm64-ephemeral'
$repository = 'microsoft/sqlsimtools'
if ($Action -ne 'Cleanup' -and $RunnerPlatform -eq 'MacOSArm64' -and
    ($Target -ne 'AzureSqlSqlAuth' -or -not $MacOSBuildRun -or $CompareArchitectures -or $RetryCount -gt 0)) {
    throw 'macOS Homebrew live validation requires AzureSqlSqlAuth, MacOSBuildRun, no architecture comparison and default retry settings.'
}
if ($Action -ne 'Cleanup' -and $ConnectionPolicy -ne 'Proxy' -and $Target -eq 'SqlServerVm') {
    throw 'Azure SQL connection policy cannot be applied to a SQL Server VM.'
}
if ($Action -ne 'Cleanup' -and $CompareArchitectures -and $Target -ne 'AzureSqlSqlAuth') {
    throw 'Architecture comparison requires a dedicated AzureSqlSqlAuth target.'
}
if ($Action -ne 'Cleanup' -and $RetryCount -gt 0 -and $Target -eq 'AzureSql') {
    throw 'The retry experiment currently requires a SQL-auth fixture target.'
}

function Invoke-Azure {
    param([string[]]$Arguments)
    $out = & az @Arguments --subscription $SubscriptionId --only-show-errors -o json
    if ($LASTEXITCODE -ne 0) { throw "Azure CLI failed: $($Arguments[0..1] -join ' '). See diagnostics above." }
    if ($out) { ($out -join "`n") | ConvertFrom-Json }
}

function Save-Receipt {
    $receipt | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $ReceiptPath -Encoding utf8
}

function Invoke-GitHubRead {
    param([string[]]$Arguments,[switch]$ListedArtifact,[switch]$DispatchedRunArtifacts)
    for ($attempt = 1; $attempt -le 3; $attempt++) {
        $out = & gh @Arguments 2>&1
        if ($LASTEXITCODE -eq 0) { return $out }
        $diagnostics = $out -join "`n"
        $artifactNotReady = $ListedArtifact -and $Arguments[0] -eq 'run' -and $Arguments[1] -eq 'download' -and
            $diagnostics -match 'HTTP 404:.*?/actions/artifacts/\d+/zip'
        $runArtifactsNotReady = $DispatchedRunArtifacts -and $Arguments[0] -eq 'api' -and
            $Arguments[1] -eq "repos/$repository/actions/runs/$($receipt.github_run)/artifacts" -and
            $receipt.github_run -match '^\d+$' -and $diagnostics -match 'HTTP 404'
        if ($attempt -eq 3 -or (-not $artifactNotReady -and -not $runArtifactsNotReady -and
            $diagnostics -notmatch 'HTTP (429|5\d\d)|rate limit exceeded|connection reset|connection refused|timed out|TLS handshake timeout|temporary failure')) {
            throw "GitHub read failed: $diagnostics"
        }
        Write-Warning "Transient GitHub read failure ($attempt/3); retrying in ten seconds: $diagnostics"
        Start-Sleep -Seconds 10
    }
}

function Wait-RunnerCompletion {
    $deadline = [DateTime]::UtcNow.AddMinutes($(if ($RunnerPlatform -eq 'MacOSArm64') { 80 } else { 45 }))
    $previousStatus = ''
    do {
        $out = Invoke-GitHubRead @('run','view',$receipt.github_run,'--repo',$repository,'--json','status,conclusion')
        $state = ($out -join "`n") | ConvertFrom-Json
        if ($state.status -eq 'completed') { return $state }
        if ($state.status -notin 'queued','in_progress','waiting','pending','requested') {
            throw 'GitHub returned an invalid runner status.'
        }
        if ($state.status -ne $previousStatus) { Write-Host "Runner status: $($state.status)"; $previousStatus = $state.status }
        Start-Sleep -Seconds 30
    } while ([DateTime]::UtcNow -lt $deadline)
    throw 'Runner completion timed out; no live suite was accepted as passed.'
}

function Get-RunSecrets {
    $out = & gh secret list --repo $repository --json name
    if ($LASTEXITCODE -ne 0) { throw 'Cannot inspect run-only GitHub secret ownership/cleanup.' }
    @(($out -join "`n") | ConvertFrom-Json)
}

function Publish-RunSqlSecret {
    param([string]$Password)
    if ((Get-RunSecrets).name -contains $receipt.secret_name) { throw 'Generated GitHub secret already exists; refusing overwrite.' }
    $Password | & gh secret set $receipt.secret_name --repo $repository
    if ($LASTEXITCODE -ne 0) { throw 'Run-only SQL secret publication failed.' }
}

function New-AzureSqlDatabase {
    $arguments = @('sql','db','create','--resource-group',$receipt.resource_group,'--server',$receipt.server,
        '--name',$receipt.database,'--edition','GeneralPurpose','--family','Gen5','--capacity','2',
        '--compute-model',$ComputeModel,'--max-size','32GB','--backup-storage-redundancy','Local')
    if ($ComputeModel -eq 'Serverless') { $arguments += @('--min-capacity','0.5','--auto-pause-delay','15') }
    Invoke-Azure $arguments | Out-Null
    if ($ComputeModel -eq 'Provisioned') {
        $database = Invoke-Azure @('sql','db','show','--resource-group',$receipt.resource_group,
            '--server',$receipt.server,'--name',$receipt.database)
        $database | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $runDirectory 'database-configuration.json')
        if ($database.sku.name -notin 'GP_Gen5','GP_Gen5_2' -or $database.sku.tier -ne 'GeneralPurpose' -or
            $database.sku.family -ne 'Gen5' -or $database.sku.capacity -ne 2 -or
            $database.currentServiceObjectiveName -ne 'GP_Gen5_2') {
            throw "Azure SQL did not retain the requested General Purpose provisioned 2-vCore SKU. Actual SKU: $($database.sku | ConvertTo-Json -Compress); objective: $($database.currentServiceObjectiveName)."
        }
        $receipt.database_sku = $database.sku
        Save-Receipt
    }
}

function Assert-AzureSqlAuthentication {
    $server = Invoke-Azure @('sql','server','show','--resource-group',$receipt.resource_group,'--name',$receipt.server)
    if ($server.publicNetworkAccess -ne 'Enabled' -or $server.administratorLogin -ne 'sqlsim' -or
        $server.minimalTlsVersion -ne '1.2') {
        throw 'Azure SQL did not retain the requested SQL-auth/TLS/public-access configuration. No policy override will be attempted.'
    }
    $url = "https://management.azure.com/subscriptions/$SubscriptionId/resourceGroups/$($receipt.resource_group)/providers/Microsoft.Sql/servers/$($receipt.server)/azureADOnlyAuthentications?api-version=2023-08-01"
    $auth = Invoke-Azure @('rest','--method','get','--url',$url)
    if ($null -eq $auth.value -or $auth.nextLink) { throw 'Cannot verify complete Azure SQL authentication policy.' }
    foreach ($item in $auth.value) {
        if ($item.properties.azureADOnlyAuthentication -isnot [bool] -or $item.properties.azureADOnlyAuthentication) {
            throw 'Azure SQL requires Entra-only authentication or returned an invalid policy. No policy override will be attempted.'
        }
    }
}

function Set-AzureSqlConnectionPolicy {
    Invoke-Azure @('sql','server','conn-policy','update','--resource-group',$receipt.resource_group,
        '--server',$receipt.server,'--connection-type',$ConnectionPolicy) | Out-Null
    $policy = Invoke-Azure @('sql','server','conn-policy','show','--resource-group',$receipt.resource_group,
        '--server',$receipt.server)
    $policy | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $runDirectory 'connection-policy.json')
    if ($policy.connectionType -ne $ConnectionPolicy) {
        throw 'Azure SQL did not retain the requested connection policy. No policy override will be attempted.'
    }
}

function New-AzureSqlFixture {
    $password = 'Ss1!' + [Convert]::ToHexString([Security.Cryptography.RandomNumberGenerator]::GetBytes(32))
    $parameters = @{
        serverName=@{value=$receipt.server};location=@{value=$Location};password=@{value=$password}
    }
    $path = Join-Path $runDirectory 'sql-parameters.json'
    $parameters | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $path -Encoding utf8
    $deployment = Invoke-Azure @('deployment','group','create','--resource-group',$receipt.resource_group,
        '--name','sql-auth-fixture','--template-file',(Join-Path $PSScriptRoot 'azure-arm64-sql-server.json'),
        '--parameters',"@$path")
    if ($deployment.properties.provisioningState -ne 'Succeeded') { throw 'Azure SQL server deployment did not succeed.' }
    Assert-AzureSqlAuthentication
    Set-AzureSqlConnectionPolicy
    New-AzureSqlDatabase
    $rules = @(Invoke-Azure @('sql','server','firewall-rule','list','--resource-group',$receipt.resource_group,'--server',$receipt.server))
    if ($rules.Count) { throw 'Unexpected pre-existing Azure SQL firewall rules; refusing to broaden or alter them.' }
    Publish-RunSqlSecret $password
    $password = $null
    $receipt.sql_address = "$($receipt.server).database.windows.net"
    Save-Receipt
    @{
        target='AzureSqlSqlAuth';server=$receipt.sql_address;database='validation';username='sqlsim'
        secret_name=$receipt.secret_name;run_id=$runId;ref=$Ref
        retry_count=$RetryCount;retry_delay=$RetryDelay
        connection_policy=$ConnectionPolicy
        compare_architectures=[bool]$CompareArchitectures
    } | ConvertTo-Json -Compress
}

function Assert-PublicSqlIngress {
    $groups = @(Invoke-Azure @('network','nsg','list','-g',$receipt.resource_group))
    foreach ($group in $groups) {
        foreach ($rule in $group.securityRules) {
            if ($rule.access -ne 'Deny' -or $rule.direction -ne 'Inbound' -or
                $rule.protocol -notin '*','Tcp' -or [int]$rule.priority -ge 1000) { continue }
            foreach ($port in @($rule.destinationPortRange) + @($rule.destinationPortRanges)) {
                $blocksSql = $port -in '*','1433'
                if ($port -match '^(\d+)-(\d+)$') {
                    $blocksSql = [int]$Matches[1] -le 1433 -and [int]$Matches[2] -ge 1433
                }
                if ($blocksSql) {
                    $groups | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $runDirectory 'network-policy.json')
                    throw 'Existing network policy denies SQL ingress. No override, port remapping or tunnel will be attempted; use an approved reachable target.'
                }
            }
        }
        if (@($group.subnets | Where-Object { $_ }).Count) {
            $groups | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $runDirectory 'network-policy.json')
            throw 'An existing subnet security group requires an approved SQL ingress configuration. No subnet policy change will be attempted.'
        }
    }
}

function New-SqlServerFixture {
    $password = 'Ss1!' + [Convert]::ToHexString([Security.Cryptography.RandomNumberGenerator]::GetBytes(32))
    $key = Join-Path $runDirectory 'vm-key'
    & ssh-keygen -q -t ed25519 -N '' -f $key
    if ($LASTEXITCODE -ne 0) { throw 'Ephemeral VM key generation failed.' }
    $init = (Get-Content -LiteralPath (Join-Path $PSScriptRoot 'azure-arm64-sql-fixture.sh') -Raw).Replace('__SQLSIM_PASSWORD__', $password)
    $initPath = Join-Path $runDirectory 'vm-init.sh'
    [IO.File]::WriteAllText($initPath, $init.Replace("`r`n","`n"), [Text.UTF8Encoding]::new($false))
    $name = $receipt.server
    Invoke-Azure @('network','nsg','create','-g',$receipt.resource_group,'-n',"$name-nsg") | Out-Null
    Invoke-Azure @('network','vnet','create','-g',$receipt.resource_group,'-n',"$name-vnet",
        '--address-prefixes','10.47.0.0/24','--subnet-name','default','--subnet-prefixes','10.47.0.0/24') | Out-Null
    $ip = Invoke-Azure @('network','public-ip','create','-g',$receipt.resource_group,'-n',"$name-ip",
        '--sku','Standard','--allocation-method','Static')
    $receipt.sql_address = "$($ip.publicIp.ipAddress),1433"
    Invoke-Azure @('network','nic','create','-g',$receipt.resource_group,'-n',"$name-nic",
        '--vnet-name',"$name-vnet",'--subnet','default','--network-security-group',"$name-nsg",
        '--public-ip-address',"$name-ip") | Out-Null
    Invoke-Azure @('vm','create','-g',$receipt.resource_group,'-n',$name,'--location',$Location,
        '--image',$vmImage,'--size','Standard_D16s_v5','--admin-username','sqlsim',
        '--ssh-key-values',"$key.pub",'--nics',"$name-nic",'--os-disk-name',"$name-os",
        '--os-disk-size-gb','64','--storage-sku','StandardSSD_LRS','--custom-data',$initPath) | Out-Null
    $bootstrap = Invoke-Azure @('vm','run-command','invoke','-g',$receipt.resource_group,'-n',$name,
        '--command-id','RunShellScript','--scripts',
        'set -eu; cloud-init status --wait; test -f /root/sqlsim-ready; cat /root/sqlsim-version.txt; echo SQLSIM_FIXTURE_READY')
    if (($bootstrap.value.message -join "`n") -notmatch 'SQLSIM_FIXTURE_READY') {
        throw 'VM API success did not prove SQL Server fixture readiness.'
    }
    $bootstrap | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $runDirectory 'fixture-bootstrap.json')
    Assert-PublicSqlIngress
    Publish-RunSqlSecret $password
    $password = $null
    Save-Receipt
    @{
        server=$receipt.sql_address; database='validation'; username='sa'; secret_name=$receipt.secret_name
        run_id=$runId; ref=$Ref
        retry_count=$RetryCount;retry_delay=$RetryDelay
    } | ConvertTo-Json -Compress
}

function Open-RunnerIngress {
    $deadline = [DateTime]::UtcNow.AddMinutes($(if ($RunnerPlatform -eq 'MacOSArm64') { 45 } else { 15 }))
    $names = if ($RunnerPlatform -eq 'MacOSArm64') { @('arm64-runner-network','arm64-runner-network-redirect') }
        elseif ($CompareArchitectures) { @('sqlsim-network-ARM64','sqlsim-network-x64') }
        else { @('arm64-runner-network') }
    $opened = @{}
    $processed = @{}
    do {
        $out = Invoke-GitHubRead -Arguments @('api',"repos/$repository/actions/runs/$($receipt.github_run)/artifacts") -DispatchedRunArtifacts
        $artifacts = ($out -join "`n") | ConvertFrom-Json
        foreach ($name in $names) {
        if ($artifacts.artifacts.name -contains $name -and -not $processed.ContainsKey($name)) {
            $directory = Join-Path $runDirectory "network-$name"
            Invoke-GitHubRead -Arguments @('run','download',$receipt.github_run,'--repo',$repository,
                '--name',$name,'--dir',$directory) -ListedArtifact | Out-Host
            $network = Get-Content -LiteralPath (Join-Path $directory 'runner-network.json') -Raw | ConvertFrom-Json
            $ip = [Net.IPAddress]::Parse($network.ipv4)
            if ($ip.AddressFamily -ne [Net.Sockets.AddressFamily]::InterNetwork -or
                $ip.ToString() -cne $network.ipv4 -or
                $network.ipv4 -in '0.0.0.0','255.255.255.255' -or [Net.IPAddress]::IsLoopback($ip) -or
                $network.github_run -ne $receipt.github_run -or $network.source_commit -ne $receipt.source_commit) {
                throw 'Runner network evidence does not match the requested run/source.'
            }
            if ($RunnerPlatform -eq 'MacOSArm64' -and
                ($network.evidence -ne 'azure-sql-firewall-rejection' -or
                 $network.server -ne $receipt.sql_address -or $network.tls_validation -ne 'mandatory')) {
                throw 'macOS requires SQL-observed egress evidence from a certificate-validating connection, not an HTTPS address.'
            }
            $addresses = @($network.ipv4)
            if ($RunnerPlatform -eq 'MacOSArm64') {
                $probes = Get-Content -LiteralPath (Join-Path $directory 'egress-probes.json') -Raw | ConvertFrom-Json
                $addresses = @(& (Join-Path $PSScriptRoot 'get-azure-sql-egress-ip.ps1') -Probe $probes -Server $receipt.sql_address)
                if (($network.ipv4_addresses -join ',') -cne ($addresses -join ',') -or
                    $network.ipv4 -cne $addresses[0]) {
                    throw 'macOS address metadata does not match the retained SQL firewall rejections.'
                }
                if (@($opened.Values | Where-Object { $_ -notin $addresses }).Count) {
                    throw 'macOS query-path discovery omitted previously evidenced gateway addresses.'
                }
            }
            if ($Target -eq 'AzureSqlSqlAuth') {
                Assert-AzureSqlAuthentication
                $rules = @(Invoke-Azure @('sql','server','firewall-rule','list','--resource-group',$receipt.resource_group,'--server',$receipt.server))
                if ($rules.Count -ne $opened.Count -or @($rules | Where-Object {
                    -not $opened.ContainsKey($_.name) -or $_.startIpAddress -ne $opened[$_.name] -or $_.endIpAddress -ne $opened[$_.name]
                }).Count) { throw 'Unexpected Azure SQL firewall rules appeared; refusing alteration.' }
                for ($index = 0; $index -lt $addresses.Count; $index++) {
                    if ($RunnerPlatform -eq 'MacOSArm64' -and $opened.Values -contains $addresses[$index]) { continue }
                    $ruleName = if ($CompareArchitectures) { $name } else { "runner-$($receipt.github_run)" }
                    $suffix = if ($RunnerPlatform -eq 'MacOSArm64') { $opened.Count } else { $index }
                    if ($suffix -gt 0) { $ruleName += "-$suffix" }
                    Invoke-Azure @('sql','server','firewall-rule','create','--resource-group',$receipt.resource_group,
                        '--server',$receipt.server,'--name',$ruleName,'--start-ip-address',$addresses[$index],'--end-ip-address',$addresses[$index]) | Out-Null
                    $opened[$ruleName] = $addresses[$index]
                }
                $rules = @(Invoke-Azure @('sql','server','firewall-rule','list','--resource-group',$receipt.resource_group,'--server',$receipt.server))
                if ($rules.Count -ne $opened.Count -or @($rules | Where-Object {
                    -not $opened.ContainsKey($_.name) -or $_.startIpAddress -ne $opened[$_.name] -or $_.endIpAddress -ne $opened[$_.name]
                }).Count) {
                    throw 'Exact single-runner Azure SQL firewall restriction was not verified.'
                }
                $rules | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $runDirectory 'runner-firewall.json')
            } else {
            Assert-PublicSqlIngress
            Invoke-Azure @('network','nsg','rule','create','-g',$receipt.resource_group,
                '--nsg-name',"$($receipt.server)-nsg",'-n','runner-sql','--priority','1000',
                '--access','Allow','--direction','Inbound','--protocol','Tcp',
                '--source-address-prefixes',"$($network.ipv4)/32",'--source-port-ranges','*',
                '--destination-address-prefixes','*','--destination-port-ranges','1433') | Out-Null
            }
            $receipt.runner_ipv4 = $network.ipv4
            Save-Receipt
            $processed[$name] = $true
            if (@($names | Where-Object { -not $processed.ContainsKey($_) }).Count -eq 0) { return }
        }
        }
        $status = Invoke-GitHubRead @('run','view',$receipt.github_run,'--repo',$repository,'--json','status','--jq','.status')
        if ($status -eq 'completed') { throw 'Runner stopped before publishing network evidence.' }
        if ($status -notin 'queued','in_progress','waiting','pending','requested') { throw 'GitHub returned an invalid runner status.' }
        Start-Sleep -Seconds 10
    } while ([DateTime]::UtcNow -lt $deadline)
    throw 'Runner network evidence timed out; no broad SQL ingress was opened.'
}

function Remove-ValidationTarget {
    if ($receipt.purpose -ne $purpose -or $receipt.run_id -notmatch '^[a-f0-9]{32}$' -or
        $receipt.resource_group -ne "rg-sqlsim-arm64-$($receipt.run_id)" -or
        $receipt.server -ne "sqlsim-arm64-$($receipt.run_id)" -or
        $receipt.identity -ne "sqlsim-arm64-$($receipt.run_id)" -or
        $receipt.subscription_id -notmatch '^[0-9a-fA-F-]{36}$') {
        throw 'Invalid receipt; refusing resource deletion.'
    }
    if ($receipt.target -and $receipt.target -notin 'AzureSql','SqlServerVm','AzureSqlSqlAuth') { throw 'Invalid receipt target.' }
    if ($receipt.target -in 'SqlServerVm','AzureSqlSqlAuth' -and
        $receipt.secret_name -cne "SQLSIM_ARM64_SQL_$($receipt.run_id.ToUpperInvariant())") { throw 'Invalid receipt secret ownership.' }
    $scope = "/subscriptions/$SubscriptionId/resourceGroups/$($receipt.resource_group)"
    $serverId = "$scope/providers/Microsoft.Sql/servers/$($receipt.server)"
    $groupExists = Invoke-Azure @('group','exists','--name',$receipt.resource_group)
    if ($groupExists) {
        $group = Invoke-Azure @('group','show','--name',$receipt.resource_group)
        if ($group.tags.'sqlsimtools-purpose' -ne $purpose -or $group.tags.'sqlsimtools-run' -ne $receipt.run_id) {
            throw 'Resource group ownership mismatch; refusing deletion.'
        }
        $identityId = "$scope/providers/Microsoft.ManagedIdentity/userAssignedIdentities/$($receipt.identity)"
        $allowed = @($serverId,$identityId)
        if ($receipt.target -eq 'SqlServerVm') {
            $name = $receipt.server
            $allowed = @(
                "$scope/providers/Microsoft.Compute/virtualMachines/$name",
                "$scope/providers/Microsoft.Compute/disks/$name-os",
                "$scope/providers/Microsoft.Network/networkSecurityGroups/$name-nsg",
                "$scope/providers/Microsoft.Network/virtualNetworks/$name-vnet",
                "$scope/providers/Microsoft.Network/networkInterfaces/$name-nic",
                "$scope/providers/Microsoft.Network/publicIPAddresses/$name-ip"
            )
            $subnetId = "$scope/providers/Microsoft.Network/virtualNetworks/$name-vnet/subnets/default"
            $groups = @(Invoke-Azure @('network','nsg','list','-g',$receipt.resource_group))
            foreach ($group in $groups) {
                if ($group.id.StartsWith("$scope/providers/Microsoft.Network/networkSecurityGroups/", [StringComparison]::OrdinalIgnoreCase) -and
                    @($group.subnets | Where-Object { $_ }).Count -gt 0 -and
                    @($group.networkInterfaces | Where-Object { $_ }).Count -eq 0 -and
                    @($group.subnets | Where-Object { $_.id -ne $subnetId }).Count -eq 0) {
                    $allowed += $group.id
                }
            }
        }
        $resources = @(Invoke-Azure @('resource','list','--resource-group',$receipt.resource_group))
        foreach ($resource in $resources) {
            if (-not @($allowed | Where-Object {
                $resource.id -eq $_ -or $resource.id.StartsWith("$_/", [StringComparison]::OrdinalIgnoreCase)
            }).Count) {
                throw "Unrelated resource found; refusing group deletion: $($resource.id)"
            }
        }
    }
    $secretError = $null
    $workflowError = $null
    if ($receipt.target -in 'SqlServerVm','AzureSqlSqlAuth') {
        try {
            if ($receipt.github_run -and $receipt.status -ne 'passed') {
                $status = Invoke-GitHubRead @('run','view',$receipt.github_run,'--repo',$repository,'--json','status','--jq','.status')
                if ($status -ne 'completed') {
                    & gh run cancel $receipt.github_run --repo $repository
                    if ($LASTEXITCODE -ne 0) { throw 'Interrupted workflow cancellation failed.' }
                }
            }
        } catch { $workflowError = $_ }
        try {
            if ((Get-RunSecrets).name -contains $receipt.secret_name) {
                & gh secret delete $receipt.secret_name --repo $repository
                if ($LASTEXITCODE -ne 0) { throw 'Run-only SQL secret deletion failed.' }
            }
            if ((Get-RunSecrets).name -contains $receipt.secret_name) { throw 'Run-only SQL secret remains.' }
        } catch { $secretError = $_ }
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
    if ($workflowError -or $secretError) {
        throw ((@($workflowError,$secretError) | Where-Object { $_ } | ForEach-Object { $_.Exception.Message }) -join '; ')
    }
    $receipt.teardown = 'verified_deleted'
    $receipt.Remove('teardown_error') | Out-Null
    $receipt.deleted_at = [DateTime]::UtcNow.ToString('o')
    Save-Receipt
    Write-Host 'Verified deletion: dedicated target/resources, run-only credentials/identity, firewall, and scoped RBAC.'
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
$vmImage = 'Canonical:ubuntu-24_04-lts:server:latest'
if ($Target -eq 'SqlServerVm') {
    $sku = @(Invoke-Azure @('vm','list-skus','--location',$Location,'--size','Standard_D16s_v5','--all')) |
        Where-Object { $_.name -eq 'Standard_D16s_v5' -and $_.resourceType -eq 'virtualMachines' }
    if (@($sku).Count -ne 1 -or $sku.restrictions.Count) { throw 'Requested VM SKU is unavailable in this location/subscription.' }
    $usage = @(Invoke-Azure @('vm','list-usage','--location',$Location))
    foreach ($quotaName in @('cores',$sku.family)) {
        $quota = $usage | Where-Object { $_.name.value -eq $quotaName }
        if (-not $quota -or [int]$quota.currentValue + 16 -gt [int]$quota.limit) { throw "Insufficient VM quota: $quotaName." }
    }
    $image = Invoke-Azure @('vm','image','show','--urn',$vmImage,'--location',$Location)
    if (-not $image.name) { throw 'Ubuntu VM image resolution failed.' }
    $vmImage = "Canonical:ubuntu-24_04-lts:server:$($image.name)"
    Write-Host "Plan: disposable D16s v5 Ubuntu 24.04 SQL Server 2025 CU11 VM in $Location; 16 vCPUs/64 GiB."
    Write-Host 'VM, 64-GiB disk and public IPv4 are billable until deletion. No SSH ingress; SQL ingress is one runner IPv4/32 only.'
    Write-Host 'Run-only SQL password/GitHub secret is deleted afterward. No Entra policy change, Azure SQL modification or runner Azure sign-in.'
} else {
$objective = if ($ComputeModel -eq 'Provisioned') { 'GP_Gen5_2' } else { 'GP_S_Gen5_2' }
$editions = @(Invoke-Azure @('sql','db','list-editions','--location',$Location,'--edition','GeneralPurpose',
    '--service-objective',$objective))
if (-not ($editions.supportedServiceLevelObjectives | Where-Object { $_.name -eq $objective -and $_.status -in 'Available','Default' })) {
    throw "Requested $objective SQL SKU is not available in this subscription/location."
}
$computeDescription = if ($ComputeModel -eq 'Provisioned') { 'provisioned 2 vCores (no auto-pause)' } else { 'serverless 0.5-2 vCores' }
Write-Host "Plan: new dedicated $Target Azure SQL server/database in $Location; General Purpose $computeDescription, 32 GiB, LRS backup."
Write-Host 'Temporary compute/storage is billable. Run always attempts complete teardown; recover interruptions with Cleanup and its receipt.'
if ($Target -eq 'AzureSqlSqlAuth') {
    Write-Host "Run-only SQL credentials/Actions secret, exact runner-IP firewall and $ConnectionPolicy routing; no runner Azure sign-in or Entra policy change."
    if ($ConnectionPolicy -eq 'Redirect') { Write-Host 'Redirect requires outbound gateway/backend SQL access; no network policies are bypassed or changed.' }
} else {
    Write-Host 'GitHub OIDC trusts only this repository/branch; no passwords or repository credentials are stored.'
}
}
if ($Action -eq 'Plan' -or -not $PSCmdlet.ShouldProcess("new ephemeral SQL target in $Location", 'Provision, run ARM64 live tests, and delete')) { return }

$runId = [guid]::NewGuid().ToString('N')
$runDirectory = Join-Path ($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)) "arm64-$runId"
New-Item -ItemType Directory -Path $runDirectory | Out-Null
if ($Target -in 'SqlServerVm','AzureSqlSqlAuth') {
    if ($IsWindows) {
        $acl = Get-Acl -LiteralPath $runDirectory
        $acl.SetAccessRuleProtection($true,$false)
        $acl.AddAccessRule([Security.AccessControl.FileSystemAccessRule]::new(
            [Security.Principal.WindowsIdentity]::GetCurrent().User,'FullControl',
            'ContainerInherit,ObjectInherit','None','Allow'))
        Set-Acl -LiteralPath $runDirectory -AclObject $acl
    } else {
        & chmod 700 $runDirectory
        if ($LASTEXITCODE -ne 0) { throw 'Private fixture directory permissions failed.' }
    }
}
$ReceiptPath = Join-Path $runDirectory 'ephemeral-target.json'
$receipt = [ordered]@{
    purpose = $purpose; run_id = $runId; subscription_id = $SubscriptionId
    tenant_id = $account.tenantId; resource_group = "rg-sqlsim-arm64-$runId"
    server = "sqlsim-arm64-$runId"; identity = "sqlsim-arm64-$runId"; database = 'validation'
    ref = $Ref; status = 'running'; teardown = 'pending'; started_at = [DateTime]::UtcNow.ToString('o')
    target = $Target
    runner_platform = $RunnerPlatform
    compute_model = if ($Target -eq 'SqlServerVm') { 'not_applicable' } else { $ComputeModel }
    compare_architectures = [bool]$CompareArchitectures
    connection_policy = if ($Target -eq 'SqlServerVm') { 'not_applicable' } else { $ConnectionPolicy }
}
if ($Target -in 'SqlServerVm','AzureSqlSqlAuth') { $receipt.secret_name = "SQLSIM_ARM64_SQL_$($runId.ToUpperInvariant())" }
Save-Receipt
Write-Host "Recovery receipt: $ReceiptPath"
$cleanupRequired = $false
try {
    $sha = & gh api "repos/$repository/commits/$Ref" --jq '.sha'
    if ($LASTEXITCODE -ne 0 -or $sha -notmatch '^[a-f0-9]{40}$') { throw 'Cannot resolve published source ref.' }
    $receipt.source_commit = $sha
    if ($RunnerPlatform -eq 'MacOSArm64') {
        $candidate = Invoke-GitHubRead @('api',"repos/$repository/actions/runs/$MacOSBuildRun")
        $candidate = ($candidate -join "`n") | ConvertFrom-Json
        if ($candidate.conclusion -ne 'success' -or $candidate.head_sha -ne $sha -or
            $candidate.path -ne '.github/workflows/sqlsim-macos-arm64-private-preview.yml') {
            throw 'macOS source run must have passed on the exact requested source commit before provisioning.'
        }
        $receipt.macos_build_run = $MacOSBuildRun
    }
    if ($Target -eq 'AzureSql') {
    $oidc = & gh api "repos/$repository/actions/oidc/customization/sub"
    if ($LASTEXITCODE -ne 0) { throw 'Cannot read repository OIDC security configuration.' }
    $oidc = ($oidc -join "`n") | ConvertFrom-Json
    if ($oidc.use_default -ne $true -or $oidc.sub_claim_prefix -notmatch '^repo:[a-zA-Z0-9_.@/-]+$') {
        throw 'Unsupported repository OIDC subject template; refusing to configure speculative trust.'
    }
    $receipt.oidc_subject = "$($oidc.sub_claim_prefix):ref:refs/heads/$Ref"
    }
    if (Invoke-Azure @('group','exists','--name',$receipt.resource_group)) { throw 'Generated resource group already exists; refusing reuse.' }
    $cleanupRequired = $true
    Invoke-Azure @('group','create','--name',$receipt.resource_group,'--location',$Location,
        '--tags',"sqlsimtools-purpose=$purpose","sqlsimtools-run=$runId") | Out-Null
    if ($Target -eq 'SqlServerVm') {
        $config = New-SqlServerFixture
        $dispatchInput = "arm64_sql_config=$config"
    } elseif ($Target -eq 'AzureSqlSqlAuth') {
        $config = New-AzureSqlFixture
        $dispatchInput = "arm64_sql_config=$config"
    } else {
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
    Set-AzureSqlConnectionPolicy
    $groupId = "/subscriptions/$SubscriptionId/resourceGroups/$($receipt.resource_group)"
    Invoke-Azure @('role','assignment','create','--assignee-object-id',$identity.principalId,
        '--assignee-principal-type','ServicePrincipal','--role','Reader','--scope',$groupId) | Out-Null
    Invoke-Azure @('role','assignment','create','--assignee-object-id',$identity.principalId,
        '--assignee-principal-type','ServicePrincipal','--role','SQL Server Contributor','--scope',$server.id) | Out-Null
    New-AzureSqlDatabase
    $policy = Invoke-Azure @('sql','server','ad-only-auth','get','--resource-group',$receipt.resource_group,'--name',$receipt.server)
    if ($policy.azureADOnlyAuthentication -ne $true) { throw 'Entra-only server policy was not verified.' }
    $config = @{
        subscription_id = $SubscriptionId; tenant_id = $receipt.tenant_id; client_id = $identity.clientId
        resource_group = $receipt.resource_group; server = $receipt.server; database = $receipt.database
        run_id = $runId; ref = $Ref
    } | ConvertTo-Json -Compress
    $dispatchInput = "arm64_live_config=$config"
    }
    if ($RunnerPlatform -eq 'MacOSArm64') {
        $dispatch = & gh workflow run homebrew-macos-preview.yml --repo $repository --ref $Ref `
            -f "source_run=$MacOSBuildRun" -f $dispatchInput
    } else {
        $dispatch = & gh workflow run studio-private-preview.yml --repo $repository --ref $Ref `
            -f arm64_engines_only=true -f $dispatchInput
    }
    if ($LASTEXITCODE -ne 0 -or ($dispatch -join "`n") -notmatch '/actions/runs/(\d+)') { throw 'ARM64 workflow dispatch failed or did not return a run ID.' }
    $receipt.github_run = $Matches[1]
    Save-Receipt
    Write-Host "Live runner: https://github.com/$repository/actions/runs/$($receipt.github_run)"
    if ($Target -in 'SqlServerVm','AzureSqlSqlAuth') { Open-RunnerIngress }
    $workflow = Wait-RunnerCompletion
    if ($CompareArchitectures) {
        $results = @()
        foreach ($architecture in 'ARM64','x64') {
            $directory = Join-Path $runDirectory "runner-$architecture"
            & gh run download $receipt.github_run --repo $repository --name "sqlsim-diagnostics-$architecture" --dir $directory
            if ($LASTEXITCODE -ne 0) { throw "Diagnostic evidence download failed: $architecture" }
            $result = Get-Content -LiteralPath (Join-Path $directory 'connection-diagnostics.json') -Raw | ConvertFrom-Json
            $expectedTrials = @(foreach ($round in 1..5) { foreach ($threads in 1,3,25) { "round-$round-n$threads" } })
            $expectedControls = @(foreach ($round in 1..5) { "control-round-$round-n25" })
            if ($result.status -ne 'completed' -or $result.trace_status -ne 'captured' -or
                $result.source_commit -ne $receipt.source_commit -or $result.architecture -ne $architecture -or
                $result.os_architecture -ne $architecture -or $result.process_architecture -ne $architecture -or
                $result.server -ne $receipt.sql_address -or $result.database -ne 'validation' -or
                $result.trials.Count -ne 15 -or @($result.trials.name | Select-Object -Unique).Count -ne 15 -or
                @($result.trials | Where-Object { $_.name -notin $expectedTrials }).Count -or
                $result.control_trials.Count -ne 5 -or
                @($result.control_trials.name | Select-Object -Unique).Count -ne 5 -or
                @($result.control_trials | Where-Object {
                    $_.name -notin $expectedControls -or $_.threads -ne 25 -or $_.workers.Count -ne 25 -or
                    @($_.workers.worker | Sort-Object -Unique).Count -ne 25 -or
                    @($_.workers | Where-Object { $_.worker -notin 1..25 -or $_.phase -notin 'connect','client-address','query','completed' }).Count
                }).Count -or
                $result.sqlsim_retry_count -ne $RetryCount -or
                $result.sqlsim_retry_delay_seconds -ne $RetryDelay -or $result.connection_policy -ne $ConnectionPolicy) {
                throw "Incomplete or mismatched native diagnostic evidence: $architecture"
            }
            $results += $result
        }
        if (-not $results[0].odbc_version -or $results[0].odbc_version -ne $results[1].odbc_version) {
            throw 'Native comparison used mismatched ODBC Driver versions.'
        }
        if ($workflow.conclusion -ne 'success') { throw 'Architecture diagnostic workflow did not complete successfully.' }
        $receipt.diagnostic_failed_trials = @($results | ForEach-Object {
            @{architecture=$_.architecture;failed_trials=$_.failed_trials
                control_failed_workers=($_.control_trials | Measure-Object -Property failed_workers -Sum).Sum}
        })
        $scope = "/subscriptions/$SubscriptionId/resourceGroups/$($receipt.resource_group)/providers/Microsoft.Sql/servers/$($receipt.server)/databases/validation"
        $definitions = Invoke-Azure @('monitor','metrics','list-definitions','--resource',$scope)
        $metrics = @($definitions | Where-Object { $_.name.value -in 'connection_successful','connection_failed','cpu_percent','workers_percent','sessions_percent' })
        if (-not $metrics.Count) { throw 'Azure SQL diagnostic metric definitions were unavailable.' }
        $azureMetrics = @(foreach ($metric in $metrics) {
            if (-not $metric.primaryAggregationType) { throw 'Azure SQL diagnostic metric aggregation was unavailable.' }
            Invoke-Azure @('monitor','metrics','list','--resource',$scope,'--start-time',$receipt.started_at,
                '--end-time',[DateTime]::UtcNow.ToString('o'),'--interval','PT1M','--metrics',$metric.name.value,
                '--aggregation',$metric.primaryAggregationType)
        })
        $azureMetrics | ConvertTo-Json -Depth 20 | Set-Content -LiteralPath (Join-Path $runDirectory 'azure-sql-metrics.json')
        $receipt.status = 'diagnostics_completed'
        return
    }
    $runnerDirectory = Join-Path $runDirectory 'runner'
    New-Item -ItemType Directory -Path $runnerDirectory -Force | Out-Null
    $log = Invoke-GitHubRead @('run','view',$receipt.github_run,'--repo',$repository,'--log')
    [IO.File]::WriteAllLines((Join-Path $runnerDirectory 'runner.log'), [string[]]$log)
    if ($workflow.conclusion -ne 'success') { throw 'Native ARM64 live validation did not pass; inspect the retained runner log.' }
    & gh run download $receipt.github_run --repo $repository --name native-arm64-validation --dir $runnerDirectory
    if ($LASTEXITCODE -ne 0) { throw 'Runner evidence download failed.' }
    $result = Get-Content -LiteralPath (Join-Path $runDirectory 'runner\arm64-validation.json') -Raw | ConvertFrom-Json
    if ($RunnerPlatform -eq 'MacOSArm64' -and
        ($result.platform -ne 'macOS' -or $result.os_architecture -ne 'Arm64' -or $result.source_run -ne $MacOSBuildRun)) {
        throw 'Runner evidence did not confirm the requested macOS Homebrew source and native architecture.'
    }
    if ($RetryCount -gt 0 -and ($result.sqlsim_retry_count -ne $RetryCount -or $result.sqlsim_retry_delay_seconds -ne $RetryDelay)) {
        throw 'Runner evidence did not confirm the requested sqlsim connection retry settings.'
    }
    if ($result.status -ne 'passed' -or $result.live_status -ne 'passed_scale_excluded' -or
        $result.source_commit -ne $receipt.source_commit -or $result.process_architecture -ne 'Arm64' -or
        ($Target -in 'SqlServerVm','AzureSqlSqlAuth' -and $result.authentication -ne 'sql')) {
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
        try {
        if ($cleanupRequired) {
            try { Remove-ValidationTarget }
            catch {
                $receipt.teardown = 'failed'
                $receipt.teardown_error = $_.Exception.Message
                Save-Receipt
                throw
            }
        }
        } finally {
            foreach ($file in @('vm-init.sh','vm-key','vm-key.pub','sql-parameters.json')) {
                $path = Join-Path $runDirectory $file
                if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path }
            }
        }
    }
}

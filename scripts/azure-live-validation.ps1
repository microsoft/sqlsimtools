#Requires -Version 7.4
<#
.SYNOPSIS
    Runs live validation on an on-demand Azure VM, then deallocates it.
.DESCRIPTION
    Plan is read-only. Run creates or reuses a dedicated, tagged Ubuntu VM,
    uses restricted SSH or Azure Run Command, sets an Azure auto-shutdown backstop,
    downloads logs, and deallocates the VM even when validation fails.
    No SQL port is exposed. Disks and the public IP remain billable after
    deallocation. Run Command adds private Blob artifacts with managed-identity
    upload. The script never deletes a resource group.
.EXAMPLE
    .\scripts\azure-live-validation.ps1
.EXAMPLE
    .\scripts\azure-live-validation.ps1 -Action Run -AdminSourceCidr 203.0.113.10/32
.EXAMPLE
    .\scripts\azure-live-validation.ps1 -Action Deallocate
.EXAMPLE
    .\scripts\azure-live-validation.ps1 -Action Run -Transport RunCommand
#>
[CmdletBinding(SupportsShouldProcess)]
param(
    [ValidateSet('Plan', 'Run', 'Deallocate', 'Status')]
    [string]$Action = 'Plan',
    [string]$SubscriptionId,
    [ValidatePattern('^[a-z0-9-]+$')]
    [string]$Location = 'eastus2',
    [ValidatePattern('^[a-zA-Z0-9_-]+$')]
    [string]$ResourceGroup = 'rg-sqlsimtools-validation',
    [ValidatePattern('^[a-zA-Z][a-zA-Z0-9-]{0,62}$')]
    [string]$VmName = 'sqlsimtools-validation',
    [ValidatePattern('^Standard_[a-zA-Z0-9_]+$')]
    [string]$VmSize = 'Standard_D16s_v5',
    [string]$AdminSourceCidr,
    [ValidateSet('SSH', 'RunCommand')]
    [string]$Transport = 'SSH',
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9._/-]*$')]
    [string]$Ref = '1.1.0',
    [ValidateSet('all', 'sqlsim', 'sqlpysim')]
    [string]$Tool = 'all',
    [ValidateSet('smoke', 'full')]
    [string]$Suite = 'full',
    [ValidateRange(15, 120)]
    [int]$MaxRunMinutes = 60,
    [string]$SshKeyPath = (Join-Path $HOME '.ssh\sqlsimtools-validation'),
    [string]$OutputDirectory = (Join-Path $HOME 'sqlsimtools-validation-results')
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$purpose = 'sqlsimtools-live-validation'
$adminUser = 'sqlsim'

function Invoke-Azure {
    param([string[]]$Arguments)
    $output = & az @Arguments --subscription $SubscriptionId --only-show-errors --output json
    if ($LASTEXITCODE -ne 0) {
        throw "Azure CLI failed ($LASTEXITCODE): $($Arguments[0..1] -join ' '). See diagnostics above."
    }
    if ($output) { ($output -join "`n") | ConvertFrom-Json }
}

function Invoke-Transport {
    param([string]$Command, [string[]]$Arguments)
    & $Command @Arguments | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "$Command failed with exit code $LASTEXITCODE." }
}

function Get-ValidationVm {
    @(Invoke-Azure -Arguments @('vm', 'list', '--resource-group', $ResourceGroup, '--show-details')) |
        Where-Object name -eq $VmName
}

function Invoke-VmDeallocation {
    Invoke-Azure -Arguments @('vm', 'deallocate', '--resource-group', $ResourceGroup, '--name', $VmName) | Out-Null
    $stoppedVm = Get-ValidationVm
    if ($stoppedVm.powerState -ne 'VM deallocated') {
        throw "Deallocation was not verified: $($stoppedVm.powerState). Check the VM in Azure."
    }
    Write-Host "Verified: $VmName is deallocated. Disks and public IP charges can continue."
}

function Invoke-ManagedValidation {
    param([string]$RunId, [string]$RunDirectory, [string]$Payload)
    $hash = [Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes("$SubscriptionId/$ResourceGroup/$VmName"))
    $storageName = 'sqlsim' + [Convert]::ToHexString($hash).ToLowerInvariant().Substring(0, 18)
    $storage = @(Invoke-Azure -Arguments @('storage', 'account', 'list', '--resource-group', $ResourceGroup)) |
        Where-Object name -eq $storageName
    if ($storage -and $storage.tags.'sqlsimtools-purpose' -ne $purpose) {
        throw "Refusing to modify unowned storage account '$storageName'."
    }
    if (-not $storage) {
        $storage = Invoke-Azure -Arguments @('storage', 'account', 'create', '--resource-group', $ResourceGroup,
            '--name', $storageName, '--location', $Location, '--kind', 'StorageV2', '--sku', 'Standard_LRS',
            '--allow-blob-public-access', 'false', '--min-tls-version', 'TLS1_2', '--https-only', 'true',
            '--tags', "sqlsimtools-purpose=$purpose")
    }
    Invoke-Azure -Arguments @('storage', 'container', 'create', '--account-name', $storageName,
        '--name', 'artifacts', '--auth-mode', 'key', '--public-access', 'off') | Out-Null
    Invoke-Azure -Arguments @('vm', 'identity', 'assign', '--resource-group', $ResourceGroup, '--name', $VmName) | Out-Null
    $identityVm = Invoke-Azure -Arguments @('vm', 'show', '--resource-group', $ResourceGroup, '--name', $VmName)
    $principal = $identityVm.identity.principalId
    if (-not $principal) { throw 'VM managed identity was not verified.' }
    $scope = "$($storage.id)/blobServices/default/containers/artifacts"
    $assignments = @(Invoke-Azure -Arguments @('role', 'assignment', 'list', '--scope', $scope,
        '--fill-principal-name', 'false'))
    if (-not ($assignments | Where-Object { $_.principalId -eq $principal -and $_.roleDefinitionName -eq 'Storage Blob Data Contributor' })) {
        Invoke-Azure -Arguments @('role', 'assignment', 'create', '--assignee-object-id', $principal,
            '--assignee-principal-type', 'ServicePrincipal', '--role', 'Storage Blob Data Contributor', '--scope', $scope) | Out-Null
    }
    $baseUri = "$($storage.primaryEndpoints.blob)artifacts/$RunId"
    $wrapper = @"
#!/usr/bin/env bash
set -euo pipefail
export SUDO_USER=sqlsim
export SUDO_UID="`$(id -u sqlsim)"
export SUDO_GID="`$(id -g sqlsim)"
export SQLSIM_ARTIFACT_BASE='$baseUri'
timeout --kill-after=240s ${MaxRunMinutes}m bash -s -- '$Ref' '$Tool' '$Suite' '$RunId' <<'SQLSIM_PAYLOAD'
$(Get-Content -LiteralPath $Payload -Raw)
SQLSIM_PAYLOAD
"@
    $wrapperPath = Join-Path $RunDirectory 'run-command.sh'
    [IO.File]::WriteAllText($wrapperPath, $wrapper.Replace("`r`n", "`n"), [Text.UTF8Encoding]::new($false))
    Write-Host "Run Command artifacts: private $storageName/artifacts/$RunId (managed-identity upload)."
    $commandResult = Invoke-Azure -Arguments @('vm', 'run-command', 'invoke', '--resource-group', $ResourceGroup,
        '--name', $VmName, '--command-id', 'RunShellScript', '--scripts', "@$wrapperPath")
    foreach ($entry in $commandResult.value) { Write-Host $entry.message }
    $guestOutput = $commandResult.value.message -join "`n"
    $reportedExit = $null
    if ($guestOutput -match '(?m)^Validation exit: (\d+); artifact:') { $reportedExit = [int]$Matches[1] }
    foreach ($fileName in @('results.tar.gz', 'result.json')) {
        Invoke-Azure -Arguments @('storage', 'blob', 'download', '--account-name', $storageName,
            '--container-name', 'artifacts', '--name', "$RunId/$fileName", '--auth-mode', 'key',
            '--file', (Join-Path $RunDirectory $fileName), '--no-progress') | Out-Null
    }
    $manifest = Get-Content -LiteralPath (Join-Path $RunDirectory 'result.json') -Raw | ConvertFrom-Json
    if ($manifest.success -isnot [bool] -or
        ($manifest.exitCode -isnot [int] -and $manifest.exitCode -isnot [long]) -or
        $manifest.success -ne ($manifest.exitCode -eq 0) -or $reportedExit -ne $manifest.exitCode) {
        throw 'Invalid guest result manifest; Run Command API success is not proof of test success.'
    }
    $expected = @()
    if ($Tool -in @('all', 'sqlsim')) {
        $expected += 'sqlsim-smoke'
        if ($Suite -eq 'full') { $expected += 'sqlsim-full' }
    }
    if ($Tool -in @('all', 'sqlpysim')) {
        $expected += @('sqlpysim-unit', 'sqlpysim-smoke')
        if ($Suite -eq 'full') { $expected += 'sqlpysim-full' }
    }
    if ($manifest.success -and (@($manifest.suites).Count -ne $expected.Count -or
        @($manifest.suites | Where-Object { $_.name -notin $expected -or $_.exitCode -ne 0 }).Count -ne 0 -or
        @($manifest.suites.name | Sort-Object -Unique).Count -ne $expected.Count)) {
        throw 'Guest reported success without all selected suites passing.'
    }
    return [int]$manifest.exitCode
}

Get-Command az -ErrorAction Stop | Out-Null
if (-not $SubscriptionId) {
    $accountOutput = & az account show --output json --only-show-errors
    if ($LASTEXITCODE -ne 0) { throw 'Sign in with az login and select your subscription first.' }
    $SubscriptionId = (($accountOutput -join "`n") | ConvertFrom-Json).id
}
if (-not [guid]::TryParse($SubscriptionId, [ref]([guid]::Empty))) {
    throw 'SubscriptionId must be a subscription GUID.'
}
$account = Invoke-Azure -Arguments @('account', 'show')
Write-Host "Subscription: $($account.name) ($SubscriptionId)"
$groupExists = Invoke-Azure -Arguments @('group', 'exists', '--name', $ResourceGroup)
$vm = $null
if ($groupExists) {
    $group = Invoke-Azure -Arguments @('group', 'show', '--name', $ResourceGroup)
    if ($group.tags.'sqlsimtools-purpose' -ne $purpose) {
        throw "Refusing to modify unowned resource group '$ResourceGroup'. Choose a new dedicated group."
    }
    if ($group.location -ne $Location) { throw "Resource group location is $($group.location), not $Location." }
    $vm = Get-ValidationVm
    if ($vm -and $vm.tags.'sqlsimtools-purpose' -ne $purpose) {
        throw "Refusing to modify unowned VM '$VmName'."
    }
}

if ($Action -eq 'Status') {
    if ($vm) { $vm | Select-Object name, powerState, @{n='Size'; e={$_.hardwareProfile.vmSize}} }
    else { Write-Host 'The dedicated validation VM does not exist.' }
    return
}
if ($Action -eq 'Deallocate') {
    if (-not $vm) { throw 'The dedicated validation VM does not exist.' }
    if ($PSCmdlet.ShouldProcess("$ResourceGroup/$VmName", 'Deallocate dedicated validation VM')) {
        Invoke-VmDeallocation
    }
    return
}
if ($vm -and $vm.hardwareProfile.vmSize -ne $VmSize) {
    throw "Existing VM size is $($vm.hardwareProfile.vmSize), not $VmSize. Resizing is not automatic."
}
if ($vm -and $vm.powerState -ne 'VM deallocated') {
    throw "VM is $($vm.powerState). Refusing to interrupt another run; inspect it or explicitly use -Action Deallocate."
}

$sku = @(Invoke-Azure -Arguments @('vm', 'list-skus', '--location', $Location, '--size', $VmSize, '--all')) |
    Where-Object { $_.name -eq $VmSize -and $_.resourceType -eq 'virtualMachines' }
if (@($sku).Count -ne 1 -or @($sku.restrictions).Count -ne 0) {
    throw "SKU $VmSize is unavailable or restricted in $Location. No resources created."
}
$cores = [int]($sku.capabilities | Where-Object name -eq 'vCPUs').value
$memory = [double]($sku.capabilities | Where-Object name -eq 'MemoryGB').value
$architecture = ($sku.capabilities | Where-Object name -eq 'CpuArchitectureType').value
if ($cores -lt 16 -or $memory -lt 32 -or $architecture -ne 'x64') {
    throw 'This scale fixture requires at least 16 x64 vCPUs and 32 GiB RAM.'
}
$usage = @(Invoke-Azure -Arguments @('vm', 'list-usage', '--location', $Location))
foreach ($quotaName in @('cores', $sku.family)) {
    $quota = $usage | Where-Object { $_.name.value -eq $quotaName }
    if (-not $quota) { throw "Could not verify quota $quotaName." }
    # Deallocated VMs still consume vCPU quota.
    $additionalCores = if ($vm) { 0 } else { $cores }
    if ([int]$quota.currentValue + $additionalCores -gt [int]$quota.limit) {
        throw "Insufficient $quotaName quota: $($quota.currentValue)/$($quota.limit), needs $additionalCores more."
    }
    Write-Host "Quota $quotaName`: $($quota.currentValue)/$($quota.limit); additional $additionalCores."
}
$image = Invoke-Azure -Arguments @('vm', 'image', 'show', '--location', $Location, '--urn', 'Canonical:ubuntu-24_04-lts:server:latest')
if ($image.architecture -ne 'x64' -or -not $image.name) { throw 'Could not resolve the Ubuntu x64 image.' }
$imageUrn = "Canonical:ubuntu-24_04-lts:server:$($image.name)"
Write-Host "Plan: $VmSize ($cores vCPU / $memory GiB), $Location, $imageUrn"
Write-Host "Resource group: $ResourceGroup; VM: $VmName; source: $Ref; tests: $Tool/$Suite."
Write-Host "Transport: $Transport"
Write-Host "Payload timeout: $MaxRunMinutes minutes; Azure auto-shutdown: timeout + 15 minutes (UTC daily schedule)."
Write-Host 'Paid PAYG compute, disk, public IP, and outbound transfer rates apply. Deallocation does not delete resources.'
if ($Action -eq 'Plan') {
    Write-Host 'Read-only preview. Use -Action Run -Transport RunCommand, or -Action Run -AdminSourceCidr YOUR_SSH_EGRESS_IPV4/32.'
    return
}

$address = $null
if ($Transport -eq 'SSH' -and ($AdminSourceCidr -notmatch '^(\d{1,3}\.){3}\d{1,3}/32$' -or
    -not [Net.IPAddress]::TryParse(($AdminSourceCidr -split '/')[0], [ref]$address) -or
    $address.Equals([Net.IPAddress]::Any))) {
    throw 'Run requires -AdminSourceCidr containing your approved public IPv4 address with /32. Broad ingress is not allowed.'
}
if ($Transport -eq 'RunCommand' -and $MaxRunMinutes -gt 85) {
    throw 'Azure Action Run Command has a 90-minute limit. Use -MaxRunMinutes 85 or less to allow guest cleanup.'
}
if (-not $PSCmdlet.ShouldProcess("$SubscriptionId/$ResourceGroup/$VmName", 'Create/start VM, run validation, download results, and deallocate (paid Azure resources)')) {
    return
}
$commands = if ($Transport -eq 'SSH') { @('ssh', 'scp', 'ssh-keygen') } else { @('ssh-keygen') }
foreach ($command in $commands) { Get-Command $command -ErrorAction Stop | Out-Null }
$payload = Join-Path $PSScriptRoot 'azure-live-validation-linux.sh'
if (-not (Test-Path -LiteralPath $payload)) { throw "Missing payload: $payload" }
$runId = 'sqlsim-' + [guid]::NewGuid().ToString('N')
$runDirectory = Join-Path ([IO.Path]::GetFullPath($OutputDirectory)) $runId
New-Item -ItemType Directory -Path $runDirectory -Force | Out-Null
$SshKeyPath = [IO.Path]::GetFullPath($SshKeyPath)
$keyDirectory = Split-Path -Parent $SshKeyPath
New-Item -ItemType Directory -Path $keyDirectory -Force | Out-Null
if (-not (Test-Path -LiteralPath $SshKeyPath) -and -not (Test-Path -LiteralPath "$SshKeyPath.pub")) {
    Invoke-Transport -Command 'ssh-keygen' -Arguments @('-q', '-t', 'ed25519', '-N', '', '-f', $SshKeyPath)
}
if (-not (Test-Path -LiteralPath $SshKeyPath) -or -not (Test-Path -LiteralPath "$SshKeyPath.pub")) {
    throw 'Both SSH key files are required; existing keys are never overwritten.'
}
$localPayload = Join-Path $runDirectory "$runId.sh"
[IO.File]::WriteAllText($localPayload, (Get-Content -LiteralPath $payload -Raw).Replace("`r`n", "`n"), [Text.UTF8Encoding]::new($false))
$sshOptions = @('-i', $SshKeyPath, '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10',
    '-o', 'ServerAliveInterval=30', '-o', 'ServerAliveCountMax=3',
    '-o', 'StrictHostKeyChecking=accept-new', '-o', "UserKnownHostsFile=$(Join-Path $keyDirectory 'sqlsimtools-validation_known_hosts')")
$mustDeallocate = $false
$testExitCode = $null
$failures = [Collections.Generic.List[string]]::new()
try {
    if (-not $groupExists) {
        Invoke-Azure -Arguments @('group', 'create', '--name', $ResourceGroup, '--location', $Location,
            '--tags', "sqlsimtools-purpose=$purpose") | Out-Null
    }
    $nsgName = "$VmName-nsg"
    Invoke-Azure -Arguments @('network', 'nsg', 'create', '--resource-group', $ResourceGroup, '--name', $nsgName,
        '--location', $Location) | Out-Null
    if ($Transport -eq 'SSH') {
        Invoke-Azure -Arguments @('network', 'nsg', 'rule', 'create', '--resource-group', $ResourceGroup, '--nsg-name', $nsgName,
            '--name', 'AllowAdminSSH', '--priority', '100', '--access', 'Allow', '--direction', 'Inbound',
            '--protocol', 'Tcp', '--source-address-prefixes', $AdminSourceCidr, '--destination-port-ranges', '22') | Out-Null
    } else {
        $rules = @(Invoke-Azure -Arguments @('network', 'nsg', 'rule', 'list', '--resource-group', $ResourceGroup, '--nsg-name', $nsgName))
        if ($rules | Where-Object name -eq 'AllowAdminSSH') {
            Invoke-Azure -Arguments @('network', 'nsg', 'rule', 'delete', '--resource-group', $ResourceGroup,
                '--nsg-name', $nsgName, '--name', 'AllowAdminSSH') | Out-Null
        }
    }
    Invoke-Azure -Arguments @('network', 'nsg', 'rule', 'create', '--resource-group', $ResourceGroup, '--nsg-name', $nsgName,
        '--name', 'DenyOtherInbound', '--priority', '200', '--access', 'Deny', '--direction', 'Inbound',
        '--protocol', '*', '--source-address-prefixes', '*', '--destination-port-ranges', '*') | Out-Null
    $mustDeallocate = $true
    if (-not $vm) {
        Invoke-Azure -Arguments @('vm', 'create', '--resource-group', $ResourceGroup, '--name', $VmName, '--location', $Location,
            '--size', $VmSize, '--image', $imageUrn, '--admin-username', $adminUser, '--authentication-type', 'ssh',
            '--ssh-key-values', "$SshKeyPath.pub", '--nsg', $nsgName, '--nsg-rule', 'NONE',
            '--public-ip-sku', 'Standard', '--storage-sku', 'StandardSSD_LRS', '--os-disk-size-gb', '128',
            '--tags', "sqlsimtools-purpose=$purpose") | Out-Null
    }
    $shutdownTime = [DateTime]::UtcNow.AddMinutes($MaxRunMinutes + 15).ToString('HHmm')
    Invoke-Azure -Arguments @('vm', 'auto-shutdown', '--resource-group', $ResourceGroup, '--name', $VmName,
        '--time', $shutdownTime) | Out-Null
    Write-Host "Azure auto-shutdown backstop configured for $shutdownTime UTC."
    if ($vm) { Invoke-Azure -Arguments @('vm', 'start', '--resource-group', $ResourceGroup, '--name', $VmName) | Out-Null }
    $vm = Get-ValidationVm
    if ($vm.powerState -ne 'VM running') { throw 'VM is not running.' }
    if ($Transport -eq 'RunCommand') {
        $testExitCode = Invoke-ManagedValidation -RunId $runId -RunDirectory $runDirectory -Payload $payload
        if ($testExitCode -ne 0) { $failures.Add("Validation exited $testExitCode. Inspect the downloaded logs.") }
    } else {
    if (-not $vm.publicIps) { throw 'VM has no public IP for SSH.' }
    $target = "$adminUser@$($vm.publicIps)"
    $ready = $false
    $sshDeadline = [DateTime]::UtcNow.AddMinutes(5)
    $attempt = 0
    do {
        $attempt++
        & ssh @sshOptions $target 'sudo -n true' | Out-Host
        if ($LASTEXITCODE -eq 0) { $ready = $true; break }
        Write-Host "Waiting for SSH (attempt $attempt, deadline $($sshDeadline.ToString('HH:mm:ss')) UTC)..."
        Start-Sleep -Seconds 5
    } while ([DateTime]::UtcNow -lt $sshDeadline)
    if (-not $ready) { throw 'SSH did not become ready within five minutes. Check the /32 egress address, firewall, and SSH key.' }
    Push-Location $runDirectory
    try {
        Invoke-Transport -Command 'scp' -Arguments ($sshOptions + @(".\$runId.sh", "${target}:/home/$adminUser/$runId.sh"))
        $remoteCommand = "sudo -n timeout --kill-after=60s ${MaxRunMinutes}m bash /home/$adminUser/$runId.sh '$Ref' '$Tool' '$Suite' '$runId'"
        & ssh @sshOptions $target $remoteCommand | Out-Host
        $testExitCode = $LASTEXITCODE
        if ($testExitCode -ne 0) { $failures.Add("Validation exited $testExitCode. Inspect the downloaded logs.") }
        Invoke-Transport -Command 'scp' -Arguments ($sshOptions + @("${target}:/home/$adminUser/$runId.tar.gz", '.\results.tar.gz'))
    } finally { Pop-Location }
    }
} catch {
    $failures.Add($_.Exception.Message)
} finally {
    if ($mustDeallocate) {
        try {
            # A failed create can still leave an allocated VM.
            if (Get-ValidationVm) { Invoke-VmDeallocation }
        } catch {
            $recovery = ".\scripts\azure-live-validation.ps1 -Action Deallocate -SubscriptionId $SubscriptionId -ResourceGroup $ResourceGroup -VmName $VmName -Location $Location"
            $failures.Add("DEALLOCATION NOT VERIFIED: $($_.Exception.Message) Run $recovery or use the Azure portal immediately.")
        }
    }
    [pscustomobject]@{
        subscriptionId = $SubscriptionId; resourceGroup = $ResourceGroup; vmName = $VmName
        sourceRef = $Ref; tool = $Tool; suite = $Suite; transport = $Transport; exitCode = $testExitCode
        errors = @($failures); completedUtc = [DateTime]::UtcNow.ToString('o')
    } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $runDirectory 'receipt.json')
}
Write-Host "Results: $runDirectory"
if ($failures.Count) { throw ($failures -join "`n") }

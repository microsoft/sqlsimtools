#Requires -Version 7.4
<#
.SYNOPSIS
    Bounded native sqlsim connection diagnostics on disposable GitHub runners.
.DESCRIPTION
    Runs the same metadata query at 1, 3 and 25 connections, five times each.
    Failed trials are retained, not retried. Independent ODBC controls record
    SQL-observed client IPs. TCP control packets on port 1433 are traced across
    the disposable runner's network stack; raw ETL files are not published.
#>
[CmdletBinding()]
[Diagnostics.CodeAnalysis.SuppressMessageAttribute('PSAvoidUsingPlainTextForPassword','',Justification='Matches the suite launcher contract: run-only secret passed as a variable and delivered to the engine on stdin.')]
param(
    [Parameter(Mandatory)][ValidateSet('x64','ARM64')][string]$Architecture,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [Parameter(Mandatory)][ValidatePattern('^sqlsim-arm64-[a-f0-9]{32}\.database\.windows\.net$')][string]$Server,
    [Parameter(Mandatory)][ValidateSet('validation')][string]$Database,
    [Parameter(Mandatory)][ValidateSet('sqlsim')][string]$Username,
    [Parameter(Mandatory)][string]$Password,
    [ValidateRange(0,255)][int]$RetryCount = 3,
    [ValidateRange(1,60)][int]$RetryDelay = 5,
    [ValidateSet('Proxy','Redirect')][string]$ConnectionPolicy = 'Proxy'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = Split-Path $PSScriptRoot -Parent
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
New-Item -ItemType Directory -Path $output -Force | Out-Null
$evidence = [ordered]@{
    status='running';source_commit=(git -C $root rev-parse HEAD)
    architecture=$Architecture;server=$Server;database=$Database
    os_architecture=[Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
    process_architecture=[Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture.ToString()
    os_version=[Environment]::OSVersion.VersionString;runner_image=$env:ImageVersion
    sqlsim_retry_count=$RetryCount;sqlsim_retry_delay_seconds=$RetryDelay
    connection_policy=$ConnectionPolicy
    started_at=[DateTime]::UtcNow.ToString('o');trials=@();control_trials=@();trace_status='pending'
}
$traceStarted = $false
$etl = Join-Path $output 'tcp-control.etl'

function Invoke-Probe {
    param([string]$Name,[string[]]$EngineArguments)
    $start = [Diagnostics.ProcessStartInfo]::new($exe)
    $start.UseShellExecute = $false
    $start.RedirectStandardInput = $true
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $start.WorkingDirectory = Join-Path $root 'sqlsim'
    foreach ($argument in $EngineArguments) { $start.ArgumentList.Add($argument) }
    $process = [Diagnostics.Process]::new()
    $process.StartInfo = $start
    $began = [DateTime]::UtcNow
    $timedOut = $false
    $processStarted = $false
    try {
        if (-not $process.Start()) { throw 'sqlsim diagnostic process did not start.' }
        $processStarted = $true
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        $process.StandardInput.WriteLine($Password)
        $process.StandardInput.Close()
        if (-not $process.WaitForExit(120000)) {
            $timedOut = $true
            $process.Kill($true)
            $process.WaitForExit()
        }
        $text = ($stdout.GetAwaiter().GetResult() + "`n" + $stderr.GetAwaiter().GetResult()).Replace($Password,'[REDACTED]')
        $text | Set-Content -LiteralPath (Join-Path $output "$Name.log") -Encoding utf8
        $result = [ordered]@{
            name=$Name;arguments=$EngineArguments;started_at=$began.ToString('o')
            finished_at=[DateTime]::UtcNow.ToString('o');exit_code=$process.ExitCode;timed_out=$timedOut
            execution_started=($text -match 'Starting execution')
            communication_link_failure=($text -match '08S01|Communication link failure')
        }
        Write-Information "$Name : exit=$($result.exit_code), timeout=$timedOut, 08S01=$($result.communication_link_failure)" -InformationAction Continue
        return [pscustomobject]$result
    } finally {
        if ($processStarted -and -not $process.HasExited) { $process.Kill($true); $process.WaitForExit() }
        $process.Dispose()
    }
}

function Invoke-PacketMonitor {
    param([string[]]$PacketArguments)
    & pktmon @PacketArguments
    if ($LASTEXITCODE -ne 0) { throw "Packet Monitor failed: $($PacketArguments -join ' ')" }
}

function Invoke-OdbcControl {
    param([string]$Name,[int]$Threads)
    $builder = [System.Data.Odbc.OdbcConnectionStringBuilder]::new()
    $builder.Driver = 'ODBC Driver 18 for SQL Server'
    $builder['Server'] = $Server
    $builder['Database'] = $Database
    $builder['UID'] = $Username
    $builder['PWD'] = $Password
    $builder['TrustServerCertificate'] = 'Yes'
    if ($RetryCount -gt 0) {
        $builder['ConnectRetryCount'] = $RetryCount
        $builder['ConnectRetryInterval'] = $RetryDelay
    }
    $connectionString = $builder.ConnectionString
    $began = [DateTime]::UtcNow
    $gate = [Threading.CountdownEvent]::new($Threads)
    try {
    $workers = @(1..$Threads | ForEach-Object -Parallel {
        $ErrorActionPreference = 'Stop'
        $worker = [ordered]@{
            worker=$_;connected=$false;completed_executions=0;client_net_address=$null
            phase='connect';errors=@();started_at=[DateTime]::UtcNow.ToString('o')
        }
        $workerBuilder = [System.Data.Odbc.OdbcConnectionStringBuilder]::new($using:connectionString)
        # A distinct pool key ensures each control worker makes a fresh connection.
        $workerBuilder['APP'] = "sqlsim-control-$using:Name-$_"
        $connection = [System.Data.Odbc.OdbcConnection]::new($workerBuilder.ConnectionString)
        $connection.ConnectionTimeout = 15
        try {
            $startGate = $using:gate
            [void]$startGate.Signal()
            if (-not $startGate.Wait(30000)) { throw 'Independent ODBC startup barrier timed out.' }
            $connection.Open()
            $worker.connected = $true
            $worker.phase = 'client-address'
            $command = $connection.CreateCommand()
            try {
                $command.CommandTimeout = 30
                $command.CommandText = "SELECT CONNECTIONPROPERTY('client_net_address')"
                $address = $command.ExecuteScalar()
                if ($address -isnot [DBNull]) { $worker.client_net_address = [string]$address }
                $worker.phase = 'query'
                $command.CommandText = 'SELECT * FROM sys.objects'
                foreach ($iteration in 1..10) {
                    $reader = $command.ExecuteReader()
                    try {
                        do { while ($reader.Read()) { } } while ($reader.NextResult())
                    } finally { $reader.Dispose() }
                    $worker.completed_executions++
                }
                $worker.phase = 'completed'
            } finally { $command.Dispose() }
        } catch [System.Data.Odbc.OdbcException] {
            $worker.errors = @($_.Exception.Errors | ForEach-Object {
                @{sql_state=$_.SQLState;native_error=$_.NativeError;message=$_.Message.Replace($using:Password,'[REDACTED]')}
            })
        } finally {
            $connection.Dispose()
            $worker.finished_at = [DateTime]::UtcNow.ToString('o')
        }
        [pscustomobject]$worker
    } -ThrottleLimit $Threads -TimeoutSeconds 120)
    } finally { $gate.Dispose() }
    $result = [pscustomobject]@{
        name=$Name;threads=$Threads;started_at=$began.ToString('o');finished_at=[DateTime]::UtcNow.ToString('o')
        workers=@($workers | Sort-Object worker)
        failed_workers=@($workers | Where-Object { -not $_.connected -or $_.completed_executions -ne 10 -or $_.errors.Count }).Count
    }
    $result | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $output "$Name.json") -Encoding utf8
    if ($workers.Count -ne $Threads) { throw "Independent ODBC control did not return every worker: $Name" }
    Write-Information "$Name : $($result.failed_workers)/$Threads workers failed" -InformationAction Continue
    return $result
}

try {
    if (-not $IsWindows -or $env:GITHUB_ACTIONS -ne 'true' -or
        $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or
        $evidence.os_architecture -ne $Architecture -or $evidence.process_architecture -ne $Architecture) {
        throw 'Diagnostics require a matching native, disposable GitHub-hosted Windows runner.'
    }
    Add-Type -AssemblyName System.Reflection.Metadata
    $exe = Join-Path $root "sqlsim\build\$Architecture\Release\sqlsim.exe"
    $registration = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\ODBC\ODBCINST.INI\ODBC Driver 18 for SQL Server'
    $machine = if ($Architecture -eq 'x64') { 'Amd64' } else { 'Arm64' }
    foreach ($path in @($exe,$registration.Driver)) {
        $stream = [IO.File]::OpenRead($path)
        try {
            $reader = [System.Reflection.PortableExecutable.PEReader]::new($stream)
            try {
                if ($reader.PEHeaders.CoffHeader.Machine.ToString() -ne $machine) { throw "Non-native PE: $path" }
            } finally { $reader.Dispose() }
        } finally { $stream.Dispose() }
    }
    $evidence.odbc_version = (Get-Item -LiteralPath $registration.Driver).VersionInfo.FileVersion
    $evidence.engine_sha256 = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
    $evidence.driver_sha256 = (Get-FileHash -LiteralPath $registration.Driver -Algorithm SHA256).Hash
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $evidence.visual_studio = & $vswhere -latest -products '*' -property installationVersion
    if ($LASTEXITCODE -ne 0) { throw 'Visual Studio version lookup failed.' }
    $addresses = @([Net.Dns]::GetHostAddresses($Server) | Where-Object AddressFamily -eq InterNetwork |
        ForEach-Object { $_.ToString() })
    if (-not $addresses.Count -or $addresses.Count -gt 10) { throw 'Unexpected Azure SQL IPv4 resolution.' }
    $evidence.remote_ipv4 = $addresses
    $evidence.local_ipv4 = @(Get-NetIPAddress -AddressFamily IPv4 | Select-Object -ExpandProperty IPAddress)
    Invoke-PacketMonitor @('filter','remove')
    foreach ($flag in 'SYN','FIN','RST') {
        $filter = @('filter','add',"sqlsim-$flag",'-t','TCP',$flag)
        if ($ConnectionPolicy -eq 'Proxy') { $filter += @('-p','1433') }
        Invoke-PacketMonitor $filter
    }
    Invoke-PacketMonitor @('start','--capture','--comp','all','--pkt-size','64',
        '--file-size','32','--log-mode','circular','--file-name',$etl)
    $traceStarted = $true
    Invoke-PacketMonitor @('status')
    $auth = @('-S',$Server,'-d',$Database,'-U',$Username,'-P','-')
    if ($RetryCount -gt 0) { $auth += @('-retry',"$RetryCount",'-retrydelay',"$RetryDelay") }
    $ready = $false
    $deadline = [DateTime]::UtcNow.AddMinutes(5)
    $attempt = 0
    do {
        $attempt++
        $probe = Invoke-Probe "readiness-$attempt" ($auth + @('-Q','SELECT 1','-n','4','-l','10','-json'))
        if ($probe.exit_code -eq 0 -and -not $probe.timed_out) {
            Get-Content -LiteralPath (Join-Path $output "readiness-$attempt.log") -Raw | ConvertFrom-Json | Out-Null
            $ready = $true
            break
        }
        Start-Sleep -Seconds 10
    } while ([DateTime]::UtcNow -lt $deadline)
    if (-not $ready) { throw 'Four-connection readiness did not succeed before the diagnostic deadline.' }
    $evidence.server_probe = Invoke-Probe 'server-version' ($auth + @('-Q','SELECT @@VERSION AS server_version','-json'))
    if ($evidence.server_probe.exit_code -eq 0) {
        Get-Content -LiteralPath (Join-Path $output 'server-version.log') -Raw | ConvertFrom-Json | Out-Null
    }
    $deadline = [DateTime]::UtcNow.AddMinutes(10)
    foreach ($round in 1..5) {
        foreach ($threads in 1,3,25) {
            if ([DateTime]::UtcNow -ge $deadline) { throw 'Diagnostic trial deadline exceeded; incomplete comparison.' }
            $trial = Invoke-Probe "round-$round-n$threads" ($auth +
                @('-Q','SELECT * FROM sys.objects','-n',"$threads",'-r','10','-q'))
            $trial | Add-Member -NotePropertyName threads -NotePropertyValue $threads
            $evidence.trials += $trial
            Start-Sleep -Seconds 2
        }
        $evidence.control_trials += Invoke-OdbcControl "control-round-$round-n25" 25
    }
    $evidence.failed_trials = @($evidence.trials | Where-Object { $_.exit_code -ne 0 -or $_.timed_out }).Count
    $evidence.status = 'completed'
} catch {
    $evidence.status = 'failed'
    $evidence.error = $_.Exception.Message.Replace($Password,'[REDACTED]')
    throw
} finally {
    try {
        if ($traceStarted) {
            Invoke-PacketMonitor @('stop')
            $traceStarted = $false
            Invoke-PacketMonitor @('etl2txt',$etl,'--out',(Join-Path $output 'tcp-control.txt'),'--brief')
            $evidence.trace_status = 'captured'
        }
    } finally {
        if (Test-Path -LiteralPath $etl) { Remove-Item -LiteralPath $etl }
        $evidence.finished_at = [DateTime]::UtcNow.ToString('o')
        $evidence | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $output 'connection-diagnostics.json') -Encoding utf8
    }
}

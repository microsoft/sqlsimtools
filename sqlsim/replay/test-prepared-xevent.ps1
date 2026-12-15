<#
.SYNOPSIS
    Capture actual prepared RPCs and replay their unmodified XEvent payloads.
.DESCRIPTION
    Requires SQL Server and permission to create/read/drop a server XEvent
    session. Uses a bounded, application-filtered ring buffer and read-only
    queries. Supports Windows or SQL authentication; no credentials are saved.
    The owned XEvent session is removed even if capture or replay fails.
#>
param(
    [string]$Server = "localhost",
    [string]$Database = "tempdb",
    [string]$Username = "",
    [string]$Password = "",
    [string]$SqlsimExecutable = "",
    [string]$OutputDirectory = (Join-Path ([IO.Path]::GetTempPath()) ("sqlsim-prepared-xevent-" + [guid]::NewGuid().ToString("N")))
)

$ErrorActionPreference = "Stop"
if ([bool]$Username -ne [bool]$Password) { throw "Supply both Username and Password, or neither for Windows authentication" }
$toolRoot = Split-Path $PSScriptRoot -Parent
$exe = if ($SqlsimExecutable) {
    $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($SqlsimExecutable)
} else { Join-Path $toolRoot "build\x64\Release\sqlsim.exe" }
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Build sqlsim first; executable not found: $exe" }
$outputPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
[void][IO.Directory]::CreateDirectory($outputPath)
$identity = "sqlsim_prepared_" + [guid]::NewGuid().ToString("N")
$builder = [System.Data.Odbc.OdbcConnectionStringBuilder]::new()
$builder.Driver = "ODBC Driver 18 for SQL Server"
$builder["Server"] = $Server
$builder["Database"] = $Database
$builder["TrustServerCertificate"] = "Yes"
if ($Username) {
    $builder["UID"] = $Username
    $builder["PWD"] = $Password
    $auth = @("-U", $Username, "-P", "-")
} else {
    $builder["Trusted_Connection"] = "Yes"
    $auth = @("-E")
}
$builder["APP"] = "${identity}_admin"
$admin = [System.Data.Odbc.OdbcConnection]::new($builder.ConnectionString)
$connections = [System.Collections.Generic.List[System.Data.Odbc.OdbcConnection]]::new()
$created = $false

function Invoke-CaptureSql {
    param([string]$Sql, [switch]$Scalar)
    $command = $admin.CreateCommand()
    try {
        $command.CommandTimeout = 10
        $command.CommandText = $Sql
        if ($Scalar) { return $command.ExecuteScalar() }
        [void]$command.ExecuteNonQuery()
    } finally { $command.Dispose() }
}

function Invoke-PreparedRpc {
    param([System.Data.Odbc.OdbcConnection]$Connection, [string]$Procedure, [object[]]$Values, [switch]$OutputHandle)
    $command = $Connection.CreateCommand()
    try {
        $command.CommandTimeout = 10
        $command.CommandText = "{CALL sys.$Procedure(" + ((@("?") * $Values.Count) -join ",") + ")}"
        for ($i = 0; $i -lt $Values.Count; $i++) {
            $temporal = $Values[$i] -is [hashtable]
            $type = if ($temporal) { [System.Data.Odbc.OdbcType]::DateTime }
            elseif (($OutputHandle -and $i -eq 0) -or $Values[$i] -is [int]) {
                [System.Data.Odbc.OdbcType]::Int
            } else { [System.Data.Odbc.OdbcType]::NVarChar }
            $parameter = $command.Parameters.Add("p$i", $type)
            if ($type -eq [System.Data.Odbc.OdbcType]::NVarChar) { $parameter.Size = 4000 }
            if ($temporal) {
                $parameter.Precision = 27
                $parameter.Scale = $Values[$i].Scale
                $parameter.Value = $Values[$i].Timestamp
            } else {
                $parameter.Value = if ($null -eq $Values[$i]) { [DBNull]::Value } else { $Values[$i] }
            }
            if ($OutputHandle -and $i -eq 0) { $parameter.Direction = [System.Data.ParameterDirection]::Output }
        }
        [void]$command.ExecuteNonQuery()
        if ($OutputHandle) {
            $handle = $command.Parameters[0].Value
            if ($handle -isnot [int] -or $handle -le 0) { throw "SQL Server did not return a prepared handle" }
            return $handle
        }
    } finally { $command.Dispose() }
}

try {
    $admin.Open()
    $version = Invoke-CaptureSql "SELECT CONVERT(nvarchar(128),SERVERPROPERTY('ProductVersion'))" -Scalar
    $created = $true
    Invoke-CaptureSql @"
CREATE EVENT SESSION [$identity] ON SERVER
ADD EVENT sqlserver.rpc_completed(
    SET collect_data_stream=(1)
    ACTION(sqlserver.session_id,sqlserver.database_name)
    WHERE sqlserver.client_app_name=N'$identity')
ADD TARGET package0.ring_buffer(SET MAX_EVENTS_LIMIT=100,MAX_MEMORY=1024)
WITH(MAX_MEMORY=2048 KB,MAX_DISPATCH_LATENCY=1 SECONDS);
"@
    Invoke-CaptureSql "ALTER EVENT SESSION [$identity] ON SERVER STATE=START"
    $builder["APP"] = $identity
    # Keep both connections open so pooling cannot recycle one captured session.
    for ($session = 0; $session -lt 2; $session++) {
        $connection = [System.Data.Odbc.OdbcConnection]::new($builder.ConnectionString)
        $connections.Add($connection)
        $connection.Open()
    }
    foreach ($connection in $connections) {
        $handle = Invoke-PreparedRpc $connection sp_prepexec @($null, $null, "SELECT 42 AS captured_value") -OutputHandle
        Invoke-PreparedRpc $connection sp_execute @($handle)
        Invoke-PreparedRpc $connection sp_execute @($handle)
        Invoke-PreparedRpc $connection sp_unprepare @($handle)

        Invoke-PreparedRpc $connection sp_executesql @(
            "IF @_msparam_0<>42 OR @label<>N'O''Brien' THROW 51000,'Captured named values changed',1; SELECT @_msparam_0,@_msparam_0,N'@p1 ?',@label",
            "@_msparam_0 int, @label nvarchar(50)", 42, "O'Brien")

        $handle = Invoke-PreparedRpc $connection sp_prepexec @($null, "@value int",
            "IF @value<>42 THROW 51000,'Captured integer changed',1; SELECT @value,@value", 42) -OutputHandle
        Invoke-PreparedRpc $connection sp_execute @($handle, 42)
        Invoke-PreparedRpc $connection sp_unprepare @($handle)

        $handle = Invoke-PreparedRpc $connection sp_prepare @($null, "@label nvarchar(50), @number int",
            "IF @label<>N'O''Brien' OR @number<>42 THROW 51000,'Captured values changed',1; SELECT @number,@label,N'@number'") -OutputHandle
        Invoke-PreparedRpc $connection sp_execute @($handle, "O'Brien", 42)
        Invoke-PreparedRpc $connection sp_unprepare @($handle)

        Invoke-PreparedRpc $connection sp_executesql @(
            "IF @v IS NULL OR @v<>CONVERT(datetime2(0),'2026-02-03T04:05:06',126) THROW 51000,'Captured whole seconds changed',1; SELECT @v,@v",
            "@v datetime2(0)", @{Timestamp = [datetime]'2026-02-03T04:05:06'; Scale = 0})
        # System.Data.Odbc sends DateTime values at millisecond precision even
        # with scale 7. Assert the actual transmitted value, not discarded ticks.
        $fractional = @{Timestamp = ([datetime]'2026-02-03T04:05:06').AddMilliseconds(123); Scale = 7}
        $handle = Invoke-PreparedRpc $connection sp_prepexec @($null, "@v datetime2(7), @isNull int",
            "IF (@isNull=1 AND @v IS NOT NULL) OR (@isNull=0 AND (@v IS NULL OR @v<>CONVERT(datetime2(7),'2026-02-03T04:05:06.1230000',126))) THROW 51000,'Captured fractional seconds or NULL changed',1; SELECT @v,@v",
            $fractional, 0) -OutputHandle
        Invoke-PreparedRpc $connection sp_execute @($handle, $fractional, 0)
        Invoke-PreparedRpc $connection sp_execute @($handle, @{Timestamp = [DBNull]::Value; Scale = 7}, 1)
        Invoke-PreparedRpc $connection sp_unprepare @($handle)
    }
    foreach ($connection in $connections) { $connection.Close() }
    $snapshot = ""
    for ($attempt = 0; $attempt -lt 30; $attempt++) {
        $snapshot = Invoke-CaptureSql @"
SELECT CONVERT(nvarchar(max),target_data)
FROM sys.dm_xe_session_targets AS target
JOIN sys.dm_xe_sessions AS session ON target.event_session_address=session.address
WHERE session.name=N'$identity' AND target.target_name=N'ring_buffer'
"@ -Scalar
        $capture = [xml]$snapshot
        if (@($capture.RingBufferTarget.event).Count -ge 32) { break }
        Start-Sleep -Milliseconds 200
    }
    $events = @($capture.RingBufferTarget.event)
    [IO.File]::WriteAllText((Join-Path $outputPath "capture-target.xml"), $snapshot)
    $replayFile = Join-Path $outputPath "captured-replay.xml"
    [IO.File]::WriteAllText($replayFile, "<replay>`n" + (($events | ForEach-Object OuterXml) -join "`n") + "`n</replay>")
    if ($capture.RingBufferTarget.truncated -eq "1" -or [int]$capture.RingBufferTarget.droppedCount -ne 0 -or $events.Count -ne 32) {
        throw "Expected exactly 32 real RPC events without dropped/truncated capture data; found $($events.Count)"
    }
    $counts = @{}
    $inlinePrepexec = $false
    foreach ($event in $events) {
        $procedure = $event.SelectSingleNode("data[@name='object_name']/value").InnerText
        $statement = $event.SelectSingleNode("data[@name='statement']/value").InnerText
        if (-not $event.SelectSingleNode("data[@name='data_stream']/value").InnerText) {
            throw "Actual capture omitted raw RPC data_stream"
        }
        if (-not $counts.ContainsKey($procedure)) { $counts[$procedure] = 0 }
        $counts[$procedure]++
        if ($procedure -eq "sp_prepexec" -and $statement -match '(?is)\bset\s+@\w+\s*=\s*\d+.*\bexec\b.*sp_prepexec.*\bselect\s+@\w+') {
            $inlinePrepexec = $true
        }
    }
    foreach ($procedure in @("sp_prepexec", "sp_prepare", "sp_execute", "sp_unprepare", "sp_executesql")) {
        if (-not $counts[$procedure]) { throw "Actual capture did not contain $procedure" }
    }
    if (-not $inlinePrepexec) { throw "Actual capture did not reproduce the reported inline sp_prepexec wrapper" }
    $wholeEvent = @($events | Where-Object {
        $_.SelectSingleNode("data[@name='statement']/value").InnerText.Contains("Captured whole seconds changed")
    })[0].CloneNode($true)
    $statementNode = $wholeEvent.SelectSingleNode("data[@name='statement']/value")
    $originalStatement = $statementNode.InnerText
    $statementNode.InnerText = [regex]::Replace($originalStatement,
        ",[Nn]?'2026-02-03 04:05:06(?:\.\d+)?'\s*$", ",'2026-02-03 04:05:06.1991286848'")
    if ($statementNode.InnerText -eq $originalStatement) { throw "Could not construct malformed-display regression" }
    $malformedFile = Join-Path $outputPath "malformed-display-replay.xml"
    [IO.File]::WriteAllText($malformedFile, "<replay>" + $wholeEvent.OuterXml + "</replay>")
    # Only the display literal changes; the actual typed payload and SQL assertion
    # remain unchanged. A text-only/truncating implementation must not pass.
    $inputs = @(
        @{ label = ""; file = $replayFile; fast = 64; stress = 88 },
        @{ label = "malformed-display-"; file = $malformedFile; fast = 2; stress = 4 }
    )
    $runs = @()
    foreach ($inputCase in $inputs) {
    foreach ($mode in @("fast", "stress")) {
        $arguments = @("-S", $Server, "-d", $Database) + $auth +
            @("-replay", $mode, "-replayfile", $inputCase.file, "-r", "2", "-json", "-querystats", "-l", "5", "-t", "10")
        if ($mode -eq "stress") { $arguments += @("-n", "2") }
        $output = if ($Username) { $Password | & $exe @arguments } else { & $exe @arguments }
        $exitCode = $LASTEXITCODE
        $result = ($output -join "`n") | ConvertFrom-Json
        $expected = $inputCase[$mode]
        if ($exitCode -ne 0 -or -not $result.success -or $result.metrics.errors.total -ne 0 -or
            $result.replay_summary.result.events -ne $expected -or $result.replay_summary.result.ok -ne $expected -or
            $result.replay_summary.result.error -ne 0 -or $result.replay_summary.result.abort -ne 0 -or
            $result.query_stats.totals.executions -ne $expected -or $result.query_stats.totals.failures -ne 0) {
            throw "Actual XEvent $mode replay failed: $($output -join [Environment]::NewLine)"
        }
        [IO.File]::WriteAllText((Join-Path $outputPath "$($inputCase.label)$mode-results.json"), ($output -join "`n"))
        $runs += @{ mode = $inputCase.label + $mode; events = $expected; errors = 0 }
    }
    }
    $receipt = @{
        status = "passed"; server_version = $version; captured_events = $events.Count
        rpc_counts = $counts; inline_prepexec_wrapper = $inlinePrepexec; runs = $runs
        engine_sha256 = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
        capture_sha256 = (Get-FileHash -LiteralPath $replayFile -Algorithm SHA256).Hash
        tested_at_utc = [datetime]::UtcNow.ToString("o")
    }
} finally {
    try {
        foreach ($connection in $connections) { $connection.Dispose() }
    } finally {
        try {
            if ($created) {
                Invoke-CaptureSql "IF EXISTS(SELECT 1 FROM sys.server_event_sessions WHERE name=N'$identity') DROP EVENT SESSION [$identity] ON SERVER"
                if ([int](Invoke-CaptureSql "SELECT COUNT(*) FROM sys.server_event_sessions WHERE name=N'$identity'" -Scalar) -ne 0) {
                    throw "Owned XEvent session was not deleted: $identity"
                }
            }
        } finally { $admin.Dispose() }
    }
}
$receipt.cleanup = "session_deleted"
$receipt | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $outputPath "receipt.json") -Encoding utf8
Write-Host "Actual prepared RPC capture/replay passed. Evidence: $outputPath"
$receipt | ConvertTo-Json -Depth 6

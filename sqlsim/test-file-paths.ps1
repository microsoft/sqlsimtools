#!/usr/bin/env pwsh

<#
.SYNOPSIS
    Offline regression checks for file-path handling; no SQL Server is used.
.PARAMETER SqlsimExecutable
    Built sqlsim executable. Defaults to the current platform's Release build.
#>
param([string]$SqlsimExecutable = "")

$ErrorActionPreference = 'Stop'
if (-not $SqlsimExecutable) {
    $SqlsimExecutable = if ($IsWindows) {
        Join-Path $PSScriptRoot 'build\x64\Release\sqlsim.exe'
    } else {
        Join-Path $PSScriptRoot 'build/linux-x64/sqlsim'
    }
}
$executable = (Resolve-Path -LiteralPath $SqlsimExecutable).Path
$root = Join-Path ([IO.Path]::GetTempPath()) ("sqlsim-paths-" + [guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($root) | Out-Null
$passed = 0

function Assert-PathResult {
    param([string]$Name, [string[]]$Arguments, [string]$Expected)

    $start = [Diagnostics.ProcessStartInfo]::new($executable)
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    foreach ($argument in (@('-S', 'localhost', '-E') + $Arguments)) {
        $start.ArgumentList.Add($argument)
    }
    $process = [Diagnostics.Process]::Start($start)
    try {
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit(10000)) {
            throw "$Name did not finish during file validation."
        }
        $output = $stdout.GetAwaiter().GetResult() + $stderr.GetAwaiter().GetResult()
        if ($process.ExitCode -ne 1 -or $output -notmatch $Expected -or
            $output -match 'File path exceeds maximum length|Replay file path exceeds maximum length') {
            throw "$Name failed (exit $($process.ExitCode)): $output"
        }
        Write-Host "PASS: $Name"
        $script:passed++
    } finally {
        if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
        $process.Dispose()
    }
}

try {
    $missing = Join-Path $root 'missing'
    Assert-PathResult 'Missing input includes OS reason' @('-i', "$missing.sql") `
        'Cannot open input file: .+ \([^)]+\)'
    Assert-PathResult 'Missing replay includes OS reason' @('-replay', 'fast', '-replayfile', "$missing.xml") `
        'Cannot open replay file: .+ \([^)]+\)'
    Assert-PathResult 'Missing workload includes OS reason' @('-workload', "$missing.json") `
        'Cannot open workload file: .+ \([^)]+\)'

    $workload = Join-Path $root 'workload.json'
    @{ workloads = @(@{ file = "$missing.sql" }) } | ConvertTo-Json -Depth 3 |
        Set-Content -LiteralPath $workload -Encoding utf8
    Assert-PathResult 'Missing workload script includes OS reason' @('-workload', $workload) `
        'Cannot open workload script file: .+ \([^)]+\)'

    $output = Join-Path (Join-Path $root 'missing-directory') 'result.json'
    Assert-PathResult 'Output open failure includes OS reason' @('-Q', 'SELECT 1', '-o', $output) `
        'Cannot open output file: .+ \([^)]+\)'
    Assert-PathResult 'Final JSON open failure includes OS reason' @('-Q', 'SELECT 1', '-stream-json', '-json', '-o', $output) `
        'Cannot open final JSON file: .+ \([^)]+\)'

    $tooLong = ('x' * 5000) + '.sql'
    $expected = if ($IsWindows) {
        'Cannot open input file: .+ \(.*Windows paths longer than 259'
    } else {
        'Cannot open input file: .+ \(File name too long\)'
    }
    Assert-PathResult 'Overlong input reaches OS validation' @('-i', $tooLong) $expected

    if ($IsWindows) {
        $extendedRoot = if ($root.StartsWith('\\')) { '\\?\UNC\' + $root.Substring(2) } else { '\\?\' + $root }
        $directory = $extendedRoot
        while ($directory.Length -lt 4200) {
            $directory = Join-Path $directory ('p' * 100)
        }
        [IO.Directory]::CreateDirectory($directory) | Out-Null
        $inputFile = Join-Path $directory 'empty.sql'
        [IO.File]::WriteAllText($inputFile, '')
        Assert-PathResult "Extended input opens above 4096 characters ($($inputFile.Length))" @('-i', $inputFile) `
            'No batches found in input file:'
        $replayFile = Join-Path $directory 'empty.xml'
        [IO.File]::WriteAllText($replayFile, '')
        Assert-PathResult "Extended replay opens above 4096 characters ($($replayFile.Length))" `
            @('-replay', 'fast', '-replayfile', $replayFile) 'Replay file is empty'

        $suiteRoot = Join-Path $root 'suite'
        [IO.Directory]::CreateDirectory($suiteRoot) | Out-Null
        foreach ($suite in @('smoke-test.ps1', 'full-test-suite.ps1', 'test-replay.ps1')) {
            Copy-Item -LiteralPath (Join-Path $PSScriptRoot $suite) -Destination $suiteRoot
        }
        $probe = Join-Path $root 'selected engine [ARM64].ps1'
        [IO.File]::WriteAllText($probe, @'
[IO.File]::AppendAllText($env:SQLSIM_SELECTOR_RECEIPT, "selected`n")
if ($env:SQLSIM_SELECTOR_ARGUMENTS) {
    [IO.File]::AppendAllText($env:SQLSIM_SELECTOR_ARGUMENTS, (ConvertTo-Json -InputObject @($args) -Compress) + "`n")
}
Write-Output 'selection probe'
exit 1
'@)
        foreach ($suite in @('smoke-test.ps1', 'full-test-suite.ps1', 'test-replay.ps1')) {
            $receipt = Join-Path $root "$suite.receipt"
            $start = [Diagnostics.ProcessStartInfo]::new((Get-Process -Id $PID).Path)
            $start.WorkingDirectory = $root
            $start.UseShellExecute = $false
            $start.RedirectStandardOutput = $true
            $start.RedirectStandardError = $true
            $start.Environment['SQLSIM_SELECTOR_RECEIPT'] = $receipt
            $argumentsReceipt = Join-Path $root "$suite.arguments.jsonl"
            $start.Environment['SQLSIM_SELECTOR_ARGUMENTS'] = $argumentsReceipt
            $arguments = @('-NoProfile', '-File', (Join-Path $suiteRoot $suite),
                '-SqlsimExecutable', '.\selected engine [ARM64].ps1')
            if ($suite -eq 'test-replay.ps1') { $arguments += '-SkipOnline' }
            else { $arguments += @('-SkipBuild','-Server','selected-server','-Database','selected-database',
                '-Username','selected-user','-Password','selected-test-password','-RetryCount','3','-RetryDelay','5') }
            if ($suite -eq 'full-test-suite.ps1') { $arguments += '-StopOnError' }
            foreach ($argument in $arguments) { $start.ArgumentList.Add($argument) }
            $process = [Diagnostics.Process]::Start($start)
            try {
                $stdout = $process.StandardOutput.ReadToEndAsync()
                $stderr = $process.StandardError.ReadToEndAsync()
                if (-not $process.WaitForExit(30000)) { throw "$suite selector probe timed out." }
                $log = $stdout.GetAwaiter().GetResult() + $stderr.GetAwaiter().GetResult()
                if ($process.ExitCode -ne 1 -or -not (Test-Path -LiteralPath $receipt)) {
                    throw "$suite did not launch the selected caller-relative executable: $log"
                }
                if ($suite -eq 'full-test-suite.ps1' -and $log -notmatch 'Smoke tests: FAILED') {
                    throw 'The full suite did not exercise its nested smoke suite.'
                }
                if ($suite -ne 'test-replay.ps1') {
                    $retryRecords = @(Get-Content -LiteralPath $argumentsReceipt | ForEach-Object { ,($_ | ConvertFrom-Json) })
                    $liveQueries = @($retryRecords | Where-Object { $_ -contains 'SELECT * FROM sys.objects' })
                    if (-not $liveQueries.Count) { throw 'No live retry probes executed.' }
                    foreach ($query in $liveQueries) {
                        if ($query -notcontains '-retry' -or $query[[array]::IndexOf($query,'-retry')+1] -ne '3' -or
                            $query -notcontains '-retrydelay' -or $query[[array]::IndexOf($query,'-retrydelay')+1] -ne '5') {
                            throw 'Explicit retry settings did not reach smoke/nested-smoke live invocations.'
                        }
                    }
                }
                if ($suite -eq 'smoke-test.ps1') {
                    $records = @(Get-Content -LiteralPath $argumentsReceipt | ForEach-Object { ,($_ | ConvertFrom-Json) })
                    $queries = @($records | Where-Object { $_ -contains 'SELECT * FROM sys.objects' })
                    foreach ($query in $queries) {
                        if ($query[[array]::IndexOf($query,'-S')+1] -ne 'selected-server' -or
                            $query[[array]::IndexOf($query,'-d')+1] -ne 'selected-database' -or $query -contains '-E') {
                            throw 'Smoke explicit connection checks ignored the configured SQL-auth target.'
                        }
                    }
                    if (-not $queries.Count) { throw 'Smoke target probes did not execute.' }
                    Write-Host 'PASS: Smoke connection checks honor the configured target/authentication'
                    $passed++
                    $performance = @($records | Where-Object { $_ -contains '-json' -and $_ -contains '5000' })
                    if ($performance.Count -ne 2) { throw 'Both thread-scaling invocations were not exercised.' }
                    foreach ($query in $performance) {
                        if ($query -notcontains '-d' -or $query[[array]::IndexOf($query,'-d')+1] -ne 'selected-database') {
                            throw 'Smoke performance checks did not select the configured database.'
                        }
                    }
                    Write-Host 'PASS: Smoke thread-scaling checks use the configured database'
                    $passed++
                }
                Write-Host "PASS: $suite uses the selected caller-relative executable"
                $passed++
            } finally {
                if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
                $process.Dispose()
            }
        }
    }
    Write-Host "File-path regression checks: $passed passed."
} finally {
    [IO.Directory]::Delete($root, $true)
}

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
            @('-replay', 'fast', '-replayfile', $replayFile) 'Replay file is empty:'
    }
    Write-Host "File-path regression checks: $passed passed."
} finally {
    [IO.Directory]::Delete($root, $true)
}

#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Validate native Windows ARM64 engines; optionally run live SQL suites.
.PARAMETER OutputDirectory
    Directory for the JSON evidence and suite logs.
.PARAMETER Live
    Run live suites against an explicitly selected dedicated SQL target.
    Pass credentials as PowerShell variables, not child-process arguments.
.PARAMETER RetryCount
    Optional native sqlsim ODBC recovery count; zero preserves driver defaults.
.PARAMETER RetryDelay
    Delay in seconds between native ODBC recovery attempts.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$OutputDirectory,
    [switch]$Live,
    [string]$Server = "",
    [string]$Database = "",
    [string]$UseToken = "",
    [string]$Username = "",
    [string]$Password = "",
    [ValidateRange(0,255)][int]$RetryCount = 0,
    [ValidateRange(1,60)][int]$RetryDelay = 5
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = Split-Path $PSScriptRoot -Parent
$output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
New-Item -ItemType Directory -Path $output -Force | Out-Null
$evidence = [ordered]@{
    status = 'running'
    source_commit = (git -C $root rev-parse HEAD)
    os_architecture = [Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
    process_architecture = [Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture.ToString()
    checks = @()
    live_status = if ($Live) { 'pending' } else { 'not_requested' }
    authentication = if (-not $Live) { 'not_requested' } elseif ($UseToken) { 'access_token' } else { 'sql' }
    sqlsim_retry_count = $RetryCount
    sqlsim_retry_delay_seconds = $RetryDelay
    started_at = [DateTime]::UtcNow.ToString('o')
}

function Assert-Arm64Pe {
    param([string]$Path)
    $stream = [IO.File]::OpenRead($Path)
    Push-Location (Join-Path $root 'sqlsim')
    try {
        $reader = [System.Reflection.PortableExecutable.PEReader]::new($stream)
        try {
            if ($reader.PEHeaders.CoffHeader.Machine -ne [System.Reflection.PortableExecutable.Machine]::Arm64) {
                throw "Not a native ARM64 binary: $Path"
            }
        } finally { $reader.Dispose() }
    } finally { $stream.Dispose() }
}

try {
    if (-not $IsWindows -or $evidence.os_architecture -ne 'Arm64' -or
        $evidence.process_architecture -ne 'Arm64') {
        throw 'Validation requires Windows ARM64 hardware and native ARM64 PowerShell; emulation does not qualify.'
    }
    if ($Live -and (-not $Server -or -not $Database -or
        ($UseToken -and ($Username -or $Password)) -or
        (-not $UseToken -and (-not $Username -or -not $Password)))) {
        throw 'Live validation requires a dedicated server/database and exactly one token or SQL authentication mode.'
    }
    Add-Type -AssemblyName System.Reflection.Metadata
    $exe = Join-Path $root 'sqlsim\build\ARM64\Release\sqlsim.exe'
    $parser = Join-Path $root 'sqlsim\build\ARM64\Release\replay-parser-tests.exe'
    Assert-Arm64Pe $exe
    Assert-Arm64Pe $parser
    $registration = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\ODBC\ODBCINST.INI\ODBC Driver 18 for SQL Server'
    Assert-Arm64Pe $registration.Driver
    $evidence.odbc_version = (Get-Item -LiteralPath $registration.Driver).VersionInfo.FileVersion
    $evidence.checks += 'native_arm64_pe_and_odbc'

    $python = @'
import importlib.metadata as metadata
import json
import sysconfig
import mssql_python
assert sysconfig.get_platform() == "win-arm64", "Python is not native ARM64"
driver = metadata.distribution("mssql-python")
assert driver.version == "1.19.0", "Unexpected Python driver version"
assert "win_arm64" in driver.read_text("WHEEL"), "Python driver wheel is not ARM64"
print(json.dumps({"platform": sysconfig.get_platform(), "mssql_python": driver.version}))
'@
    $pythonResult = python -c $python
    if ($LASTEXITCODE -ne 0) { throw 'Native ARM64 Python/driver validation failed.' }
    $evidence.python = ($pythonResult -join "`n") | ConvertFrom-Json
    $evidence.checks += 'native_arm64_python_driver'

    & $parser
    if ($LASTEXITCODE -ne 0) { throw 'Native replay parser/storage validation failed.' }
    & $parser --connection-barrier
    if ($LASTEXITCODE -ne 0) { throw 'Native connection startup synchronization checks failed.' }
    $evidence.checks += 'connection_startup_barrier'
    foreach ($argument in @('--spool-failure', '--large')) {
        & $parser $argument
        if ($LASTEXITCODE -ne 0) { throw 'Native replay parser/storage validation failed.' }
    }
    $evidence.checks += 'replay_parser_storage_large'
    & (Join-Path $root 'sqlsim\test-replay.ps1') -SkipOnline -SqlsimExecutable $exe
    if ($LASTEXITCODE -ne 0) { throw 'ARM64 replay CLI checks failed.' }
    & (Join-Path $root 'sqlsim\test-file-paths.ps1') -SqlsimExecutable $exe
    if ($LASTEXITCODE -ne 0) { throw 'ARM64 file-path checks failed.' }
    $evidence.checks += 'replay_cli_and_file_paths'
    Push-Location (Join-Path $root 'sqlpysim')
    try {
        python -m unittest discover -s tests -p 'test_*.py' -v
        if ($LASTEXITCODE -ne 0) { throw 'Native ARM64 Python unit tests failed.' }
    } finally { Pop-Location }
    $evidence.checks += 'python_unit_tests'

    if ($Live) {
        $engineAuth = if ($UseToken) { @('-T','-') } else { @('-U',$Username,'-P','-') }
        $secret = if ($UseToken) { $UseToken } else { $Password }
        if ($RetryCount -gt 0) { $engineAuth += @('-retry',"$RetryCount",'-retrydelay',"$RetryDelay") }
        if (-not $UseToken -and $Server -notmatch 'database\.windows\.net|database\.fabric\.microsoft\.com') {
            $engineAuth += '-C'
        }
        $ready = $false
        $deadline = [DateTime]::UtcNow.AddMinutes(5)
        do {
            $probe = $secret | & $exe -S $Server -d $Database @engineAuth -Q 'SELECT 1' -n 4 -l 10 -json
            if ($LASTEXITCODE -eq 0) {
                ($probe -join "`n") | ConvertFrom-Json | Out-Null
                $ready = $true
                break
            }
            $probe | Out-Host
            Write-Host 'Four-connection SQL readiness has not succeeded yet; retrying within the five-minute bootstrap deadline.'
            Start-Sleep -Seconds 10
        } while ([DateTime]::UtcNow -lt $deadline)
        if (-not $ready) { throw 'Dedicated SQL target readiness timed out. No live suite was accepted as passed.' }
        $auth = if ($UseToken) { @{ UseToken = $UseToken } } else { @{ Username = $Username; Password = $Password } }
        & (Join-Path $root 'sqlsim\full-test-suite.ps1') -SkipBuild -SkipScale -StopOnError `
            -Server $Server -Database $Database -SqlsimExecutable $exe @auth `
            -OutputFile (Join-Path $output 'sqlsim-full.log') -RetryCount $RetryCount -RetryDelay $RetryDelay
        if ($LASTEXITCODE -ne 0) { throw 'Native ARM64 SQL full suite failed.' }
        Push-Location (Join-Path $root 'sqlpysim')
        try {
            & .\smoke-test.ps1 -SkipInstall -Server $Server -Database $Database @auth
            if ($LASTEXITCODE -ne 0) { throw 'Native ARM64 Python smoke suite failed.' }
            & .\full-test-suite.ps1 -SkipInstall -StopOnError `
                -ServerName $Server -DatabaseName $Database @auth
            if ($LASTEXITCODE -ne 0) { throw 'Native ARM64 Python full suite failed.' }
        } finally { Pop-Location }
        $evidence.live_status = 'passed_scale_excluded'
    }
    $evidence.status = 'passed'
} catch {
    $evidence.status = 'failed'
    $evidence.error = $_.Exception.Message
    throw
} finally {
    Pop-Location
    $evidence.finished_at = [DateTime]::UtcNow.ToString('o')
    $evidence | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $output 'arm64-validation.json') -Encoding utf8
}

param(
    [string]$Executable = (Join-Path $PSScriptRoot 'build\Release\tpcesimbuild.exe')
)

$ErrorActionPreference = 'Stop'
$Executable = (Resolve-Path -LiteralPath $Executable).Path

function Assert-Rejected {
    param([string[]]$Arguments, [string]$Message)
    $output = & $Executable @Arguments -json
    $exitCode = $LASTEXITCODE
    $result = ($output -join "`n") | ConvertFrom-Json
    if ($exitCode -eq 0 -or $result.success -ne $false -or
        ($result.errors.list.message -join ' ') -notmatch $Message) {
        throw "Expected rejection matching '$Message': $output"
    }
}

Assert-Rejected -Arguments @('-S', 'invalid.invalid', '-E', '-drop') -Message 'requires an explicit'
Assert-Rejected -Arguments @('-c', 'Driver={NoSuchDriver}', '-drop') -Message 'requires an explicit'
Assert-Rejected -Arguments @('-c', 'Driver={NoSuchDriver}', '-d', 'fixture', '-drop', '-use-existing') -Message 'mutually exclusive'
Assert-Rejected -Arguments @('-S', 'invalid.invalid', '-E', '-d', 'fixture', '-drop', '-use-existing') -Message 'mutually exclusive'
foreach ($name in @('master', 'MODEL', 'MsDb', 'tempdb', 'master ', 'mssqlsystemresource')) {
    Assert-Rejected -Arguments @('-S', 'invalid.invalid', '-E', '-d', $name, '-drop') -Message 'System databases'
}
foreach ($name in @("bad'name", "bad`nGO", 'bad=database')) {
    Assert-Rejected -Arguments @('-S', 'invalid.invalid', '-E', '-d', $name) -Message 'invalid characters'
}
Assert-Rejected -Arguments @('-S', 'fixture.database.windows.net', '-A', '-d', 'fixture') -Message 'require -use-existing'
Assert-Rejected -Arguments @('-S', 'invalid.invalid', '-T', 'not-a-token', '-d', 'fixture') -Message 'require -use-existing'
$missingProcedures = Join-Path ([System.IO.Path]::GetTempPath()) ("tpce-missing-procedures-" + [guid]::NewGuid())
Assert-Rejected -Arguments @('-S', 'invalid.invalid', '-E', '-d', 'fixture', '-drop',
    '-buildscripts', $missingProcedures, '-egen-input', $missingProcedures) -Message 'SQL procedure scripts are incomplete'
try {
    [void](New-Item -ItemType Directory -Path $missingProcedures)
    [System.IO.File]::WriteAllText((Join-Path $missingProcedures 'Get_Next_T_ID.sql'), '-- synthetic preflight fixture')
    Assert-Rejected -Arguments @('-S', 'invalid.invalid', '-E', '-d', 'fixture', '-drop',
        '-buildscripts', $missingProcedures, '-egen-input', $missingProcedures) -Message 'BrokerVolume.sql'
} finally {
    if (Test-Path -LiteralPath $missingProcedures) {
        Remove-Item -LiteralPath $missingProcedures -Recurse -Force
    }
}

$suite = Split-Path -Parent $PSScriptRoot
$staging = Join-Path ([System.IO.Path]::GetTempPath()) ("tpcesimtools-blocked-" + [guid]::NewGuid())
foreach ($publisher in @(
    (Join-Path $suite 'publish.ps1'),
    (Join-Path $suite 'tpcesim\publish.ps1'),
    (Join-Path $suite 'tpcesimbuild\publish.ps1')
)) {
    $blocked = $false
    try {
        & $publisher -ReleaseDir $staging
    } catch {
        if ($_.Exception.Message -notmatch 'Packaging is disabled pending redistribution permission review') { throw }
        $blocked = $true
    }
    if (-not $blocked -or (Test-Path -LiteralPath $staging)) {
        throw "Publisher must fail before staging any files: $publisher"
    }
}

$scriptFile = Join-Path ([System.IO.Path]::GetTempPath()) ("tpcesimbuild-offline-" + [guid]::NewGuid() + '.sql')
try {
    $output = & $Executable -S invalid.invalid -E -d tpce_private_fixture -generate-script $scriptFile -json
    $exitCode = $LASTEXITCODE
    $result = ($output -join "`n") | ConvertFrom-Json
    if ($exitCode -ne 0 -or $result.success -ne $true) {
        throw "Offline script generation failed: $output"
    }
    $sql = Get-Content -LiteralPath $scriptFile -Raw
    if ($sql -notmatch 'CREATE DATABASE \[tpce_private_fixture\]' -or $sql -match 'DROP DATABASE|DROP TABLE') {
        throw 'Generated script must create the named fixture without destructive statements'
    }
} finally {
    if (Test-Path -LiteralPath $scriptFile) {
        Remove-Item -LiteralPath $scriptFile
    }
}
Write-Host 'Offline builder checks passed; no SQL connections were made.'

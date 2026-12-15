<#
.SYNOPSIS
    Stage public release packages and Homebrew metadata.

.DESCRIPTION
    Copies the five Windows/Linux/Python packages and four macOS Homebrew
    assets from the downloaded workflow artifacts. Homebrew URLs are scoped
    to the release tag; the formula has a stable name within that release.

    Fails if any expected package is missing. The Private Preview Studio Linux
    archive is never staged.

.PARAMETER ArtifactDirectory
    Directory containing the downloaded workflow artifacts.

.PARAMETER OutputDirectory
    Directory that receives the release assets.

.PARAMETER Version
    Release version without a v prefix, for example 1.0.0.
#>
param(
    [Parameter(Mandatory)] [string]$ArtifactDirectory,
    [Parameter(Mandatory)] [string]$OutputDirectory,
    [Parameter(Mandatory)] [string]$Version
)

$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $OutputDirectory) {
    if (@(Get-ChildItem -LiteralPath $OutputDirectory -Force).Count) {
        throw "Release asset output must be empty: $OutputDirectory"
    }
}
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null

$packages = @(
    "sqlsim-$Version-win-x64.zip"
    "sqlsim-$Version-win-arm64.zip"
    "sqlsim-$Version-linux-x64.tar.gz"
    "sqlpysim-$Version-src.zip"
    "sqlsimtools-$Version-win-x64.zip"
    "sqlsimtools-$Version-macos-arm64.tar.gz"
    "sqlsimtools-$Version.arm64_sequoia.bottle.tar.gz"
    'sqlsimtools.rb'
    'SHA256SUMS-macos.txt'
)

$missing = @()
$sources = @{}
foreach ($package in $packages) {
    $matches = @(Get-ChildItem -LiteralPath $ArtifactDirectory -Recurse -File -Filter $package)
    if ($matches.Count -eq 0) {
        $missing += $package
        continue
    }
    if ($matches.Count -ne 1) { throw "Duplicate release asset: $package" }
    $sources[$package] = $matches[0].FullName
}
if ($missing) {
    throw "Release assets missing from the workflow artifacts: $($missing -join ', ')"
}

$expectedHashes = @("sqlsimtools-$Version-macos-arm64.tar.gz",
    "sqlsimtools-$Version.arm64_sequoia.bottle.tar.gz", 'sqlsimtools.rb')
$seen = @{}
foreach ($line in Get-Content -LiteralPath $sources['SHA256SUMS-macos.txt']) {
    if ($line -notmatch '^([a-fA-F0-9]{64})  ([^/\\]+)$') {
        throw "Invalid macOS checksum entry: $line"
    }
    $hash, $name = $Matches[1], $Matches[2]
    if ($name -cnotin $expectedHashes -or $seen.ContainsKey($name)) {
        throw "Unexpected or repeated macOS checksum: $name"
    }
    if ((Get-FileHash -LiteralPath $sources[$name] -Algorithm SHA256).Hash -ne $hash) {
        throw "macOS checksum mismatch: $name"
    }
    $seen[$name] = $true
}
if ($seen.Count -ne $expectedHashes.Count) { throw 'Incomplete macOS checksum manifest.' }
foreach ($package in $packages) {
    Copy-Item -LiteralPath $sources[$package] -Destination (Join-Path $OutputDirectory $package)
}

Write-Output 'sqlsim Studio Linux remains an Actions artifact for Private Preview validation and is not attached to the public Release.'
Get-ChildItem -LiteralPath $OutputDirectory -File | Sort-Object Name | ForEach-Object {
    '{0,-40} {1,12:N0} bytes' -f $_.Name, $_.Length
}

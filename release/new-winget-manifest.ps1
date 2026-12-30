#Requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidatePattern('^\d+\.\d+\.\d+(-rc[1-9]\d*)?$')]
    [string]$Version,

    [Parameter(Mandatory)]
    [string]$ArchiveDirectory,

    [Parameter(Mandatory)]
    [string]$OutputDirectory,

    [ValidatePattern('^https://[a-zA-Z0-9.-]+(:[0-9]+)?(/[a-zA-Z0-9._~/-]*)?$|^http://(localhost|127\.0\.0\.1)(:[0-9]+)?(/[a-zA-Z0-9._~/-]*)?$')]
    [string]$InstallerBaseUrl
)

$ErrorActionPreference = 'Stop'
$packageId = 'Microsoft.sqlsim'
$manifestVersion = '1.10.0'
$releaseCandidate = $Version -like '*-rc*'
if (-not $InstallerBaseUrl) {
    if ($releaseCandidate) {
        throw 'Pass -InstallerBaseUrl for release candidate ZIPs; they are not published to GitHub Releases.'
    }
    $InstallerBaseUrl = "https://github.com/microsoft/sqlsimtools/releases/download/v$Version"
}
$licenseRef = if ($releaseCandidate) { 'main' } else { "v$Version" }

$installerEntries = foreach ($architecture in 'x64', 'arm64') {
    $assetName = "sqlsim-$Version-win-$architecture.zip"
    $archive = Get-Item -LiteralPath (Join-Path $ArchiveDirectory $assetName)
    $executableDirectory = if ($architecture -eq 'arm64') { 'ARM64' } else { 'x64' }
    $nestedPath = "sqlsim/$executableDirectory/sqlsim.exe"
    $zip = [System.IO.Compression.ZipFile]::OpenRead($archive.FullName)
    try {
        $entry = $zip.GetEntry($nestedPath)
        if ($null -eq $entry -or $entry.Length -eq 0) {
            throw "$($archive.FullName) does not contain a nonempty '$nestedPath'."
        }
    } finally {
        $zip.Dispose()
    }

    $sha256 = (Get-FileHash -LiteralPath $archive.FullName -Algorithm SHA256).Hash
    @"
- Architecture: $architecture
  InstallerUrl: $($InstallerBaseUrl.TrimEnd('/'))/$assetName
  InstallerSha256: $sha256
  NestedInstallerFiles:
  - RelativeFilePath: $nestedPath
    PortableCommandAlias: sqlsim
"@
}

$manifestDirectory = Join-Path (Join-Path $OutputDirectory $packageId) $Version
$null = New-Item -ItemType Directory -Force -Path $manifestDirectory
$common = @"
# yaml-language-server: `$schema=https://aka.ms/winget-manifest.{0}.$manifestVersion.schema.json
PackageIdentifier: $packageId
PackageVersion: "$Version"
"@

@"
$($common -f 'version')
DefaultLocale: en-US
ManifestType: version
ManifestVersion: $manifestVersion
"@ | Set-Content -LiteralPath (Join-Path $manifestDirectory "$packageId.yaml") -Encoding utf8

@"
$($common -f 'defaultLocale')
PackageLocale: en-US
Publisher: Microsoft Corporation
PublisherUrl: https://github.com/microsoft
PublisherSupportUrl: https://github.com/microsoft/sqlsimtools/issues
PackageName: sqlsim
PackageUrl: https://github.com/microsoft/sqlsimtools
License: MIT
LicenseUrl: https://github.com/microsoft/sqlsimtools/blob/$licenseRef/LICENSE
ShortDescription: Command-line SQL Server workload simulator and load tester.
Moniker: sqlsim
ManifestType: defaultLocale
ManifestVersion: $manifestVersion
"@ | Set-Content -LiteralPath (Join-Path $manifestDirectory "$packageId.locale.en-US.yaml") -Encoding utf8

@"
$($common -f 'installer')
InstallerType: zip
NestedInstallerType: portable
Dependencies:
  PackageDependencies:
  - PackageIdentifier: Microsoft.msodbcsql.18
Installers:
$($installerEntries -join "`n")
ManifestType: installer
ManifestVersion: $manifestVersion
"@ | Set-Content -LiteralPath (Join-Path $manifestDirectory "$packageId.installer.yaml") -Encoding utf8

Get-Item -LiteralPath $manifestDirectory

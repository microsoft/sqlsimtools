#Requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidatePattern('^\d+\.\d+\.\d+(-rc[1-9]\d*)?$')]
    [string]$Version,

    [Parameter(Mandatory)]
    [string]$ArchiveDirectory,

    [Parameter(Mandatory)]
    [ValidateSet('x64', 'arm64')]
    [string]$Architecture
)

$ErrorActionPreference = 'Stop'
$expectedArchitecture = if ($Architecture -eq 'arm64') { 'Arm64' } else { 'X64' }
$actualArchitecture = [Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
if ($actualArchitecture -ne $expectedArchitecture) {
    throw "Expected a native $expectedArchitecture Windows runner; found $actualArchitecture."
}

$principal = [Security.Principal.WindowsPrincipal]::new(
    [Security.Principal.WindowsIdentity]::GetCurrent()
)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Enabling local WinGet manifests requires an elevated test runner.'
}

$wingetCommand = Get-Command winget -ErrorAction SilentlyContinue
if (-not $wingetCommand) {
    $appInstaller = Get-AppxPackage -Name Microsoft.DesktopAppInstaller -ErrorAction SilentlyContinue
    if ($appInstaller) {
        Add-AppxPackage -RegisterByFamilyName -MainPackage Microsoft.DesktopAppInstaller_8wekyb3d8bbwe `
            -ErrorAction Stop
    }
    $wingetCommand = Get-Command winget -ErrorAction SilentlyContinue
}
if (-not $wingetCommand) {
    $releaseJson = & (Get-Command gh -ErrorAction Stop).Source api repos/microsoft/winget-cli/releases/latest
    if ($LASTEXITCODE -ne 0) {
        throw 'Could not query the latest stable WinGet release.'
    }
    $release = $releaseJson | ConvertFrom-Json
    $assets = @{}
    foreach ($asset in $release.assets) {
        $assets[$asset.name] = $asset.browser_download_url
    }

    $bundleName = 'Microsoft.DesktopAppInstaller_8wekyb3d8bbwe.msixbundle'
    $dependencyName = 'DesktopAppInstaller_Dependencies.zip'
    $licenseName = ($release.assets | Where-Object name -Match '_License1\.xml$' | Select-Object -First 1).name
    foreach ($assetName in @($bundleName, $dependencyName, $licenseName)) {
        if (-not $assetName -or -not $assets.ContainsKey($assetName)) {
            throw "WinGet release $($release.tag_name) is missing required asset '$assetName'."
        }
    }

    $bootstrapRoot = Join-Path ([System.IO.Path]::GetTempPath()) "winget-bootstrap-$([guid]::NewGuid())"
    $null = New-Item -ItemType Directory -Force -Path $bootstrapRoot
    try {
        $bundlePath = Join-Path $bootstrapRoot $bundleName
        $dependencyZipPath = Join-Path $bootstrapRoot $dependencyName
        $licensePath = Join-Path $bootstrapRoot $licenseName
        Invoke-WebRequest -Uri $assets[$bundleName] -OutFile $bundlePath
        Invoke-WebRequest -Uri $assets[$dependencyName] -OutFile $dependencyZipPath
        Invoke-WebRequest -Uri $assets[$licenseName] -OutFile $licensePath
        $dependencyRoot = Join-Path $bootstrapRoot 'dependencies'
        Expand-Archive -LiteralPath $dependencyZipPath -DestinationPath $dependencyRoot
        $dependencyDirectory = Join-Path $dependencyRoot $expectedArchitecture.ToLowerInvariant()
        $dependencies = @(Get-ChildItem -LiteralPath $dependencyDirectory -Filter '*.appx')
        if ($dependencies.Count -eq 0) {
            throw "WinGet dependencies for $expectedArchitecture were not found in the release archive."
        }

        Add-AppxPackage -Path $bundlePath `
            -DependencyPath $dependencies.FullName `
            -LicensePath $licensePath `
            -ErrorAction Stop
        Add-AppxPackage -RegisterByFamilyName -MainPackage Microsoft.DesktopAppInstaller_8wekyb3d8bbwe `
            -ErrorAction Stop
        $wingetCommand = Get-Command winget -ErrorAction SilentlyContinue
    } finally {
        if (Test-Path -LiteralPath $bootstrapRoot) {
            Remove-Item -LiteralPath $bootstrapRoot -Recurse -Force
        }
    }
}
if (-not $wingetCommand) {
    throw 'WinGet bootstrap completed but winget is still not on PATH.'
}
$winget = $wingetCommand.Source
$python = (Get-Command python -ErrorAction Stop).Source
$archive = Join-Path $ArchiveDirectory "sqlsim-$Version-win-$Architecture.zip"
if (-not (Test-Path -LiteralPath $archive -PathType Leaf)) {
    throw "Missing release artifact: $archive"
}

$driverBefore = Get-OdbcDriver -Name 'ODBC Driver 18 for SQL Server' -ErrorAction SilentlyContinue
Write-Information "ODBC Driver 18 present before install: $([bool]$driverBefore)" -InformationAction Continue

$listener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 0)
$listener.Start()
$port = ([System.Net.IPEndPoint]$listener.LocalEndpoint).Port
$listener.Stop()
$server = Start-Process -FilePath $python -ArgumentList @(
    '-m', 'http.server', "$port", '--bind', '127.0.0.1', '--directory', $ArchiveDirectory
) -PassThru -WindowStyle Hidden
$testRoot = Join-Path ([System.IO.Path]::GetTempPath()) "sqlsim-winget-$([guid]::NewGuid())"
$installed = $false
$manifestDirectory = $null

try {
    $baseUrl = "http://127.0.0.1:$port"
    $ready = $false
    $serverError = $null
    for ($attempt = 0; $attempt -lt 30; $attempt++) {
        try {
            $null = Invoke-WebRequest -Uri "$baseUrl/$(Split-Path -Leaf $archive)" -Method Head
            $ready = $true
            break
        } catch {
            $serverError = $_.Exception.Message
            Start-Sleep -Milliseconds 500
        }
    }
    if (-not $ready) {
        throw "The local archive server did not become ready: $serverError"
    }

    $null = & $winget settings --enable LocalManifestFiles
    if ($LASTEXITCODE -ne 0) {
        throw "Could not enable local WinGet manifests (exit $LASTEXITCODE)."
    }

    $manifestDirectory = & (Join-Path $PSScriptRoot 'new-winget-manifest.ps1') `
        -Version $Version `
        -ArchiveDirectory $ArchiveDirectory `
        -OutputDirectory $testRoot `
        -InstallerBaseUrl $baseUrl
    if (-not (Test-Path -LiteralPath $manifestDirectory.FullName -PathType Container)) {
        throw 'WinGet manifest generation did not produce the expected manifest directory.'
    }

    & $winget validate --manifest $manifestDirectory.FullName
    if ($LASTEXITCODE -ne 0) {
        throw "WinGet manifest validation failed (exit $LASTEXITCODE)."
    }

    & $winget install --manifest $manifestDirectory.FullName `
        --dependency-source winget `
        --accept-package-agreements `
        --accept-source-agreements `
        --silent `
        --disable-interactivity
    if ($LASTEXITCODE -ne 0) {
        throw "WinGet install failed (exit $LASTEXITCODE)."
    }
    $installed = $true

    $linkDirectory = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Links'
    $env:PATH = "$linkDirectory;$env:PATH"
    $sqlsim = Get-Command sqlsim -ErrorAction Stop
    if (-not (Test-Path -LiteralPath $sqlsim.Source)) {
        throw "WinGet command alias does not resolve to a file: $($sqlsim.Source)"
    }

    $versionOutput = & $sqlsim.Source --version
    if ($LASTEXITCODE -ne 0 -or ($versionOutput -join "`n") -notmatch [regex]::Escape(($Version -replace '-rc\d+$', ''))) {
        throw "Installed sqlsim returned an unexpected version: $versionOutput"
    }

    & $sqlsim.Source -h
    if ($LASTEXITCODE -ne 0) {
        throw "Installed sqlsim help failed (exit $LASTEXITCODE)."
    }

    $driverAfter = Get-OdbcDriver -Name 'ODBC Driver 18 for SQL Server' -ErrorAction SilentlyContinue
    if (-not $driverAfter) {
        throw 'ODBC Driver 18 is missing after installing the WinGet package and its dependency.'
    }
    Write-Information 'ODBC Driver 18 present after install: True' -InformationAction Continue
    Write-Information "sqlsim command: $($sqlsim.Source)" -InformationAction Continue
    Write-Information "sqlsim version output: $versionOutput" -InformationAction Continue
} finally {
    $uninstallExitCode = $null
    if ($installed) {
        & $winget uninstall --id Microsoft.sqlsim --exact --source winget `
            --accept-source-agreements --silent --disable-interactivity
        $uninstallExitCode = $LASTEXITCODE
    }

    if ($server -and -not $server.HasExited) {
        Stop-Process -Id $server.Id
    }
    if (Test-Path -LiteralPath $testRoot) {
        Remove-Item -LiteralPath $testRoot -Recurse -Force
    }

    if ($installed -and $uninstallExitCode -ne 0) {
        throw "WinGet uninstall failed (exit $uninstallExitCode)."
    }
    if ($installed -and (Get-Command sqlsim -ErrorAction SilentlyContinue)) {
        throw 'The sqlsim command alias remained after uninstall.'
    }
    if ($installed) {
        Write-Information 'WinGet uninstall succeeded and removed the sqlsim command alias.' -InformationAction Continue
    }
}

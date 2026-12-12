#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Build script for tpcesimbuild using Visual Studio tools
.DESCRIPTION
    Robust build script that finds Visual Studio 2026/2022 installation automatically
    and builds tpcesimbuild using cmake and MSBuild.
.PARAMETER Clean
    Clean the build directory before building
.PARAMETER Configuration  
    Build configuration (Debug or Release). Default: Release
.PARAMETER Verbose
    Show detailed build output in real-time
.PARAMETER Test
    Run offline regression tests after building (no SQL connections)
.PARAMETER EGenRoot
    Extracted, separately licensed TPC-E EGen 1.14.0 kit. Also accepts TPC_EGEN_ROOT.
#>

param(
    [switch]$Clean,
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Release",
    [switch]$Verbose,
    [switch]$Test,
    [string]$EGenRoot = $env:TPC_EGEN_ROOT
)

$ErrorActionPreference = "Stop"
$egenArgument = ''
if ($EGenRoot) {
    $resolvedEGenRoot = (Resolve-Path -LiteralPath $EGenRoot).Path.Replace('%', '%%')
    $egenArgument = "-DEGEN_ROOT:PATH=`"$resolvedEGenRoot`""
}

Write-Host "`n========================================" -ForegroundColor Cyan
Write-Host "TPCESIMBUILD BUILD SCRIPT" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan

# Find Visual Studio Build Tools or Visual Studio installation
$vsPath = $null
$foundInstallation = ""

Write-Host "Searching for Visual Studio Build Tools (2026, then 2022)..." -ForegroundColor Cyan

# Check for Build Tools 2026 first (latest - stored as version 18)
$buildToolsPaths2026 = @(
    "${env:ProgramFiles(x86)}\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
    "${env:ProgramFiles}\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)

foreach ($path in $buildToolsPaths2026) {
    if (Test-Path $path) {
        $vsPath = $path
        $foundInstallation = "Visual Studio Build Tools 2026"
        break
    }
}

# If no 2026 Build Tools, check for 2022 Build Tools
if (-not $vsPath) {
    $buildToolsPaths2022 = @(
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    )
    
    foreach ($path in $buildToolsPaths2022) {
        if (Test-Path $path) {
            $vsPath = $path
            $foundInstallation = "Visual Studio Build Tools 2022"
            break
        }
    }
}

# If no Build Tools found, fall back to full Visual Studio (2026 then 2022)
if (-not $vsPath) {
    Write-Host "Build Tools not found, checking for Visual Studio installations..." -ForegroundColor Gray
    
    $vsEditions = @("Community", "Professional", "Enterprise")
    $vsVersions = @(
        @{ Version = "18"; Generator = "Visual Studio 18 2026"; DisplayName = "2026" },
        @{ Version = "2022"; Generator = "Visual Studio 17 2022"; DisplayName = "2022" }
    )
    
    foreach ($vsVersion in $vsVersions) {
        $vsPaths = @(
            "${env:ProgramFiles}\Microsoft Visual Studio\$($vsVersion.Version)",
            "${env:ProgramFiles(x86)}\Microsoft Visual Studio\$($vsVersion.Version)"
        )
        
        foreach ($basePath in $vsPaths) {
            foreach ($edition in $vsEditions) {
                $testPath = Join-Path $basePath $edition "VC\Auxiliary\Build\vcvars64.bat"
                if (Test-Path $testPath) {
                    $vsPath = $testPath
                    $foundInstallation = "Visual Studio $($vsVersion.DisplayName) $edition (fallback)"
                    $script:cmakeGenerator = $vsVersion.Generator
                    break
                }
            }
            if ($vsPath) { break }
        }
        if ($vsPath) { break }
    }
}

if ($vsPath) {
    Write-Host "✓ Found: $foundInstallation" -ForegroundColor Green
    Write-Host "Using compiler environment from: $vsPath" -ForegroundColor Gray
    
    # Show recommendation if using Visual Studio instead of Build Tools
    if ($foundInstallation -like "*fallback*") {
        Write-Host "💡 For lighter development, consider installing Build Tools: https://aka.ms/vs/17/release/vs_buildtools.exe" -ForegroundColor Yellow
    }
} else {
    Write-Host "\n❌ ERROR: No Visual Studio 2022 or Build Tools found" -ForegroundColor Red
    
    Write-Host "\n🚀 RECOMMENDED: Visual Studio Build Tools 2022 (lightweight, ~1GB)" -ForegroundColor Cyan
    Write-Host "   Download: https://aka.ms/vs/17/release/vs_buildtools.exe" -ForegroundColor White
    Write-Host "   Run as Administrator and select 'C++ build tools' workload" -ForegroundColor White
    
    Write-Host "\n💡 Alternative: Full Visual Studio 2022 (heavier, ~3GB+)" -ForegroundColor Yellow
    Write-Host "   Download: https://visualstudio.microsoft.com/downloads/" -ForegroundColor White
    
    Write-Host "\n📋 During installation, ensure you select:" -ForegroundColor Cyan
    Write-Host "   ✓ C++ build tools" -ForegroundColor White
    Write-Host "   ✓ CMake tools" -ForegroundColor White
    Write-Host "   ✓ Windows 10/11 SDK" -ForegroundColor White
    
    Write-Host "\n💻 For VS Code development: Build Tools is the optimal choice" -ForegroundColor Green
    exit 1
}

# Clean build directory if requested
if ($Clean) {
    Write-Host "Cleaning build directory..." -ForegroundColor Yellow
    if (Test-Path "build") {
        Remove-Item -LiteralPath (Join-Path $PWD 'build') -Recurse -Force
    }
}

# Ensure build directory exists
if (-not (Test-Path "build")) {
    New-Item -ItemType Directory -Path "build" | Out-Null
}

# Determine CMake generator based on what we found
$cmakeGenerator = "Visual Studio 17 2022"  # Default to 2022
if ($foundInstallation -like "*2026*") {
    $cmakeGenerator = "Visual Studio 18 2026"
} elseif ($foundInstallation -like "*2022*") {
    $cmakeGenerator = "Visual Studio 17 2022"
}

# Build using CMD with VS environment
if ($Verbose) {
    # Verbose mode: Add detailed output flags
    $buildScript = @"
call "$vsPath"
if errorlevel 1 exit /b %errorlevel%
cd /d "$PWD\build"
if errorlevel 1 exit /b %errorlevel%
cmake .. -G "$cmakeGenerator" -A x64 --log-level=VERBOSE $egenArgument
if errorlevel 1 exit /b %errorlevel%
cmake --build . --config $Configuration --verbose
"@
} else {
    # Normal mode: Standard output
    $buildScript = @"
call "$vsPath"
if errorlevel 1 exit /b %errorlevel%
cd /d "$PWD\build"
if errorlevel 1 exit /b %errorlevel%
cmake .. -G "$cmakeGenerator" -A x64 $egenArgument
if errorlevel 1 exit /b %errorlevel%
cmake --build . --config $Configuration
"@
}

if ($Test) {
    $buildScript += "`r`nif errorlevel 1 exit /b %errorlevel%`r`nctest -C $Configuration --output-on-failure`r`n"
}

Write-Host "Configuring build environment and compiling..." -ForegroundColor Cyan
if ($Verbose) {
    Write-Host "Verbose mode: Showing detailed build output" -ForegroundColor Yellow
}

$tempScript = Join-Path ([System.IO.Path]::GetTempPath()) ("tpcesimbuild-" + [guid]::NewGuid() + ".bat")
try {
    $buildScript | Out-File -FilePath $tempScript -Encoding ASCII
    
    if ($Verbose) {
        # Verbose mode: Show output in real-time
        Write-Host "`nBuild command:" -ForegroundColor Gray
        Write-Host $buildScript -ForegroundColor DarkGray
        Write-Host "`n--- BUILD OUTPUT ---" -ForegroundColor Gray
        
        # Execute and show output in real-time
        & cmd.exe /c "`"$tempScript`""
        $exitCode = $LASTEXITCODE
        
        Write-Host "--- BUILD COMPLETE ---`n" -ForegroundColor Gray
    } else {
        # Default mode: Capture output, show only on error
        $result = & cmd.exe /c "`"$tempScript`""
        $exitCode = $LASTEXITCODE
    }
    
    if ($exitCode -ne 0) {
        if (-not $Verbose) {
            Write-Host "Build output:" -ForegroundColor Yellow
            $result | ForEach-Object { Write-Host "  $_" }
        }
        throw "Build failed with exit code $exitCode"
    }
    
    # Verify executable was created
    $exePath = "build\$Configuration\tpcesimbuild.exe"
    if (Test-Path $exePath) {
        # Verify SQL files were copied
        $sqlPath = "build\$Configuration\sql"
        if (Test-Path $sqlPath) {
            $sqlFileCount = (Get-ChildItem "$sqlPath\*.sql").Count
            if ($sqlFileCount -ne 12) {
                Write-Host "`n⚠ WARNING: Expected 12 SQL files in $sqlPath, found $sqlFileCount" -ForegroundColor Yellow
            }
        } else {
            Write-Host "`nSource-only build: SQL procedures are not included at $sqlPath" -ForegroundColor Yellow
            Write-Host "   Database setup refuses missing scripts; supply original replacements with -buildscripts." -ForegroundColor Yellow
        }
        
        Write-Host "`n========================================" -ForegroundColor Green  
        Write-Host "BUILD SUCCESSFUL!" -ForegroundColor Green
        Write-Host "========================================" -ForegroundColor Green
        Write-Host "Executable: $((Resolve-Path $exePath).Path)" -ForegroundColor White
        if (Test-Path $sqlPath) {
            Write-Host "SQL Files: $sqlFileCount stored procedures ready" -ForegroundColor White
        }
        Write-Host "`nOffline regression gate: .\build.ps1 -Test" -ForegroundColor Cyan
        Write-Host "Live tests create disposable databases on an explicitly authorized server:" -ForegroundColor Cyan
        Write-Host "  .\smoke-test.ps1 -SkipBuild -Server <server> -EGenInput <flat_in>" -ForegroundColor White
    } else {
        throw "Build completed but executable not found at: $exePath"
    }
}
finally {
    if (Test-Path $tempScript) {
        Remove-Item $tempScript -Force
    }
}
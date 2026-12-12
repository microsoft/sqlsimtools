#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Create TPC-E databases for performance benchmarking
.DESCRIPTION
    Creates one or more TPC-E databases matching the Small/Medium/Large test presets.
    Supports both localhost (Windows auth) and Azure SQL (Token auth via az cli).
    Uses parallel schema finalization (-n); EGen loading preserves generator order.

    PREREQUISITE: For Azure SQL, databases must already exist (empty).
    Create them in Azure Portal first, then run this script to populate.

    Test Size Presets:
      Small  - Customers: 1000
      Medium - Customers: 2000
      Large  - Customers: 5000
    Size depends on EGen scale/history settings; set TPC_EGEN_INPUT first.

.EXAMPLE
    .\13-setup-performance-benchmark.ps1 -TestSize Small
    # Creates a NEW EGen tpce_1000 database on localhost (1000 customers)
.EXAMPLE
    .\13-setup-performance-benchmark.ps1 -TestSize All
    # Creates all three databases: tpce_1000, tpce_2000, tpce_5000
.EXAMPLE
    .\13-setup-performance-benchmark.ps1 -Server myserver.database.windows.net -AuthType Token -TestSize Medium
    # Populates EMPTY tpce_2000 on Azure SQL (uses az cli for token)
.EXAMPLE
    .\13-setup-performance-benchmark.ps1 -TestSize Small -DatabasePrefix "bench"
    # Creates bench_1000 database instead of tpce_1000
#>

param(
    [string]$Server = "localhost",
    [ValidateSet("Windows", "Token")]
    [string]$AuthType = "Windows",
    [Parameter(Mandatory)]
    [ValidateSet("Small", "Medium", "Large", "All")]
    [string]$TestSize,
    [string]$DatabasePrefix = "tpce"
)

# Test size presets matching tpcesim documentation
$presets = @{
    "Small"  = @{ Scale = 1000; Size = "Depends on EGen settings" }
    "Medium" = @{ Scale = 2000; Size = "Depends on EGen settings" }
    "Large"  = @{ Scale = 5000; Size = "Depends on EGen settings" }
}

# Determine exe path (works from examples/, parent directory, or published layout)
$exePath = if (Test-Path ".\build\Release\tpcesimbuild.exe") { ".\build\Release\tpcesimbuild.exe" }           # From parent (build layout)
           elseif (Test-Path "..\build\Release\tpcesimbuild.exe") { "..\build\Release\tpcesimbuild.exe" }     # From examples/ (build layout)
           elseif (Test-Path ".\tpcesimbuild.exe") { ".\tpcesimbuild.exe" }                                   # From parent (published layout)
           elseif (Test-Path "..\tpcesimbuild.exe") { "..\tpcesimbuild.exe" }                                 # From examples/ (published layout)
           else { throw "Cannot find tpcesimbuild.exe. Run from tpcesimbuild directory or examples/ folder." }

# For Token auth, get access token using Azure CLI
$token = $null
if ($AuthType -eq "Token") {
    Write-Host "Acquiring Azure access token..." -ForegroundColor Yellow
    $token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
    if (-not $token) {
        Write-Host "ERROR: Failed to acquire token. Make sure you're logged in with 'az login'" -ForegroundColor Red
        exit 1
    }
    Write-Host "Token acquired successfully" -ForegroundColor Green
}

# Determine which sizes to create
$sizesToCreate = if ($TestSize -eq "All") { @("Small", "Medium", "Large") } else { @($TestSize) }

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "TPC-E DATABASE SETUP FOR BENCHMARKING" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Server:   $Server"
Write-Host "Auth:     $AuthType"
Write-Host "Creating: $($sizesToCreate -join ', ')"
Write-Host ""

$totalTime = [System.Diagnostics.Stopwatch]::StartNew()

foreach ($size in $sizesToCreate) {
    $preset = $presets[$size]
    $dbName = "${DatabasePrefix}_$($preset.Scale)"
    
    Write-Host "----------------------------------------" -ForegroundColor Yellow
    Write-Host "Creating $dbName" -ForegroundColor Yellow
    Write-Host "  Scale Factor: $($preset.Scale) customers"
    Write-Host "  Expected Size: $($preset.Size)"
    Write-Host "----------------------------------------" -ForegroundColor Yellow
    
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    
    # Build arguments based on auth type
    if ($AuthType -eq "Windows") {
        $args = @(
            "-S", $Server,
            "-E",
            "-d", $dbName,
            "-s", $preset.Scale,
            "-n8"  # Parallel index/FK finalization; EGen loading remains ordered
        )
    } else {
        # Token auth - use -use-existing for Azure SQL (database must already exist)
        $args = @(
            "-S", $Server,
            "-T", $token,
            "-d", $dbName,
            "-s", $preset.Scale,
            "-n8",  # Parallel index/FK finalization; EGen loading remains ordered
            "-use-existing"  # Required for Azure SQL - database must be pre-created
        )
    }
    
    & $exePath @args
    
    $sw.Stop()
    
    if ($LASTEXITCODE -eq 0) {
        Write-Host "  Completed in $([math]::Round($sw.Elapsed.TotalMinutes, 1)) minutes" -ForegroundColor Green
    } else {
        Write-Host "  FAILED with exit code $LASTEXITCODE" -ForegroundColor Red
        exit $LASTEXITCODE
    }
    
    Write-Host ""
}

$totalTime.Stop()

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "SETUP COMPLETE" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Total time: $([math]::Round($totalTime.Elapsed.TotalMinutes, 1)) minutes"
Write-Host ""
Write-Host "Databases created:" -ForegroundColor Green
foreach ($size in $sizesToCreate) {
    $preset = $presets[$size]
    $dbName = "${DatabasePrefix}_$($preset.Scale)"
    Write-Host "  $dbName (scale: $($preset.Scale))"
}
Write-Host ""
Write-Host "Run benchmarks with:" -ForegroundColor Cyan
foreach ($size in $sizesToCreate) {
    $preset = $presets[$size]
    $dbName = "${DatabasePrefix}_$($preset.Scale)"
    $threads = if ($size -eq "Small") { 4 } elseif ($size -eq "Medium") { 10 } else { 20 }
    $iterations = if ($size -eq "Small") { 100 } elseif ($size -eq "Medium") { 500 } else { 1000 }
    if ($AuthType -eq "Windows") {
        Write-Host "  tpcesim.exe -S $Server -d $dbName -E -n $threads -r $iterations -s $($preset.Scale)"
    } else {
        Write-Host "  tpcesim.exe -S $Server -d $dbName -A -n $threads -r $iterations -s $($preset.Scale)"
    }
}

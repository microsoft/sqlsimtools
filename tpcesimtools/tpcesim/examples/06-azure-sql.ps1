#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Azure SQL Database benchmark
.DESCRIPTION
    Connects to Azure SQL Database using Microsoft Entra authentication
    and runs a TPC-E benchmark workload with Small/Medium/Large presets.

    Test Size Presets:
      Small  - Scale: 1000, Threads: 4,  Iterations: 100,  Database: tpce_1000
      Medium - Scale: 2000, Threads: 10, Iterations: 500,  Database: tpce_2000
      Large  - Scale: 5000, Threads: 20, Iterations: 1000, Database: tpce_5000

.EXAMPLE
    .\06-azure-sql.ps1 -ServerName myserver.database.windows.net -TestSize Small
    # Small Azure SQL benchmark
.EXAMPLE
    .\06-azure-sql.ps1 -ServerName myserver.database.windows.net -TestSize Large -Json
    # Full benchmark with JSON output
#>

param(
    [Parameter(Mandatory=$true)]
    [string]$ServerName,  # e.g., "myserver.database.windows.net"
    
    [string]$Database,  # Auto-set based on TestSize if not specified
    [ValidateSet("Small", "Medium", "Large")]
    [string]$TestSize = "Medium",
    [int]$Threads,
    [int]$Iterations,
    [int]$ScaleFactor,
    [switch]$Json
)

# Test size presets matching documentation table
$presets = @{
    "Small"  = @{ Scale = 1000; Threads = 4;  Iterations = 100;  Database = "tpce_1000" }
    "Medium" = @{ Scale = 2000; Threads = 10; Iterations = 500;  Database = "tpce_2000" }
    "Large"  = @{ Scale = 5000; Threads = 20; Iterations = 1000; Database = "tpce_5000" }
}

# Apply preset, then allow individual overrides
$preset = $presets[$TestSize]
if (-not $PSBoundParameters.ContainsKey('ScaleFactor')) { $ScaleFactor = $preset.Scale }
if (-not $PSBoundParameters.ContainsKey('Threads')) { $Threads = $preset.Threads }
if (-not $PSBoundParameters.ContainsKey('Iterations')) { $Iterations = $preset.Iterations }
if (-not $PSBoundParameters.ContainsKey('Database')) { $Database = $preset.Database }

# Determine exe path (works whether run from examples/ or parent directory)
$exePath = if (Test-Path "..\build\Release\tpcesim.exe") { "..\build\Release\tpcesim.exe" }
           elseif (Test-Path ".\build\Release\tpcesim.exe") { ".\build\Release\tpcesim.exe" }
           elseif (Test-Path ".\..\tpcesim.exe") { ".\..\tpcesim.exe" }  # Published layout
           else { throw "Cannot find tpcesim.exe" }

if (-not $Json) {
    Write-Host "========================================" -ForegroundColor Cyan
    Write-Host "AZURE SQL DATABASE BENCHMARK" -ForegroundColor Cyan
    Write-Host "========================================" -ForegroundColor Cyan
    Write-Host "Test Size:    $TestSize"
    Write-Host "Server:       $ServerName"
    Write-Host "Database:     $Database"
    Write-Host "Threads:      $Threads"
    Write-Host "Iterations:   $Iterations"
    Write-Host "Scale Factor: $ScaleFactor"
    Write-Host ""
    Write-Host "Using Microsoft Entra Interactive Authentication..." -ForegroundColor Yellow
    Write-Host "(Browser window will open for authentication)" -ForegroundColor Yellow
    Write-Host ""
}

# Build arguments
$args = @(
    "-S", $ServerName,
    "-d", $Database,
    "-A",
    "-n", $Threads,
    "-r", $Iterations,
    "-s", $ScaleFactor
)

if ($Json) {
    $args += "-json"
} else {
    $args += @("-v", "10")
}

& $exePath @args
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (-not $Json) {
    Write-Host "`nBenchmark complete!" -ForegroundColor Green
}

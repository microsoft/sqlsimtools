#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Standard TPC-E performance benchmark
.DESCRIPTION
    Runs a TPC-E benchmark with configurable settings for throughput testing.
    Supports both localhost (Windows auth) and Azure SQL (Token auth via az cli).
    Use -TestSize for preset configurations or specify custom parameters.
    Use -Json to get machine-readable output for collecting results.
    Use -AdminTxns to include administrative transactions (Data-Maintenance, Trade-Cleanup).

    PREREQUISITE: TPC-E databases must be created first using tpcesimbuild.
    Each TestSize expects a specific database name:
      Small  - Database: tpce_1000, Scale: 1000, Threads: 4,  Iterations: 100
      Medium - Database: tpce_2000, Scale: 2000, Threads: 10, Iterations: 500
      Large  - Database: tpce_5000, Scale: 5000, Threads: 20, Iterations: 1000

.EXAMPLE
    .\02-performance-benchmark.ps1 -TestSize Small
    # Small validation test on localhost (uses EGen-built tpce_1000 database)
.EXAMPLE
    .\02-performance-benchmark.ps1 -TestSize Medium
    # Standard workload on localhost (uses EGen-built tpce_2000 database)
.EXAMPLE
    .\02-performance-benchmark.ps1 -TestSize Large
    # Full benchmark on localhost (uses tpce_5000 database)
.EXAMPLE
    .\02-performance-benchmark.ps1 -TestSize Small -AdminTxns
    # Small benchmark with administrative transactions enabled
.EXAMPLE
    .\02-performance-benchmark.ps1 -Server myserver.database.windows.net -AuthType Token -TestSize Small
    # Azure SQL Small workload using token auth (requires EGen-built tpce_1000 database)
.EXAMPLE
    .\02-performance-benchmark.ps1 -Server myserver.database.windows.net -AuthType Token -TestSize Large -Json
    # Azure SQL Large benchmark with JSON output using token auth
.EXAMPLE
    .\02-performance-benchmark.ps1 -Threads 8 -Iterations 500 -ScaleFactor 1000 -Database tpce_1000
    # Custom benchmark settings (overrides TestSize defaults)
#>

param(
    [string]$Server = "localhost",
    [string]$Database,  # Auto-set based on TestSize if not specified
    [ValidateSet("Windows", "Token")]
    [string]$AuthType = "Windows",
    [ValidateSet("Small", "Medium", "Large")]
    [string]$TestSize = "Medium",
    [int]$Threads,
    [int]$Iterations,
    [int]$ScaleFactor,
    [switch]$Json,
    [switch]$AdminTxns  # Include administrative transactions (Data-Maintenance, Trade-Cleanup)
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
$exePath = if (Test-Path ".\build\Release\tpcesim.exe") { ".\build\Release\tpcesim.exe" }           # From parent (build layout)
           elseif (Test-Path "..\build\Release\tpcesim.exe") { "..\build\Release\tpcesim.exe" }     # From examples/ (build layout)
           elseif (Test-Path ".\tpcesim.exe") { ".\tpcesim.exe" }                                   # From parent (published layout)
           elseif (Test-Path "..\tpcesim.exe") { "..\tpcesim.exe" }                                 # From examples/ (published layout)
           else { throw "Cannot find tpcesim.exe. Run from tpcesim directory or examples/ folder." }

# Build auth argument
if ($AuthType -eq "Windows") {
    $authArg = "-E"
    $authArgs = @("-E")
} else {
    # Token auth - acquire access token via Azure CLI
    Write-Host "Acquiring Azure access token..." -ForegroundColor Yellow
    $token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
    if (-not $token) {
        throw "Failed to acquire Azure access token. Ensure you are logged in with 'az login'."
    }
    Write-Host "Token acquired successfully" -ForegroundColor Green
    $authArgs = @("-T", $token)
}

if (-not $Json) {
    Write-Host "========================================" -ForegroundColor Cyan
    Write-Host "TPC-E PERFORMANCE BENCHMARK" -ForegroundColor Cyan
    Write-Host "========================================" -ForegroundColor Cyan
    Write-Host "Test Size:    $TestSize"
    Write-Host "Server:       $Server"
    Write-Host "Database:     $Database"
    Write-Host "Auth:         $AuthType"
    Write-Host "Threads:      $Threads"
    Write-Host "Iterations:   $Iterations"
    Write-Host "Scale Factor: $ScaleFactor"
    Write-Host ""
}

# Build arguments
$args = @(
    "-S", $Server,
    "-d", $Database
) + $authArgs + @(
    "-n", $Threads,
    "-r", $Iterations,
    "-s", $ScaleFactor
)

if ($Json) {
    $args += "-json"
} else {
    $args += @("-v", "10")
}

if ($AdminTxns) {
    $args += "--admin-txns"
}

& $exePath @args
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (-not $Json) {
    Write-Host "`nBenchmark complete!" -ForegroundColor Green
}

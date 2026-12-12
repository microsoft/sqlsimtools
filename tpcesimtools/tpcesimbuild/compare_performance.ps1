<#
.SYNOPSIS
    Compare TPC-E performance between localhost and remote server (Azure SQL/Fabric SQL)

.DESCRIPTION
    Runs identical TPC-E workloads (scale 500, 8 threads) on both localhost and a remote server
    to compare performance characteristics. Useful for evaluating network latency, throughput,
    and relative performance differences.

.PARAMETER ServerName
    Remote server name (e.g., 'sqlparityserver.database.windows.net' or Fabric SQL endpoint)

.PARAMETER DatabaseName
    Remote database name

.PARAMETER UseToken
    Optional access token for Azure/Fabric authentication. If not provided, uses Entra Interactive (-A)

.PARAMETER LocalDatabase
    Local database name (default: TPCE)

.PARAMETER SkipBuild
    Skip building the project (use existing executable)

.EXAMPLE
    .\compare_performance.ps1 -ServerName "sqlparityserver.database.windows.net" -DatabaseName "tpc"

.EXAMPLE
    $token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
    .\compare_performance.ps1 -ServerName "server.database.windows.net" -DatabaseName "tpc" -UseToken $token

.EXAMPLE
    .\compare_performance.ps1 -ServerName "fabric-endpoint.msit-database.fabric.microsoft.com,1433" -DatabaseName "tpce-guid" -UseToken $token -SkipBuild
#>

param(
    [Parameter(Mandatory=$true)]
    [string]$ServerName,
    
    [Parameter(Mandatory=$true)]
    [string]$DatabaseName,
    
    [Parameter(Mandatory=$false)]
    [string]$UseToken = "",
    
    [Parameter(Mandatory=$false)]
    [string]$LocalDatabase = "TPCE",
    
    [Parameter(Mandatory=$false)]
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$script:ExePath = ".\build\Release\tpcesimbuild.exe"

# Test parameters
$TestScale = 500
$TestThreads = 8

Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "TPC-E PERFORMANCE COMPARISON" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "Test Configuration:" -ForegroundColor Yellow
Write-Host "  Scale Factor: $TestScale customers"
Write-Host "  Threads: $TestThreads"
Write-Host ""
Write-Host "Targets:" -ForegroundColor Yellow
Write-Host "  Local:  localhost -> $LocalDatabase"
Write-Host "  Remote: $ServerName -> $DatabaseName"
Write-Host ""

# Build if needed
if (-not $SkipBuild) {
    Write-Host "Building project..." -ForegroundColor Yellow
    & .\build.ps1
    if ($LASTEXITCODE -ne 0) {
        Write-Host "✗ Build failed" -ForegroundColor Red
        exit 1
    }
    Write-Host ""
}

# Verify executable exists
if (-not (Test-Path $script:ExePath)) {
    Write-Host "✗ Executable not found: $script:ExePath" -ForegroundColor Red
    Write-Host "  Run without -SkipBuild to build the project" -ForegroundColor Yellow
    exit 1
}

function Measure-TpceExecution {
    param(
        [string]$Label,
        [string[]]$Arguments
    )
    
    Write-Host "========================================" -ForegroundColor Cyan
    Write-Host "TEST: $Label" -ForegroundColor Cyan
    Write-Host "========================================" -ForegroundColor Cyan
    Write-Host "Command: $script:ExePath $($Arguments -join ' ')" -ForegroundColor DarkGray
    Write-Host ""
    
    $stopwatch = [System.Diagnostics.Stopwatch]::StartNew()
    
    try {
        $output = & $script:ExePath @Arguments 2>&1 | Out-String
        $exitCode = $LASTEXITCODE
        $stopwatch.Stop()
        
        if ($exitCode -ne 0) {
            Write-Host "✗ FAILED (Exit Code: $exitCode)" -ForegroundColor Red
            Write-Host $output
            return $null
        }
        
        # Parse output for statistics
        $stats = @{
            Label = $Label
            Duration = $stopwatch.Elapsed.TotalSeconds
            ExitCode = $exitCode
            Output = $output
        }
        
        # Extract key metrics from output
        if ($output -match "Total rows inserted:\s+(\d+)") {
            $stats.RowsInserted = [int]$matches[1]
        }
        if ($output -match "Elapsed time:\s+([\d.]+)\s+seconds") {
            $stats.ReportedTime = [double]$matches[1]
        }
        if ($output -match "Throughput:\s+([\d.]+)\s+rows/sec") {
            $stats.Throughput = [double]$matches[1]
        }
        
        Write-Host "✓ COMPLETED" -ForegroundColor Green
        Write-Host "  Duration: $("{0:N2}" -f $stats.Duration) seconds" -ForegroundColor Cyan
        if ($stats.RowsInserted) {
            Write-Host "  Rows Inserted: $("{0:N0}" -f $stats.RowsInserted)" -ForegroundColor Cyan
        }
        if ($stats.Throughput) {
            Write-Host "  Throughput: $("{0:N2}" -f $stats.Throughput) rows/sec" -ForegroundColor Cyan
        }
        Write-Host ""
        
        return $stats
    }
    catch {
        $stopwatch.Stop()
        Write-Host "✗ EXCEPTION: $_" -ForegroundColor Red
        return $null
    }
}

# Run Local Test
Write-Host "========================================" -ForegroundColor Magenta
Write-Host "PHASE 1: LOCAL SQL SERVER" -ForegroundColor Magenta
Write-Host "========================================" -ForegroundColor Magenta
Write-Host ""

$localArgs = @(
    "-S", "localhost",
    "-d", $LocalDatabase,
    "-E",
    "-use-existing",
    "-s", $TestScale.ToString(),
    "-n", $TestThreads.ToString()
)

$localStats = Measure-TpceExecution -Label "Localhost ($LocalDatabase)" -Arguments $localArgs

if (-not $localStats) {
    Write-Host "✗ Local test failed, skipping remote test" -ForegroundColor Red
    exit 1
}

# Run Remote Test
Write-Host "========================================" -ForegroundColor Magenta
Write-Host "PHASE 2: REMOTE SERVER (AZURE/FABRIC)" -ForegroundColor Magenta
Write-Host "========================================" -ForegroundColor Magenta
Write-Host ""

if ($UseToken) {
    $remoteArgs = @(
        "-S", $ServerName,
        "-d", $DatabaseName,
        "-T", $UseToken,
        "-use-existing",
        "-s", $TestScale.ToString(),
        "-n", $TestThreads.ToString()
    )
    Write-Host "Authentication: Access Token" -ForegroundColor Yellow
} else {
    $remoteArgs = @(
        "-S", $ServerName,
        "-d", $DatabaseName,
        "-A",
        "-use-existing",
        "-s", $TestScale.ToString(),
        "-n", $TestThreads.ToString()
    )
    Write-Host "Authentication: Entra Interactive (browser popup)" -ForegroundColor Yellow
}
Write-Host ""

$remoteStats = Measure-TpceExecution -Label "Remote ($ServerName)" -Arguments $remoteArgs

if (-not $remoteStats) {
    Write-Host "✗ Remote test failed" -ForegroundColor Red
    exit 1
}

# Performance Comparison
Write-Host "========================================" -ForegroundColor Green
Write-Host "PERFORMANCE COMPARISON RESULTS" -ForegroundColor Green
Write-Host "========================================" -ForegroundColor Green
Write-Host ""

Write-Host "Configuration:" -ForegroundColor Yellow
Write-Host "  Scale Factor: $TestScale customers"
Write-Host "  Threads: $TestThreads"
Write-Host ""

Write-Host "Execution Times:" -ForegroundColor Yellow
Write-Host ("  Local:  {0,8:N2} seconds" -f $localStats.Duration)
Write-Host ("  Remote: {0,8:N2} seconds" -f $remoteStats.Duration)
Write-Host ""

$timeDiff = $remoteStats.Duration - $localStats.Duration
$timePercent = (($remoteStats.Duration / $localStats.Duration) - 1) * 100

if ($timeDiff -gt 0) {
    Write-Host ("  Difference: +{0:N2} seconds ({1:+N1}% slower)" -f $timeDiff, $timePercent) -ForegroundColor Yellow
} else {
    Write-Host ("  Difference: {0:N2} seconds ({1:N1}% faster)" -f $timeDiff, $timePercent) -ForegroundColor Green
}
Write-Host ""

if ($localStats.Throughput -and $remoteStats.Throughput) {
    Write-Host "Throughput:" -ForegroundColor Yellow
    Write-Host ("  Local:  {0,10:N2} rows/sec" -f $localStats.Throughput)
    Write-Host ("  Remote: {0,10:N2} rows/sec" -f $remoteStats.Throughput)
    
    $throughputDiff = $remoteStats.Throughput - $localStats.Throughput
    $throughputPercent = (($remoteStats.Throughput / $localStats.Throughput) - 1) * 100
    
    Write-Host ""
    if ($throughputDiff -gt 0) {
        Write-Host ("  Difference: +{0:N2} rows/sec ({1:+N1}% faster)" -f $throughputDiff, $throughputPercent) -ForegroundColor Green
    } else {
        Write-Host ("  Difference: {0:N2} rows/sec ({1:N1}% slower)" -f $throughputDiff, $throughputPercent) -ForegroundColor Yellow
    }
    Write-Host ""
}

if ($localStats.RowsInserted -and $remoteStats.RowsInserted) {
    Write-Host "Rows Inserted:" -ForegroundColor Yellow
    Write-Host ("  Local:  {0,10:N0}" -f $localStats.RowsInserted)
    Write-Host ("  Remote: {0,10:N0}" -f $remoteStats.RowsInserted)
    Write-Host ""
}

# Summary
Write-Host "Summary:" -ForegroundColor Yellow
if ($timeDiff -lt 5) {
    Write-Host "  ✓ Performance is comparable (within 5 seconds)" -ForegroundColor Green
} elseif ($timeDiff -lt 20) {
    Write-Host "  ⚠ Moderate performance difference" -ForegroundColor Yellow
} else {
    Write-Host "  ⚠ Significant performance difference" -ForegroundColor Yellow
}

$speedRatio = $remoteStats.Duration / $localStats.Duration
Write-Host ("  Remote is {0:N2}x the duration of local" -f $speedRatio)
Write-Host ""

Write-Host "========================================" -ForegroundColor Green
Write-Host "✓ COMPARISON COMPLETE" -ForegroundColor Green
Write-Host "========================================" -ForegroundColor Green

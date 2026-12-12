#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Generate benchmark numbers for tpcesim documentation
.DESCRIPTION
    Creates TPC-E databases with different scale factors and runs benchmarks to collect
    performance numbers for documentation purposes.
#>

param(
    [string]$ServerName = "localhost",
    [switch]$SkipBuild,
    [switch]$ThreadScale
)

$ErrorActionPreference = "Stop"

# Assume tpcesimbuild is in a sibling directory
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$tpcesimbuildExe = Join-Path (Split-Path -Parent $scriptDir) "tpcesimbuild\build\release\tpcesimbuild.exe"
$tpcesimExe = ".\build\Release\tpcesim.exe"

# Verify executables exist
if (-not (Test-Path $tpcesimbuildExe)) {
    Write-Host "ERROR: tpcesimbuild.exe not found at $tpcesimbuildExe" -ForegroundColor Red
    exit 1
}

if (-not (Test-Path $tpcesimExe)) {
    Write-Host "ERROR: tpcesim.exe not found at $tpcesimExe" -ForegroundColor Red
    Write-Host "Run .\build.ps1 first" -ForegroundColor Yellow
    exit 1
}

$scaleFactors = @(500, 1000, 5000)
$threads = 8
$iterations = 1000
$buildThreads = 8  # Parallel threads for database build

# Collect system information
Write-Host "Collecting system information..." -ForegroundColor Cyan

# Hardware info
$computerSystem = Get-CimInstance -ClassName Win32_ComputerSystem
$processor = Get-CimInstance -ClassName Win32_Processor | Select-Object -First 1
$os = Get-CimInstance -ClassName Win32_OperatingSystem

$hardwareModel = $computerSystem.Model
$cpuName = $processor.Name
$cpuCores = $processor.NumberOfCores
$logicalProcessors = $processor.NumberOfLogicalProcessors
$totalMemoryGB = [math]::Round($computerSystem.TotalPhysicalMemory / 1GB, 2)

# SQL Server configuration
$sqlConfig = @{}
try {
    $sqlVersion = sqlcmd -S $ServerName -E -Q "SET NOCOUNT ON; SELECT @@VERSION" -h -1 -W | Out-String
    $sqlConfig.Version = ($sqlVersion -split "`n")[0].Trim()
    
    $sqlEdition = sqlcmd -S $ServerName -E -Q "SET NOCOUNT ON; SELECT SERVERPROPERTY('Edition')" -h -1 -W | Out-String
    $sqlConfig.Edition = $sqlEdition.Trim()
    
    $maxMemoryMB = sqlcmd -S $ServerName -E -Q "SET NOCOUNT ON; SELECT value_in_use FROM sys.configurations WHERE name = 'max server memory (MB)'" -h -1 -W | Out-String
    $sqlConfig.MaxMemoryMB = $maxMemoryMB.Trim()
    
    $maxDOP = sqlcmd -S $ServerName -E -Q "SET NOCOUNT ON; SELECT value_in_use FROM sys.configurations WHERE name = 'max degree of parallelism'" -h -1 -W | Out-String
    $sqlConfig.MaxDOP = $maxDOP.Trim()
} catch {
    Write-Host "Warning: Could not retrieve SQL Server configuration" -ForegroundColor Yellow
}

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "TPC-E BENCHMARK NUMBER COLLECTION" -ForegroundColor Cyan
Write-Host "========================================`n" -ForegroundColor Cyan

Write-Host "SYSTEM INFORMATION" -ForegroundColor Yellow
Write-Host "  Hardware Model: $hardwareModel" -ForegroundColor White
Write-Host "  CPU: $cpuName" -ForegroundColor White
Write-Host "  CPU Cores: $cpuCores (Logical: $logicalProcessors)" -ForegroundColor White
Write-Host "  Total Memory: $totalMemoryGB GB" -ForegroundColor White
Write-Host "  OS: $($os.Caption) ($($os.OSArchitecture))`n" -ForegroundColor White

if ($sqlConfig.Count -gt 0) {
    Write-Host "SQL SERVER CONFIGURATION" -ForegroundColor Yellow
    Write-Host "  Version: $($sqlConfig.Version)" -ForegroundColor White
    Write-Host "  Edition: $($sqlConfig.Edition)" -ForegroundColor White
    Write-Host "  Max Server Memory: $($sqlConfig.MaxMemoryMB) MB" -ForegroundColor White
    Write-Host "  Max Degree of Parallelism: $($sqlConfig.MaxDOP)`n" -ForegroundColor White
}

Write-Host "BENCHMARK CONFIGURATION" -ForegroundColor Yellow
Write-Host "  Server: $ServerName" -ForegroundColor White
Write-Host "  Scale Factors: $($scaleFactors -join ', ')" -ForegroundColor White

if ($ThreadScale) {
    Write-Host "  Thread Scaling: ENABLED (8/16/24 based on scale factor)" -ForegroundColor White
} else {
    Write-Host "  Threads: $threads (fixed)" -ForegroundColor White
}

Write-Host "  Iterations per thread: $iterations" -ForegroundColor White
Write-Host "  Build threads: $buildThreads (parallel database loading)`n" -ForegroundColor White

$results = @()

foreach ($scale in $scaleFactors) {
    # Determine thread count based on scale factor if ThreadScale is enabled
    if ($ThreadScale) {
        $currentThreads = switch ($scale) {
            500  { 8 }
            1000 { 16 }
            5000 { 24 }
            default { $threads }
        }
    } else {
        $currentThreads = $threads
    }
    
    $dbName = "tpce_benchmark_$scale"
    
    Write-Host "========================================" -ForegroundColor Yellow
    Write-Host "Scale Factor: $scale (Threads: $currentThreads)" -ForegroundColor Yellow
    Write-Host "========================================`n" -ForegroundColor Yellow
    
    # Drop existing database if it exists
    Write-Host "Checking for existing database..." -ForegroundColor Cyan
    sqlcmd -S $ServerName -E -Q "IF DB_ID('$dbName') IS NOT NULL DROP DATABASE [$dbName]" 2>&1 | Out-Null
    
    # Build TPC-E database
    Write-Host "Building TPC-E database with scale factor $scale (using $buildThreads threads for parallel loading)..." -ForegroundColor Cyan
    Write-Host "This may take several minutes...`n" -ForegroundColor Gray
    
    $buildStart = Get-Date
    $buildScriptsPath = Join-Path (Split-Path -Parent (Split-Path -Parent $scriptDir)) "tpcesimbuild\sql"
    & $tpcesimbuildExe -S $ServerName -E -d $dbName -s $scale -n $buildThreads -drop -buildscripts $buildScriptsPath
    
    if ($LASTEXITCODE -ne 0) {
        Write-Host "ERROR: Failed to build database for scale factor $scale" -ForegroundColor Red
        exit 1
    }
    
    $buildEnd = Get-Date
    $buildDuration = ($buildEnd - $buildStart).TotalMinutes
    Write-Host "Database build completed in $([math]::Round($buildDuration, 2)) minutes`n" -ForegroundColor Green
    
    # Run benchmark
    Write-Host "Running TPC-E benchmark with $currentThreads threads..." -ForegroundColor Cyan
    
    $output = & $tpcesimExe -S $ServerName -d $dbName -E -n $currentThreads -r $iterations -s $scale 2>&1 | Out-String
    
    if ($LASTEXITCODE -ne 0) {
        Write-Host "ERROR: Benchmark failed for scale factor $scale" -ForegroundColor Red
        Write-Host $output -ForegroundColor DarkGray
        continue
    }
    
    # Parse results - note: per-transaction latencies vary, so we can't get a single "average"
    # We'll capture throughput and runtime, which are the key aggregate metrics
    $throughput = if ($output -match "Throughput \(transactions/sec\):\s+([\d.]+)") { $Matches[1] } else { "N/A" }
    $runtime = if ($output -match "Total Runtime:\s+([\d.]+)\s+seconds") { $Matches[1] } else { "N/A" }
    $successCount = if ($output -match "Successful:\s+(\d+)") { $Matches[1] } else { "N/A" }
    $totalCount = if ($output -match "Total Transactions:\s+(\d+)") { $Matches[1] } else { "N/A" }
    $successRate = if ($successCount -ne "N/A" -and $totalCount -ne "N/A" -and $totalCount -gt 0) { 
        [math]::Round(($successCount / $totalCount) * 100, 1) 
    } else { "N/A" }
    
    $result = [PSCustomObject]@{
        ScaleFactor = $scale
        Threads = $currentThreads
        Throughput = $throughput
        SuccessRate = $successRate
        Runtime = $runtime
        BuildTime = [math]::Round($buildDuration, 2)
    }
    
    $results += $result
    
    Write-Host "`nResults for scale factor $scale ($currentThreads threads)" -ForegroundColor Green
    Write-Host "  Throughput: $throughput TPS" -ForegroundColor White
    Write-Host "  Success Rate: $successRate%" -ForegroundColor White
    Write-Host "  Runtime: $runtime seconds`n" -ForegroundColor White
    
    # Optional: Drop database after benchmark to save space
    # Write-Host "Cleaning up database..." -ForegroundColor Cyan
    # sqlcmd -S $ServerName -E -Q "DROP DATABASE [$dbName]" 2>&1 | Out-Null
}

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "BENCHMARK SUMMARY" -ForegroundColor Cyan
Write-Host "========================================`n" -ForegroundColor Cyan

$results | Format-Table -AutoSize

Write-Host "`n========================================" -ForegroundColor Cyan
Write-Host "BENCHMARK SUMMARY" -ForegroundColor Cyan
Write-Host "========================================`n" -ForegroundColor Cyan

Write-Host ""
Write-Host "ScaleFactor Threads Throughput SuccessRate Runtime BuildTime"
Write-Host "----------- ------- ---------- ----------- ------- ---------"
foreach ($r in $results) {
    $buildTimeMin = [math]::Round($r.BuildTimeSeconds / 60, 2)
    Write-Host ("{0,11} {1,7} {2,10:F2} {3,11:F2} {4,7:F2} {5,9:F2}" -f $r.ScaleFactor, $r.Threads, $r.Throughput, $r.SuccessRate, $r.Runtime, $buildTimeMin)
}

Write-Host "`n========================================" -ForegroundColor Cyan
Write-Host "MARKDOWN OUTPUT FOR DOCUMENTATION" -ForegroundColor Cyan
Write-Host "========================================`n" -ForegroundColor Cyan

Write-Host "## Configuration Detected`n" -ForegroundColor Yellow
Write-Host "**Hardware:**"
Write-Host "- Model: $hardwareModel"
Write-Host "- CPU: $cpuName ($cpuCores cores, $logicalProcessors logical processors)"
Write-Host "- Memory: $totalMemoryGB GB"
Write-Host ""
if ($sqlConfig.Count -gt 0) {
    Write-Host "**SQL Server:**"
    Write-Host "- Edition: $($sqlConfig.Edition)"
    Write-Host "- Version: $($sqlConfig.Version)"
    Write-Host "- Max Server Memory: $($sqlConfig.MaxMemoryMB) MB"
    Write-Host "- Max Degree of Parallelism: $($sqlConfig.MaxDOP)"
    Write-Host ""
}

Write-Host "## Performance Results`n" -ForegroundColor Yellow
Write-Host "| Scale Factor | Threads | Throughput (TPS) | Success Rate | Runtime |"
Write-Host "|--------------|---------|------------------|--------------|---------|"
foreach ($r in $results) {
    Write-Host "| $($r.ScaleFactor) | $($r.Threads) | $($r.Throughput) | $($r.SuccessRate)% | $($r.Runtime)s |"
}

Write-Host "`nBenchmark collection complete!" -ForegroundColor Green

#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Thread scaling analysis
.DESCRIPTION
    Tests TPC-E performance across different thread counts to find optimal concurrency.
    Results help identify the sweet spot for your hardware configuration.
#>

param(
    [int]$ScaleFactor = 5000,
    [int]$Iterations = 500
)

# Determine tpcesim location
$searchPaths = @(
    (Join-Path $PSScriptRoot "..\tpcesim.exe"),              # Release folder (examples is subfolder)
    (Join-Path $PSScriptRoot "..\build\Release\tpcesim.exe")  # Development build
)
$exe = $searchPaths | Where-Object { Test-Path $_ } | Select-Object -First 1

if (-not $exe) {
    Write-Host "ERROR: tpcesim.exe not found. Searched:" -ForegroundColor Red
    $searchPaths | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
    exit 1
}

$threadCounts = @(1, 2, 4, 8, 16, 24, 32)

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "THREAD SCALING ANALYSIS" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Scale Factor: $ScaleFactor"
Write-Host "Iterations per thread: $Iterations"
Write-Host ""

$results = @()

foreach ($threads in $threadCounts) {
    Write-Host "Testing with $threads threads..." -ForegroundColor Yellow
    
    $output = & $exe `
        -S localhost `
        -d tpce `
        -E `
        -n $threads `
        -r $Iterations `
        -s $ScaleFactor 2>&1 | Out-String
    
    # Extract TPS from output
    if ($output -match 'Throughput \(transactions/sec\):\s+([\d.]+)') {
        $tps = [double]$matches[1]
        $results += [PSCustomObject]@{
            Threads = $threads
            TPS = $tps
        }
        Write-Host "  Result: $tps TPS" -ForegroundColor Green
    }
    
    Write-Host ""
}

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "SUMMARY" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
$results | Format-Table -AutoSize

$optimal = $results | Sort-Object TPS -Descending | Select-Object -First 1
Write-Host "Optimal configuration: $($optimal.Threads) threads = $($optimal.TPS) TPS" -ForegroundColor Green

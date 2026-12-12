#!/usr/bin/env pwsh
<#
.SYNOPSIS
    TPC-E with administrative transactions
.DESCRIPTION
    Tests all 12 TPC-E transaction types including Data-Maintenance and Trade-Cleanup.
    Useful for testing lock contention and write operation impact.
#>

param(
    [int]$Threads = 24,
    [int]$Iterations = 500,
    [int]$ScaleFactor = 5000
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

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "TPC-E WITH ADMINISTRATIVE TRANSACTIONS" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Threads:      $Threads"
Write-Host "Iterations:   $Iterations"
Write-Host "Scale Factor: $ScaleFactor"
Write-Host ""
Write-Host "Testing all 12 transaction types including:" -ForegroundColor Yellow
Write-Host "  - Data-Maintenance (updates reference tables)" -ForegroundColor Yellow
Write-Host "  - Trade-Cleanup (removes old trades)" -ForegroundColor Yellow
Write-Host ""

& $exe `
    -S localhost `
    -d tpce `
    -E `
    -n $Threads `
    -r $Iterations `
    -s $ScaleFactor `
    --admin-txns `
    -v 10

Write-Host "`nTest complete!" -ForegroundColor Green
Write-Host "Check for lock contention in SQL Server wait stats" -ForegroundColor Cyan

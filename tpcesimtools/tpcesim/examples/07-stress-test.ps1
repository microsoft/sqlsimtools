#!/usr/bin/env pwsh
<#
.SYNOPSIS
    High-concurrency stress test
.DESCRIPTION
    Pushes the database to its limits with high thread count and large scale factor.
    Useful for identifying bottlenecks and maximum capacity.
#>

param(
    [int]$Threads = 100,
    [int]$Iterations = 500,
    [int]$ScaleFactor = 10000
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
Write-Host "HIGH-CONCURRENCY STRESS TEST" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Threads:      $Threads"
Write-Host "Iterations:   $Iterations"
Write-Host "Scale Factor: $ScaleFactor"
Write-Host ""
Write-Host "WARNING: This will generate heavy load on the database!" -ForegroundColor Yellow
Write-Host "Press Ctrl+C to cancel, or any key to continue..." -ForegroundColor Yellow
$null = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
Write-Host ""

& $exe `
    -S localhost `
    -d tpce `
    -E `
    -n $Threads `
    -r $Iterations `
    -s $ScaleFactor `
    -v 10

Write-Host "`nStress test complete!" -ForegroundColor Green
Write-Host "Review P95/P99 latencies and check for errors" -ForegroundColor Cyan

#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Realistic TPC-E user simulation
.DESCRIPTION
    Simulates realistic user behavior with approximate workload think times.
    Useful for capacity planning and realistic load testing.
#>

param(
    [int]$Users = 10,
    [int]$Duration = 300,  # seconds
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

# Calculate iterations based on duration and expected TPS with think times
# With think times, expect ~0.3-0.5 TPS per thread
$expectedTpsPerThread = 0.4
$iterations = [int]($Duration * $expectedTpsPerThread)

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "REALISTIC USER SIMULATION" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Simulated Users:     $Users"
Write-Host "Target Duration:     $Duration seconds"
Write-Host "Iterations per user: $iterations"
Write-Host "Scale Factor:        $ScaleFactor"
Write-Host ""
Write-Host "Using TPC-E think times (0-10 seconds per transaction)" -ForegroundColor Yellow
Write-Host ""

& $exe `
    -S localhost `
    -d tpce `
    -E `
    -n $Users `
    -r $iterations `
    -s $ScaleFactor `
    --tpce-think-times `
    -v 30

Write-Host "`nSimulation complete!" -ForegroundColor Green

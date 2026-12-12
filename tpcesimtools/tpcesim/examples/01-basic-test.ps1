#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Basic TPC-E workload test
.DESCRIPTION
    Simple test to verify connectivity and run a basic TPC-E workload.
    Uses Windows Authentication with minimal threads and iterations.
#>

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

# Basic connectivity test
Write-Host "Running basic TPC-E workload test..." -ForegroundColor Cyan

& $exe `
    -S localhost `
    -d tpce `
    -E `
    -n 1 `
    -r 10 `
    -s 1000

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "`nTest complete!" -ForegroundColor Green

#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Demonstrates using tpcesim with default localhost server
.DESCRIPTION
    This example shows how to run tpcesim without specifying the -S parameter,
    which automatically defaults to localhost. This is convenient for testing
    against a local SQL Server instance.
#>

param(
    [string]$DatabaseName = "tpce"
)

$ErrorActionPreference = "Stop"

$exe = "..\tpcesim.exe"

if (-not (Test-Path $exe)) {
    Write-Host "ERROR: tpcesim.exe not found at $exe" -ForegroundColor Red
    Write-Host "Ensure tpcesim.exe is in the parent directory" -ForegroundColor Yellow
    exit 1
}

Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "EXAMPLE 09: Default Localhost Server" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "This example demonstrates running tpcesim without the -S parameter." -ForegroundColor White
Write-Host "When -S is omitted, tpcesim automatically connects to localhost." -ForegroundColor White
Write-Host ""

# Test 1: Basic run without -S
Write-Host "Test 1: Basic TPC-E Run (no -S parameter)" -ForegroundColor Yellow
Write-Host "  Command: tpcesim.exe -d $DatabaseName -E -n 2 -r 10 -s 1000" -ForegroundColor Gray
Write-Host "  Server: localhost (default)" -ForegroundColor Gray
Write-Host ""

& $exe -d $DatabaseName -E -n 2 -r 10 -s 1000

if ($LASTEXITCODE -ne 0) {
    Write-Host ""
    Write-Host "ERROR: Test failed" -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "========================================" -ForegroundColor Green
Write-Host "Test 2: Verbose Mode with Default Server" -ForegroundColor Yellow
Write-Host "========================================" -ForegroundColor Green
Write-Host "  Command: tpcesim.exe -d $DatabaseName -E -n 1 -r 5 -s 1000 -v" -ForegroundColor Gray
Write-Host "  This shows connection details, confirming localhost is used" -ForegroundColor Gray
Write-Host ""

& $exe -d $DatabaseName -E -n 1 -r 5 -s 1000 -v

if ($LASTEXITCODE -ne 0) {
    Write-Host ""
    Write-Host "ERROR: Test failed" -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "========================================" -ForegroundColor Green
Write-Host "SUCCESS!" -ForegroundColor Green
Write-Host "========================================" -ForegroundColor Green
Write-Host ""
Write-Host "Key Takeaways:" -ForegroundColor Cyan
Write-Host "  • Omitting -S defaults to localhost" -ForegroundColor White
Write-Host "  • Convenient for local testing" -ForegroundColor White
Write-Host "  • Use -S for remote servers or Azure SQL" -ForegroundColor White
Write-Host "  • Examples:" -ForegroundColor White
Write-Host "      tpcesim.exe -d tpce -E -n 10 -r 100" -ForegroundColor Gray
Write-Host "      tpcesim.exe -d tpce -E -s 5000 -n 20 -r 1000" -ForegroundColor Gray
Write-Host ""

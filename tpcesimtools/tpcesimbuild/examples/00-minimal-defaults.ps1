#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Minimal example using all defaults (localhost, TPCE database, 1000 customers)
.DESCRIPTION
    This example shows the simplest possible invocation using only Windows Authentication.
    Defaults used:
    - Server: localhost
    - Database: TPCE
    - Customer Count: 1000
    - Threads: 1 (sequential)
    
    The database will be created if it doesn't exist.
#>

$ErrorActionPreference = "Stop"

Write-Host "`n========================================" -ForegroundColor Cyan
Write-Host "Minimal TPC-E Build - All Defaults" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Server:   localhost (default)" -ForegroundColor Yellow
Write-Host "Database: TPCE (default)" -ForegroundColor Yellow
Write-Host "Scale:    1000 customers (default)" -ForegroundColor Yellow
Write-Host "Auth:     Windows Authentication (-E)" -ForegroundColor Yellow
Write-Host "========================================`n" -ForegroundColor Cyan

# Run with just -E flag - everything else uses defaults
.\build\Release\tpcesimbuild.exe -E

if ($LASTEXITCODE -eq 0) {
    Write-Host "`n✓ Database built successfully!" -ForegroundColor Green
} else {
    Write-Host "`n✗ Build failed with exit code $LASTEXITCODE" -ForegroundColor Red
    exit $LASTEXITCODE
}

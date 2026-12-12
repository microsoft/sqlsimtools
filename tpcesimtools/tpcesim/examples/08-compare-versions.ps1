#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Compare SQL Server versions
.DESCRIPTION
    Runs identical workloads against two SQL Server instances to compare performance.
    Useful for testing SQL Server 2025 optimized locking improvements.
#>

param(
    [Parameter(Mandatory=$true)]
    [string]$Server1,  # e.g., "sql2022"
    
    [Parameter(Mandatory=$true)]
    [string]$Server2,  # e.g., "sql2025"
    
    [string]$DatabaseName = "tpce",
    [int]$Threads = 50,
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
Write-Host "SQL SERVER VERSION COMPARISON" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Server 1: $Server1"
Write-Host "Server 2: $Server2"
Write-Host "Database: $DatabaseName"
Write-Host ""

$results = @()

# Test Server 1
Write-Host "Testing $Server1..." -ForegroundColor Yellow
$output1 = & $exe `
    -S $Server1 `
    -d $DatabaseName `
    -E `
    -n $Threads `
    -r $Iterations `
    -s $ScaleFactor `
    --admin-txns 2>&1 | Out-String

if ($output1 -match 'Throughput \(transactions/sec\):\s+([\d.]+)') {
    $tps1 = [double]$matches[1]
    Write-Host "  TPS: $tps1" -ForegroundColor Green
}

Start-Sleep -Seconds 5

# Test Server 2
Write-Host "Testing $Server2..." -ForegroundColor Yellow
$output2 = & $exe `
    -S $Server2 `
    -d $DatabaseName `
    -E `
    -n $Threads `
    -r $Iterations `
    -s $ScaleFactor `
    --admin-txns 2>&1 | Out-String

if ($output2 -match 'Throughput \(transactions/sec\):\s+([\d.]+)') {
    $tps2 = [double]$matches[1]
    Write-Host "  TPS: $tps2" -ForegroundColor Green
}

Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "COMPARISON RESULTS" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "$Server1 TPS: $tps1"
Write-Host "$Server2 TPS: $tps2"

if ($tps2 -gt $tps1) {
    $improvement = [math]::Round((($tps2 - $tps1) / $tps1) * 100, 2)
    Write-Host "$Server2 is $improvement% faster" -ForegroundColor Green
} elseif ($tps1 -gt $tps2) {
    $degradation = [math]::Round((($tps1 - $tps2) / $tps1) * 100, 2)
    Write-Host "$Server1 is $degradation% faster" -ForegroundColor Yellow
} else {
    Write-Host "Performance is identical" -ForegroundColor Cyan
}

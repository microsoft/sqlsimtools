#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Validates that all examples work correctly across help text, documentation, and example scripts.

.DESCRIPTION
    This script tests three categories of examples:
    1. Help text examples (from -? output)
    2. tpcesim.md documentation examples
    3. Example scripts in the examples/ folder
    
    Tests use Windows Authentication against localhost by default.
    Some tests are skipped when they require Azure SQL.

.PARAMETER Server
    SQL Server instance (default: localhost)

.PARAMETER Database
    Database name for TPC-E tests (default: tpce)

.PARAMETER ExePath
    Path to tpcesim.exe (default: .\build\Release\tpcesim.exe)

.PARAMETER UseEntraAuth
    Use Microsoft Entra interactive authentication (for Azure SQL)

.PARAMETER UseTokenAuth
    Use access token authentication (for Azure SQL)

.PARAMETER Token
    Access token for Azure SQL Database authentication

.EXAMPLE
    .\test-examples.ps1
    Run all example validation tests against localhost

.EXAMPLE
    .\test-examples.ps1 -Server "myserver.database.windows.net" -Database "tpce" -UseEntraAuth
    Run tests against Azure SQL with Microsoft Entra interactive authentication

.EXAMPLE
    $token = (az account get-access-token --resource https://database.windows.net/ --query accessToken -o tsv)
    .\test-examples.ps1 -Server "myserver.database.windows.net" -Database "tpce" -UseTokenAuth -Token $token
    Run tests against Azure SQL with access token authentication
#>

param(
    [string]$Server = "localhost",
    [string]$Database = "tpce",
    [switch]$UseEntraAuth,
    [switch]$UseTokenAuth,
    [string]$Token = "",
    [string]$ExePath = ".\build\Release\tpcesim.exe"
)

$ErrorActionPreference = "Continue"

# Verify tpcesim.exe exists
if (-not (Test-Path $ExePath)) {
    Write-Host "ERROR: tpcesim.exe not found at $ExePath" -ForegroundColor Red
    Write-Host "Run build.ps1 first to build the project" -ForegroundColor Yellow
    exit 1
}

# Validate token auth parameters - auto-acquire token if not provided
if ($UseTokenAuth -and [string]::IsNullOrEmpty($Token)) {
    Write-Host "No token provided, attempting to acquire via Azure CLI..." -ForegroundColor Cyan
    try {
        $null = az --version 2>&1
        $Token = (az account get-access-token --resource https://database.windows.net/ --query accessToken -o tsv)
        if ([string]::IsNullOrEmpty($Token)) {
            Write-Host "ERROR: Failed to acquire token. Make sure you're logged in with 'az login'" -ForegroundColor Red
            exit 1
        }
        Write-Host "✓ Token acquired successfully" -ForegroundColor Green
    } catch {
        Write-Host "ERROR: Azure CLI (az) not found. Please install Azure CLI or provide -Token parameter" -ForegroundColor Red
        Write-Host "Install: winget install Microsoft.AzureCLI" -ForegroundColor Yellow
        exit 1
    }
}

$script:testsPassed = 0
$script:testsFailed = 0
$script:testsSkipped = 0

# Set authentication arguments based on mode
$isAzure = $Server -like "*.database.windows.net*"
if ($UseTokenAuth) {
    $script:AuthArgs = @("-T", $Token)
    $script:AuthName = "Access Token"
} elseif ($UseEntraAuth) {
    $script:AuthArgs = @("-A")
    $script:AuthName = "Microsoft Entra Interactive"
} else {
    $script:AuthArgs = @("-E")
    $script:AuthName = "Windows Authentication"
}

function Test-Example {
    param(
        [string]$Name,
        [string[]]$Arguments,
        [switch]$ExpectSuccess = $true,
        [switch]$SkipOnLocalhost = $false,
        [switch]$SkipOnAzure = $false
    )
    
    $script:totalTests++
    
    if ($SkipOnLocalhost -and $Server -eq "localhost") {
        Write-Host "⚠ SKIPPED: $Name (localhost-specific skip)" -ForegroundColor Yellow
        $script:testsSkipped++
        return
    }
    
    if ($SkipOnAzure -and $isAzure) {
        Write-Host "⚠ SKIPPED: $Name (Azure-specific skip)" -ForegroundColor Yellow
        $script:testsSkipped++
        return
    }
    
    Write-Host "Testing: $Name" -ForegroundColor Cyan
    Write-Host "  Command: $ExePath $($Arguments -join ' ')" -ForegroundColor Gray
    
    try {
        $output = & $ExePath @Arguments 2>&1 | Out-String
        $exitCode = $LASTEXITCODE
        
        if ($ExpectSuccess -and $exitCode -eq 0) {
            Write-Host "✓ PASSED" -ForegroundColor Green
            $script:testsPassed++
        } elseif (-not $ExpectSuccess -and $exitCode -ne 0) {
            Write-Host "✓ PASSED (expected failure)" -ForegroundColor Green
            $script:testsPassed++
        } else {
            Write-Host "✗ FAILED (exit code: $exitCode)" -ForegroundColor Red
            Write-Host "  Output: $($output.Substring(0, [Math]::Min(200, $output.Length)))..." -ForegroundColor Gray
            $script:testsFailed++
        }
    } catch {
        Write-Host "✗ FAILED (exception: $($_.Exception.Message))" -ForegroundColor Red
        $script:testsFailed++
    }
}

Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "TPC-E EXAMPLE VALIDATION TESTS" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Server: $Server" -ForegroundColor White
Write-Host "Database: $Database" -ForegroundColor White
Write-Host "Authentication: $AuthName" -ForegroundColor White
Write-Host ""

# ============================================================
# SECTION 1: Help Text Examples
# ============================================================
Write-Host ""
Write-Host "--- HELP TEXT EXAMPLES ---" -ForegroundColor Yellow

# Example 1: Minimal TPC-E benchmark
Test-Example -Name "Help Example 1: Minimal TPC-E benchmark" `
    -Arguments (@("-S", $Server, "-d", $Database) + $AuthArgs + @("-r", "5"))

# Example 2: TPC-E with threads and iterations
Test-Example -Name "Help Example 2: TPC-E with threads" `
    -Arguments (@("-S", $Server, "-d", $Database) + $AuthArgs + @("-n", "2", "-r", "5"))

# Example 3: Azure SQL with Entra (skip on localhost)
Test-Example -Name "Help Example 3: Azure SQL with Entra" `
    -Arguments @("-S", "myserver.database.windows.net", "-d", "tpce", "-A", "-n", "1", "-r", "1") `
    -SkipOnLocalhost

# ============================================================
# SECTION 2: Documentation Examples (tpcesim.md)
# ============================================================
Write-Host ""
Write-Host "--- DOCUMENTATION EXAMPLES ---" -ForegroundColor Yellow

# Basic verbose test
Test-Example -Name "Doc Example: Verbose mode" `
    -Arguments (@("-S", $Server, "-d", $Database) + $AuthArgs + @("-n", "1", "-r", "5", "-v"))

# JSON output
Test-Example -Name "Doc Example: JSON output" `
    -Arguments (@("-S", $Server, "-d", $Database) + $AuthArgs + @("-n", "1", "-r", "5", "-json"))

# ============================================================
# SECTION 3: Example Scripts Validation
# ============================================================
Write-Host ""
Write-Host "--- EXAMPLE SCRIPTS ---" -ForegroundColor Yellow

$examplesDir = Join-Path (Split-Path $ExePath -Parent | Split-Path -Parent | Split-Path -Parent) "examples"
if (-not (Test-Path $examplesDir)) {
    $examplesDir = ".\examples"
}

if (Test-Path $examplesDir) {
    # Test basic example (01-basic-test.ps1 pattern)
    Test-Example -Name "Example Script Pattern: Basic test" `
        -Arguments (@("-S", $Server, "-d", $Database) + $AuthArgs + @("-n", "1", "-r", "10", "-s", "500"))
    
    # Test performance benchmark pattern
    Test-Example -Name "Example Script Pattern: Performance benchmark" `
        -Arguments (@("-S", $Server, "-d", $Database) + $AuthArgs + @("-n", "4", "-r", "25", "-s", "500"))
    
    # Test verbose with JSON
    Test-Example -Name "Example Script Pattern: Verbose JSON" `
        -Arguments (@("-S", $Server, "-d", $Database) + $AuthArgs + @("-n", "2", "-r", "10", "-json", "-v"))
} else {
    Write-Host "⚠ Examples directory not found at $examplesDir" -ForegroundColor Yellow
}

# ============================================================
# SUMMARY
# ============================================================
Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "TEST SUMMARY" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Passed:  $($script:testsPassed)" -ForegroundColor Green
Write-Host "Failed:  $($script:testsFailed)" -ForegroundColor $(if ($script:testsFailed -gt 0) { "Red" } else { "Green" })
Write-Host "Skipped: $($script:testsSkipped)" -ForegroundColor Yellow
Write-Host ""

if ($script:testsFailed -gt 0) {
    Write-Host "RESULT: SOME TESTS FAILED" -ForegroundColor Red
    exit 1
} else {
    Write-Host "RESULT: ALL TESTS PASSED" -ForegroundColor Green
    exit 0
}

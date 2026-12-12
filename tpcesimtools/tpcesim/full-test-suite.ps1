#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Comprehensive test suite for tpcesim - Full regression testing.
    For quick validation, use smoke-test.ps1 instead.

.DESCRIPTION
    This script performs comprehensive validation tests (~57 tests) covering:
    - EGen mixed workload samples (not deterministic all-transaction coverage)
    - Multi-threaded concurrency (2, 4, 8, 16, 24, 32 threads)
    - Parameter validation and error handling
    - Authentication modes (Windows, Entra, Token)
    - Connection options and encryption
    - JSON output (success and error formats)
    - File output (-o option)
    - Stress tests with high iterations
    - CLI-only customer scale acceptance/rejection; one dataset for live runs
    - Database validation
    Expected duration: 30-120 seconds depending on options.

.PARAMETER Server
    Explicit SQL Server instance (required; no default target)
    Automatically detects Azure SQL Database if name contains 'database.windows.net'

.PARAMETER Database
    Explicit EGen-built database name (required)

.PARAMETER EGenInput
    Licensed EGen 1.14.0 flat_in directory (default: TPC_EGEN_INPUT).

.PARAMETER Customers
    Dataset customer count, 1000-50000 in multiples of 1000 (default: 1000).

.PARAMETER EGenScaleFactor
    Dataset customers per tpsE (default: 500).

.PARAMETER DaysInitialTrades
    Dataset initial trade history workdays (default: 300).

.PARAMETER RecoverPending
    Explicitly restore prior-run market work before each measured run.

.PARAMETER UseToken
    Access token for Azure SQL Database authentication (optional)
    When provided, uses -T (access token) instead of -A (interactive login)

.PARAMETER SkipBuild
    Skip the build step and use existing executable

.PARAMETER StopOnError
    Stop execution on first test failure

.PARAMETER OutputFile
    Save test results to specified file

.PARAMETER Verbose
    Verbosity level (0=minimal, 1=normal, 2=detailed, 3=debug)
    Level 1: Show test commands being executed
    Level 2: Show full output from each test
    Level 3: Show all debug information

.PARAMETER SkipStress
    Skip time-consuming stress tests (high thread counts, high iterations)

.PARAMETER SkipDbValidation
    Skip database validation tests that create/drop test databases
    (Required for Azure SQL Database since CREATE DATABASE is not supported)

.PARAMETER QuickMode
    Run in quick mode with reduced iterations (50% faster)

.EXAMPLE
    .\full-test-suite.ps1 -Server localhost -Database tpce_1000
    Run all tests against localhost with Windows Authentication

.EXAMPLE
    .\full-test-suite.ps1 -Server localhost -Database tpce_1000 -SkipStress
    Run all tests except stress tests

.EXAMPLE
    .\full-test-suite.ps1 -Server "myserver.database.windows.net" -Database "tpce" -SkipDbValidation
    Run tests against Azure SQL Database (skips DB validation tests)

.EXAMPLE
    $token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
    .\full-test-suite.ps1 -Server "myserver.database.windows.net" -Database "tpce" -UseToken $token -SkipDbValidation
    Run tests against Azure SQL Database using access token

.EXAMPLE
    .\full-test-suite.ps1 -Server localhost -Database tpce_1000 -StopOnError -OutputFile "results.txt" -Verbose 2
    Run tests, stop on first failure, save results to file with detailed output
#>

param(
    [ValidateNotNullOrEmpty()][string]$Server,
    [ValidateNotNullOrEmpty()][string]$Database,
    [string]$EGenInput = $env:TPC_EGEN_INPUT,
    [ValidateRange(1000, 50000)][ValidateScript({ $_ % 1000 -eq 0 })][int]$Customers = 1000,
    [ValidateRange(1, 1000000)][int]$EGenScaleFactor = 500,
    [ValidateRange(1, 3650)][int]$DaysInitialTrades = 300,
    [switch]$RecoverPending,
    [string]$UseToken = "",
    [switch]$SkipBuild,
    [switch]$StopOnError,
    [string]$OutputFile = "",
    [int]$Verbose = 0,
    [switch]$SkipStress,
    [switch]$SkipDbValidation,
    [switch]$QuickMode
)

$ErrorActionPreference = "Continue"
if ([string]::IsNullOrWhiteSpace($Server) -or [string]::IsNullOrWhiteSpace($Database)) {
    throw 'Explicit Server and Database are required; no fallback target is allowed.'
}
if ([string]::IsNullOrWhiteSpace($EGenInput) -or -not (Test-Path -LiteralPath $EGenInput -PathType Container)) {
    throw 'Supply -EGenInput or TPC_EGEN_INPUT pointing to the licensed EGen flat_in directory.'
}
$EGenInput = (Resolve-Path -LiteralPath $EGenInput).Path
$script:EGenArgs = @('-egen-input', $EGenInput, '-s', "$Customers",
                     '-egen-scale', "$EGenScaleFactor", '-egen-days', "$DaysInitialTrades")
if ($RecoverPending) { $script:EGenArgs += '--recover-pending' }

# Ensure we're in the script directory for relative paths
Push-Location $PSScriptRoot

$testsPassed = 0
$testsFailed = 0
$testsSkipped = 0
$startTime = Get-Date
$testResults = @()
$stopExecution = $false

$exe = ".\build\Release\tpcesim.exe"

# Auto-detect if this is Azure SQL Database based on server name
$IsAzure = $Server -match 'database\.windows\.net'

# Auto-skip DB validation for Azure (can't create databases)
if ($IsAzure) {
    $SkipDbValidation = $true
}

# Quick mode reduces iterations
$iterMultiplier = if ($QuickMode) { 0.5 } else { 1.0 }

# Set authentication based on target and token availability
if ($IsAzure) {
    if ($UseToken) {
        $script:BaseAuthArgs = @("-S", $Server, "-d", $Database, "-T", $UseToken)
        $AuthMethod = "Access Token (Automated)"
    } else {
        $script:BaseAuthArgs = @("-S", $Server, "-d", $Database, "-A")
        $AuthMethod = "Microsoft Entra Interactive"
    }
} else {
    $script:BaseAuthArgs = @("-S", $Server, "-d", $Database, "-E")
    $AuthMethod = "Windows Integrated"
}
$script:BaseAuthArgs += $script:EGenArgs

# Output helper function
function Write-TestOutput {
    param(
        [string]$Message,
        [string]$ForegroundColor = "White",
        [switch]$NoNewline
    )
    
    $params = @{
        Object = $Message
        ForegroundColor = $ForegroundColor
    }
    if ($NoNewline) { $params.NoNewline = $true }
    
    Write-Host @params
    
    if ($OutputFile) {
        if ($NoNewline) {
            [System.IO.File]::AppendAllText($OutputFile, $Message)
        } else {
            Add-Content -Path $OutputFile -Value $Message
        }
    }
}

# Initialize output file
if ($OutputFile) {
    $timestamp = Get-Date -Format "yyyy-MM-dd HH:mm:ss"
    Set-Content -Path $OutputFile -Value "TPCESIM FULL TEST SUITE RESULTS - $timestamp`n"
}

Write-TestOutput "`n========================================" -ForegroundColor Cyan
Write-TestOutput "TPCESIM FULL TEST SUITE" -ForegroundColor Cyan
Write-TestOutput "========================================" -ForegroundColor Cyan
Write-TestOutput "Server  : $Server" -ForegroundColor White
Write-TestOutput "Database: $Database" -ForegroundColor White
Write-TestOutput "Auth    : $AuthMethod" -ForegroundColor White
if ($IsAzure) {
    Write-TestOutput "Environment: Azure SQL Database" -ForegroundColor Cyan
} else {
    Write-TestOutput "Environment: SQL Server (on-premises or local)" -ForegroundColor Cyan
}
Write-TestOutput "Test Set: Comprehensive regression (~57 tests)" -ForegroundColor White
if ($QuickMode) {
    Write-TestOutput "Mode    : Quick mode (reduced iterations)" -ForegroundColor Yellow
}
if ($SkipStress) {
    Write-TestOutput "Mode    : Skipping stress tests" -ForegroundColor Yellow
}
if ($SkipDbValidation) {
    Write-TestOutput "Mode    : Skipping DB validation tests" -ForegroundColor Yellow
}
if ($StopOnError) {
    Write-TestOutput "Mode    : Stop on first error" -ForegroundColor Yellow
}
if ($OutputFile) {
    Write-TestOutput "Output  : $OutputFile" -ForegroundColor White
}
Write-TestOutput "========================================`n" -ForegroundColor Cyan

function Invoke-Tpcesim {
    $allArgs = $script:BaseAuthArgs + $args
    & $exe $allArgs
}

function Invoke-TpcesimExplicit {
    $allArgs = $script:EGenArgs + $args
    & $exe $allArgs
}

function ConvertFrom-WorkloadJson([string[]]$JsonOutput) {
    $metrics = ($JsonOutput -join "`n") | ConvertFrom-Json -ErrorAction Stop
    if ($metrics.success -ne $true -or $metrics.official_tpce_result -ne $false -or
        $metrics.throughput_metric -ne 'committed_trade_results_per_second' -or
        $metrics.workload_generator.name -ne 'TPC-E EGen' -or
        $metrics.workload_generator.version -ne '1.14.0' -or
        $metrics.workload_generator.customers -ne $Customers -or
        $metrics.workload_generator.customers_per_tpse -ne $EGenScaleFactor -or
        $metrics.workload_generator.initial_trade_days -ne $DaysInitialTrades) {
        throw 'Expected a successful, nonofficial EGen run matching the selected dataset.'
    }
    foreach ($field in @('total_transactions', 'successful_transactions', 'failed_transactions',
                         'completed_trade_results', 'elapsed_seconds', 'trade_results_per_second',
                         'workload_transactions_per_second', 'tpsE', 'pending_limit_orders',
                         'submitted_market_executions', 'pending_market_executions', 'pending_submitted_trades')) {
        if ($null -eq $metrics.$field -or $metrics.$field -lt 0 -or
            [double]::IsNaN([double]$metrics.$field) -or [double]::IsInfinity([double]$metrics.$field)) {
            throw "Missing or invalid metric: $field"
        }
    }
    $count = 0
    $successes = 0
    $failures = 0
    $completed = 0
    foreach ($transaction in $metrics.transactions) {
        if ($null -eq $transaction.type -or $null -eq $transaction.count -or
            $null -eq $transaction.successful -or $null -eq $transaction.failed -or
            $transaction.successful -lt 0 -or $transaction.failed -lt 0 -or
            $transaction.count -ne ($transaction.successful + $transaction.failed)) {
            throw 'Invalid per-transaction counts.'
        }
        $count += $transaction.count
        $successes += $transaction.successful
        $failures += $transaction.failed
        if ($transaction.type -eq 'Trade-Result') { $completed += $transaction.successful }
    }
    if ($count -le 0 -or $metrics.total_transactions -ne $count -or
        $metrics.successful_transactions -ne $successes -or $metrics.failed_transactions -ne $failures -or
        $metrics.completed_trade_results -ne $completed -or $metrics.tpsE -ne $metrics.trade_results_per_second -or
        $metrics.pending_submitted_trades -ne 0 -or $metrics.pending_market_executions -ne 0 -or
        $metrics.submitted_market_executions -lt $completed) {
        throw 'Actual transaction counts or drained market state are inconsistent.'
    }
    $primaryRate = 0
    $aggregateRate = 0
    if ($metrics.elapsed_seconds -gt 0) {
        $primaryRate = $completed / $metrics.elapsed_seconds
        $aggregateRate = $successes / $metrics.elapsed_seconds
    }
    if ([Math]::Abs($metrics.trade_results_per_second - $primaryRate) -gt [Math]::Max(1e-8, $primaryRate * 1e-6) -or
        [Math]::Abs($metrics.workload_transactions_per_second - $aggregateRate) -gt [Math]::Max(1e-8, $aggregateRate * 1e-6)) {
        throw 'Throughput must use actual committed counts and the fixed measurement interval.'
    }
    $timestampSeconds = ([datetime]$metrics.end_time - [datetime]$metrics.start_time).TotalSeconds
    if ([Math]::Abs($timestampSeconds - $metrics.elapsed_seconds) -gt 0.0011) {
        throw 'JSON timestamps must describe the measurement interval.'
    }
    return $metrics
}

function Test-Command {
    param(
        [string]$Name,
        [string]$Description,
        [scriptblock]$Command,
        [string]$ExpectedOutput = $null,
        [string]$ExpectedError = $null,
        [bool]$ShouldFail = $false
    )

    # Check if we should stop
    if ($script:stopExecution) {
        return
    }

    Write-TestOutput "TEST: $Name" -ForegroundColor Yellow
    if ($Verbose -ge 1) {
        Write-TestOutput "  Description: $Description" -ForegroundColor Gray
        $commandText = $Command.ToString().Trim()
        Write-TestOutput "  Command: $commandText" -ForegroundColor DarkCyan
    }

    try {
        $output = & $Command 2>&1 | Out-String
        $exitCode = $LASTEXITCODE

        if ($Verbose -ge 2) {
            Write-TestOutput "  Exit Code: $exitCode" -ForegroundColor Gray
            Write-TestOutput "  Output (first 500 chars):" -ForegroundColor Gray
            Write-TestOutput "    $($output.Substring(0, [Math]::Min(500, $output.Length)))" -ForegroundColor DarkGray
        }

        $passed = $true
        $failReason = ""

        if ($ShouldFail) {
            if ($exitCode -eq 0) {
                $failReason = "Expected non-zero exit code but got 0"
                $passed = $false
            }
        } else {
            if ($exitCode -ne 0) {
                $failReason = "Exit code $exitCode"
                $passed = $false
            }
        }

        if ($passed -and $ExpectedOutput -and $output -notmatch $ExpectedOutput) {
            $failReason = "Output didn't contain expected text: $ExpectedOutput"
            $passed = $false
        }

        if ($passed -and $ExpectedError -and $output -notmatch $ExpectedError) {
            $failReason = "Output didn't contain expected error: $ExpectedError"
            $passed = $false
        }

        $result = @{
            Name = $Name
            Description = $Description
            Passed = $passed
            ExitCode = $exitCode
            FailReason = $failReason
        }
        $script:testResults += $result

        if ($passed) {
            Write-TestOutput "  PASSED" -ForegroundColor Green
            $script:testsPassed++
        } else {
            Write-TestOutput "  FAILED: $failReason" -ForegroundColor Red
            if ($Verbose -lt 2 -and $output.Length -gt 0) {
                Write-TestOutput "  Output: $($output.Substring(0, [Math]::Min(300, $output.Length)))" -ForegroundColor DarkGray
            }
            $script:testsFailed++
            
            if ($StopOnError) {
                Write-TestOutput "`n*** STOPPING: -StopOnError specified ***" -ForegroundColor Red
                $script:stopExecution = $true
            }
        }
    }
    catch {
        $exceptionMessage = $_.Exception.Message
        $passed = $false

        if ($ShouldFail) {
            if ($ExpectedError -and $exceptionMessage -match $ExpectedError) {
                $passed = $true
            } elseif (-not $ExpectedError) {
                $passed = $true
            }
        }

        $result = @{
            Name = $Name
            Description = $Description
            Passed = $passed
            ExitCode = -1
            FailReason = $exceptionMessage
        }
        $script:testResults += $result

        if ($passed) {
            Write-TestOutput "  PASSED" -ForegroundColor Green
            $script:testsPassed++
        } else {
            Write-TestOutput "  FAILED: $exceptionMessage" -ForegroundColor Red
            $script:testsFailed++
            
            if ($StopOnError) {
                Write-TestOutput "`n*** STOPPING: -StopOnError specified ***" -ForegroundColor Red
                $script:stopExecution = $true
            }
        }
    }

    Write-TestOutput ""
}

function Skip-Test {
    param(
        [string]$Name,
        [string]$Reason
    )
    
    if ($script:stopExecution) {
        return
    }
    
    Write-TestOutput "TEST: $Name" -ForegroundColor Yellow
    Write-TestOutput "  SKIPPED: $Reason" -ForegroundColor DarkYellow
    Write-TestOutput ""
    $script:testsSkipped++
    
    $script:testResults += @{
        Name = $Name
        Description = ""
        Passed = $null
        ExitCode = $null
        FailReason = "SKIPPED: $Reason"
    }
}

# Build if needed
if (-not $SkipBuild) {
    Write-TestOutput "Building tpcesim..." -ForegroundColor Cyan
    & .\build.ps1 -Configuration Release
    if ($LASTEXITCODE -ne 0) {
        Write-TestOutput "Build failed!" -ForegroundColor Red
        exit 1
    }
    Write-TestOutput "Build successful`n" -ForegroundColor Green
} else {
    Write-TestOutput "Skipping build (using existing executable)`n" -ForegroundColor Yellow
}

# Verify executable exists
if (-not (Test-Path $exe)) {
    Write-TestOutput "ERROR: Executable not found at $exe" -ForegroundColor Red
    Write-TestOutput "Run build.ps1 first to build the project" -ForegroundColor Yellow
    exit 1
}

# ============================================================
# SECTION 1: BASIC FUNCTIONALITY TESTS
# ============================================================
Write-TestOutput "========================================" -ForegroundColor Cyan
Write-TestOutput "BASIC FUNCTIONALITY TESTS" -ForegroundColor Cyan
Write-TestOutput "========================================`n" -ForegroundColor Cyan

# Test: Help output
Test-Command -Name "Help Display (-h)" -Description "Verify help text is shown with -h" `
    -Command { & $exe -h } `
    -ExpectedOutput "TPC-E SQL Workload Simulator"

# Test: Usage without args
Test-Command -Name "No Arguments" -Description "Run without arguments shows usage" `
    -Command { & $exe } `
    -ExpectedOutput "Usage:" `
    -ShouldFail $true

# Test: Basic TPC-E workload
$basicIter = [int](5 * $iterMultiplier)
Test-Command -Name "Basic TPC-E Workload" -Description "Execute basic TPC-E workload with 1 thread" `
    -Command { Invoke-Tpcesim -n 1 -r $basicIter } `
    -ExpectedOutput "Total Runtime:"

# Test: Default server only when localhost was explicitly selected.
if ($Server -eq 'localhost' -and -not $stopExecution) {
    Test-Command -Name "Default Server (localhost)" -Description "Run with -E and -d without -S defaults to localhost" `
        -Command { Invoke-TpcesimExplicit -E -d $Database -n 1 -r 3 } `
        -ExpectedOutput "Total Runtime:"
} elseif (-not $stopExecution) {
    Skip-Test -Name "Default Server (localhost)" -Reason "Selected target is not localhost"
}

# ============================================================
# SECTION 2: MULTI-THREADED CONCURRENCY TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "MULTI-THREADED CONCURRENCY TESTS" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan
}

# Test: 2 threads
$iter2 = [int](10 * $iterMultiplier)
Test-Command -Name "Concurrency (2 threads)" -Description "Run with 2 threads" `
    -Command { Invoke-Tpcesim -n 2 -r $iter2 } `
    -ExpectedOutput "Threads: 2"

# Test: 4 threads
$iter4 = [int](20 * $iterMultiplier)
Test-Command -Name "Concurrency (4 threads)" -Description "Run with 4 threads" `
    -Command { Invoke-Tpcesim -n 4 -r $iter4 } `
    -ExpectedOutput "Threads: 4"

# Test: 8 threads
$iter8 = [int](50 * $iterMultiplier)
Test-Command -Name "Concurrency (8 threads)" -Description "Run with 8 threads" `
    -Command { Invoke-Tpcesim -n 8 -r $iter8 } `
    -ExpectedOutput "Threads: 8"

# Test: 16 threads
$iter16 = [int](100 * $iterMultiplier)
Test-Command -Name "Concurrency (16 threads)" -Description "Run with 16 threads" `
    -Command { Invoke-Tpcesim -n 16 -r $iter16 } `
    -ExpectedOutput "Threads: 16"

# Stress tests (optional)
if (-not $SkipStress -and -not $stopExecution) {
    # Test: 24 threads
    $iter24 = [int](200 * $iterMultiplier)
    Test-Command -Name "Stress (24 threads)" -Description "Stress test with 24 concurrent threads" `
        -Command { Invoke-Tpcesim -n 24 -r $iter24 } `
        -ExpectedOutput "Threads: 24"

    # Test: 32 threads
    $iter32 = [int](250 * $iterMultiplier)
    Test-Command -Name "Stress (32 threads)" -Description "Stress test with 32 concurrent threads" `
        -Command { Invoke-Tpcesim -n 32 -r $iter32 } `
        -ExpectedOutput "Threads: 32"
} elseif (-not $stopExecution) {
    Skip-Test -Name "Stress (24 threads)" -Reason "-SkipStress specified"
    Skip-Test -Name "Stress (32 threads)" -Reason "-SkipStress specified"
}

# ============================================================
# SECTION 3: SCALE FACTOR TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "SCALE FACTOR TESTS" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan
}

# Scale acceptance is parser-only: -h prevents accessing a mismatched database.
Test-Command -Name "Customer Count 1000 (CLI minimum)" -Description "Accept minimum customer count without database access" `
    -Command { & $exe -s1000 -h } `
    -ExpectedOutput "TPC-E SQL Workload Simulator"

Test-Command -Name "Customer Count 2000 (CLI)" -Description "Accept customer count 2000 without database access" `
    -Command { & $exe -s2000 -h } `
    -ExpectedOutput "TPC-E SQL Workload Simulator"

Test-Command -Name "Customer Count 2500 Rejected (CLI)" -Description "Reject customer count not divisible by 1000" `
    -Command { & $exe -s2500 -h } `
    -ExpectedError "customer count must be a multiple of 1000" `
    -ShouldFail $true

Test-Command -Name "Customer Count 5000 (CLI)" -Description "Accept customer count 5000 without database access" `
    -Command { & $exe -s5000 -h } `
    -ExpectedOutput "TPC-E SQL Workload Simulator"

Test-Command -Name "Customer Count 10000 (CLI)" -Description "Accept customer count 10000 without database access" `
    -Command { & $exe -s10000 -h } `
    -ExpectedOutput "TPC-E SQL Workload Simulator"

# ============================================================
# SECTION 4: TPC-E OPTIONS TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "TPC-E OPTIONS TESTS" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan
}

# Test: Administrative transactions
Test-Command -Name "Admin Transactions" -Description "Run with administrative transactions enabled" `
    -Command { Invoke-Tpcesim -n 1 -r 5 --admin-txns } `
    -ExpectedOutput "Administrative transactions enabled|Administrative Transactions: Enabled"

# Test: Think time (fixed)
Test-Command -Name "Think Time (10ms)" -Description "Run with 10ms think time between operations" `
    -Command { Invoke-Tpcesim -n 1 -r 5 -w 10 } `
    -ExpectedOutput "Think time: 10"

# Test: Think time (higher)
Test-Command -Name "Think Time (50ms)" -Description "Run with 50ms think time" `
    -Command { Invoke-Tpcesim -n 1 -r 3 -w 50 } `
    -ExpectedOutput "Think time: 50"

# Test: TPC-E per-transaction think times
Test-Command -Name "TPC-E Think Times" -Description "Run with approximate per-transaction think times" `
    -Command { Invoke-Tpcesim -n 1 -r 5 --tpce-think-times } `
    -ExpectedOutput "Think times: TPC-E per-transaction"

# Random sampling does not establish deterministic transaction-type coverage.
$mixedSampleIter = [int](200 * $iterMultiplier)
Test-Command -Name "Mixed EGen Workload Sample" -Description "Exercise a random workload sample; exhaustive coverage belongs in deterministic harness unit tests" `
    -Command { Invoke-Tpcesim -n 2 -r $mixedSampleIter } `
    -ExpectedOutput "Total Runtime:"

# ============================================================
# SECTION 5: VERBOSE AND OUTPUT TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "VERBOSE AND OUTPUT TESTS" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan
}

# Test: No verbose (default)
Test-Command -Name "Default Output (no -v)" -Description "Run without verbose flag" `
    -Command { Invoke-Tpcesim -n 1 -r 5 } `
    -ExpectedOutput "Total Runtime:"

# Test: Verbose level 1
Test-Command -Name "Verbose Level 1" -Description "Run with phase progress output" `
    -Command { Invoke-Tpcesim -n 1 -r 10 -v 1 } `
    -ExpectedOutput "\[PHASE"

# Test: Verbose level 2
Test-Command -Name "Verbose Level 2" -Description "Run with detailed output" `
    -Command { Invoke-Tpcesim -n 1 -r 5 -v 2 } `
    -ExpectedOutput "Total Runtime:"

# ============================================================
# SECTION 5B: JSON OUTPUT TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "JSON OUTPUT TESTS" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan
}

# Test: JSON output is valid parseable JSON
Test-Command -Name "JSON Output Valid" -Description "Verify JSON output is parseable JSON with success=true" `
    -Command { 
        $jsonOutput = Invoke-Tpcesim -n 1 -r 5 -json
        try {
            $parsed = ConvertFrom-WorkloadJson $jsonOutput
            if ($parsed.success -eq $true) {
                Write-Output "Valid JSON with success=true"
            } else {
                Write-Output "JSON parsed but success not true"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
        }
    } `
    -ExpectedOutput "Valid JSON with success=true"

# Test: Required fields and actual-count/rate invariants, not threads * iterations.
Test-Command -Name "JSON Required Fields" -Description "Verify committed Trade-Result rates, aggregate counts, interval, and EGen provenance" `
    -Command { 
        $jsonOutput = Invoke-Tpcesim -n 1 -r 5 -json
        try {
            $parsed = ConvertFrom-WorkloadJson $jsonOutput
            if ($null -ne $parsed.tpsE -and $null -ne $parsed.transactions) {
                Write-Output "Valid JSON with tpsE and transactions"
            } else {
                Write-Output "JSON missing required fields"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
        }
    } `
    -ExpectedOutput "Valid JSON with tpsE and transactions"

# Test: JSON transactions array has type field
Test-Command -Name "JSON Transactions Array" -Description "Verify JSON transactions array contains type field" `
    -Command { 
        $jsonOutput = Invoke-Tpcesim -n 1 -r 5 -json
        try {
            $parsed = ConvertFrom-WorkloadJson $jsonOutput
            if ($parsed.transactions -and $parsed.transactions[0].type) {
                Write-Output "Valid JSON transactions with type field"
            } else {
                Write-Output "JSON transactions missing type field"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
        }
    } `
    -ExpectedOutput "Valid JSON transactions with type field"

# Test: JSON with verbose mode adds connection_operations
Test-Command -Name "JSON Verbose Mode" -Description "Verify JSON verbose adds connection_operations" `
    -Command { 
        $jsonOutput = Invoke-Tpcesim -n 1 -r 5 -json -v
        try {
            $parsed = ConvertFrom-WorkloadJson $jsonOutput
            if ($parsed.connection_operations) {
                Write-Output "Valid JSON with connection_operations"
            } else {
                Write-Output "JSON missing connection_operations"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
        }
    } `
    -ExpectedOutput "Valid JSON with connection_operations"

# Test: JSON verbose server edition
Test-Command -Name "JSON Verbose Server Edition" -Description "Verify JSON verbose adds server_edition" `
    -Command { 
        $jsonOutput = Invoke-Tpcesim -n 1 -r 5 -json -v
        try {
            $parsed = ConvertFrom-WorkloadJson $jsonOutput
            if ($parsed.server_edition) {
                Write-Output "Valid JSON with server_edition"
            } else {
                Write-Output "JSON missing server_edition"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
        }
    } `
    -ExpectedOutput "Valid JSON with server_edition"

# Test: JSON error output (validation failure) is valid JSON
Test-Command -Name "JSON Error Valid" -Description "Verify JSON error output is parseable with success=false" `
    -Command { 
        $jsonOutput = Invoke-TpcesimExplicit -S $Server -d master -E -n 1 -r 1 -json 2>&1
        try {
            $parsed = $jsonOutput | ConvertFrom-Json
            if ($parsed.success -eq $false) {
                Write-Output "Valid JSON with success=false"
            } else {
                Write-Output "JSON parsed but success not false"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
        }
    } `
    -ExpectedOutput "Valid JSON with success=false" `
    -ShouldFail $true

# Test: JSON error type field in errors.list[]
Test-Command -Name "JSON Error Type Field" -Description "Verify JSON error contains type field in errors.list" `
    -Command { 
        $jsonOutput = Invoke-TpcesimExplicit -S $Server -d master -E -n 1 -r 1 -json 2>&1
        try {
            $parsed = $jsonOutput | ConvertFrom-Json
            if ($parsed.errors -and $parsed.errors.list -and $parsed.errors.list[0].type) {
                Write-Output "Valid JSON with error type field"
            } else {
                Write-Output "JSON missing error type field"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
        }
    } `
    -ExpectedOutput "Valid JSON with error type field" `
    -ShouldFail $true

# Test: JSON error errors block structure
Test-Command -Name "JSON Error Errors Block" -Description "Verify JSON error contains errors block with total and list" `
    -Command { 
        $jsonOutput = Invoke-TpcesimExplicit -S $Server -d master -E -n 1 -r 1 -json 2>&1
        try {
            $parsed = $jsonOutput | ConvertFrom-Json
            if ($parsed.errors -and $parsed.errors.total -ge 0 -and $parsed.errors.list -is [array]) {
                Write-Output "Valid JSON with errors block"
            } else {
                Write-Output "JSON missing errors block structure"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
        }
    } `
    -ExpectedOutput "Valid JSON with errors block" `
    -ShouldFail $true

# ============================================================
# SECTION 5C: FILE OUTPUT TESTS (-o option)
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "FILE OUTPUT TESTS (-o option)" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan
}

# Test: File output basic
$testOutputFile = "test-output-full.txt"
if (Test-Path $testOutputFile) { Remove-Item $testOutputFile -Force }
Test-Command -Name "File Output (-o)" -Description "Verify -o redirects output to file" `
    -Command { 
        Invoke-Tpcesim -n 1 -r 5 -o $testOutputFile
        $fileExists = Test-Path $testOutputFile
        if ($fileExists) {
            $content = Get-Content $testOutputFile -Raw
            if ($content -match "TPC-E-inspired Workload Results") {
                Write-Output "File output verified"
            } else {
                Write-Output "File content missing expected results"
            }
        } else {
            Write-Output "Output file not created"
        }
    } `
    -ExpectedOutput "File output verified"
if (Test-Path $testOutputFile) { Remove-Item $testOutputFile -Force }

# Test: File output with JSON
$testJsonFile = "test-output-full.json"
if (Test-Path $testJsonFile) { Remove-Item $testJsonFile -Force }
Test-Command -Name "JSON File Output (-o -json)" -Description "Verify -o with -json writes JSON to file" `
    -Command { 
        Invoke-Tpcesim -n 1 -r 5 -json -o $testJsonFile
        $fileExists = Test-Path $testJsonFile
        if ($fileExists) {
            $content = Get-Content $testJsonFile -Raw
            $parsed = ConvertFrom-WorkloadJson $content
            if ($parsed.success -eq $true) {
                Write-Output "JSON file output verified"
            } else {
                Write-Output "JSON content missing expected fields"
            }
        } else {
            Write-Output "Output file not created"
        }
    } `
    -ExpectedOutput "JSON file output verified"
if (Test-Path $testJsonFile) { Remove-Item $testJsonFile -Force }

# Test: File output with verbose
$testVerboseFile = "test-output-verbose.txt"
if (Test-Path $testVerboseFile) { Remove-Item $testVerboseFile -Force }
Test-Command -Name "Verbose File Output (-o -v)" -Description "Verify -o with -v writes verbose output to file" `
    -Command { 
        Invoke-Tpcesim -n 1 -r 5 -v -o $testVerboseFile
        $fileExists = Test-Path $testVerboseFile
        if ($fileExists) {
            $content = Get-Content $testVerboseFile -Raw
            if ($content -match "Command:" -and $content -match "\[PHASE") {
                Write-Output "Verbose file output verified"
            } else {
                Write-Output "Verbose content missing expected output"
            }
        } else {
            Write-Output "Output file not created"
        }
    } `
    -ExpectedOutput "Verbose file output verified"
if (Test-Path $testVerboseFile) { Remove-Item $testVerboseFile -Force }

# Test: File output console message
Test-Command -Name "File Output Console Message" -Description "Verify console shows redirect and completion messages" `
    -Command { 
        $testFile = "test-console-message.txt"
        if (Test-Path $testFile) { Remove-Item $testFile -Force }
        $output = Invoke-Tpcesim -n 1 -r 5 -o $testFile 2>&1
        if (Test-Path $testFile) { Remove-Item $testFile -Force }
        $output
    } `
    -ExpectedOutput "Output redirected to:|Execution complete"

# Test: File output error handling
Test-Command -Name "File Output Invalid Path" -Description "Verify error when output path is invalid" `
    -Command { Invoke-Tpcesim -n 1 -r 1 -o "?:\invalid\file.txt" } `
    -ExpectedOutput "Cannot open output file" `
    -ShouldFail $true

# ============================================================
# SECTION 6: PARAMETER FORMAT TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "PARAMETER FORMAT TESTS" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan
}

# Test: Concatenated parameters (no space)
Test-Command -Name "Concatenated Parameters" -Description "Support parameters without spaces (-n2 -r3)" `
    -Command { $cmdArgs = $BaseAuthArgs + @("-n2", "-r3", "-s$Customers"); & $exe $cmdArgs }.GetNewClosure() `
    -ExpectedOutput "Total Runtime:"

# Test: Mixed parameter formats
Test-Command -Name "Mixed Parameter Formats" -Description "Mix space-separated and concatenated parameters" `
    -Command { $cmdArgs = $BaseAuthArgs + @("-n", "1", "-r5", "-s", "$Customers"); & $exe $cmdArgs }.GetNewClosure() `
    -ExpectedOutput "Total Runtime:"

# Test: Long form parameters (if supported)
Test-Command -Name "Long Parameter Names" -Description "Use long-form parameter names" `
    -Command { Invoke-Tpcesim -n 1 -r 3 --admin-txns } `
    -ExpectedOutput "Total Runtime:"

# ============================================================
# SECTION 7: PARAMETER VALIDATION TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "PARAMETER VALIDATION TESTS" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan
}

# Test: Invalid thread count (text)
Test-Command -Name "Invalid Thread Count (text)" -Description "Reject non-numeric thread count" `
    -Command { Invoke-Tpcesim -n invalid -r 1 } `
    -ExpectedError "Invalid.*thread" `
    -ShouldFail $true

# Test: Thread count zero
Test-Command -Name "Thread Count Zero" -Description "Reject thread count of 0" `
    -Command { Invoke-Tpcesim -n 0 -r 1 } `
    -ExpectedError "between 1 and" `
    -ShouldFail $true

# Test: Thread count negative
Test-Command -Name "Thread Count Negative" -Description "Reject negative thread count" `
    -Command { Invoke-Tpcesim -n -5 -r 1 } `
    -ExpectedError "Invalid|between 1 and" `
    -ShouldFail $true

# Test: Invalid iteration count
Test-Command -Name "Invalid Iterations (text)" -Description "Reject non-numeric iteration count" `
    -Command { Invoke-Tpcesim -n 1 -r invalid } `
    -ExpectedError "Invalid.*iteration" `
    -ShouldFail $true

# Test: Iteration count zero
Test-Command -Name "Iteration Count Zero" -Description "Reject iteration count of 0" `
    -Command { Invoke-Tpcesim -n 1 -r 0 } `
    -ExpectedError "greater than 0|between" `
    -ShouldFail $true

# Test: Scale factor too small
Test-Command -Name "Scale Factor Too Small" -Description "Reject customer count below 1000" `
    -Command { Invoke-Tpcesim -n 1 -r 1 -s 100 } `
    -ExpectedError "between 1000 and 50000" `
    -ShouldFail $true

# Test: Scale factor too large
Test-Command -Name "Scale Factor Too Large" -Description "Reject scale factor above 50000" `
    -Command { Invoke-Tpcesim -n 1 -r 1 -s 60000 } `
    -ExpectedError "between 1000 and 50000" `
    -ShouldFail $true

# Test: Invalid scale factor (text)
Test-Command -Name "Invalid Scale Factor (text)" -Description "Reject non-numeric scale factor" `
    -Command { Invoke-Tpcesim -n 1 -r 1 -s abc } `
    -ExpectedError "Invalid.*Customer count" `
    -ShouldFail $true

# Test: Missing required parameters
Test-Command -Name "Missing Connection Info" -Description "Reject when no connection info provided" `
    -Command { & $exe -n 1 -r 1 } `
    -ExpectedError "Connection string is required|Server is required" `
    -ShouldFail $true

# ============================================================
# SECTION 8: CONNECTION TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "CONNECTION TESTS" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan
}

# Test: Invalid server name
Test-Command -Name "Invalid Server Name" -Description "Reject connection to non-existent server" `
    -Command { Invoke-TpcesimExplicit -S "nonexistent.server.invalid" -d $Database -E -n 1 -r 1 -l 2 } `
    -ExpectedError "Connection failed|FAILED|login timeout|TCP Provider" `
    -ShouldFail $true

# Test: Invalid database name
Test-Command -Name "Invalid Database Name" -Description "Reject connection to non-existent database" `
    -Command { Invoke-TpcesimExplicit -S $Server -d "nonexistent_db_12345" -E -n 1 -r 1 -l 5 } `
    -ExpectedError "Cannot open database|database.*not found|Login failed" `
    -ShouldFail $true

# Test: Connection string mode (skip for Azure/token)
if (-not $UseToken -and -not $IsAzure -and -not $stopExecution) {
    $TestConnectionString = "Driver={ODBC Driver 18 for SQL Server};Server=$Server;Database=$Database;Trusted_Connection=yes;TrustServerCertificate=yes;"
    Test-Command -Name "Connection String Mode" -Description "Execute using full connection string" `
        -Command { Invoke-TpcesimExplicit -c $TestConnectionString -n 1 -r 3 }.GetNewClosure() `
        -ExpectedOutput "Total Runtime:"
} elseif (-not $stopExecution) {
    Skip-Test -Name "Connection String Mode" -Reason "Connection string mode with token/Azure requires special handling"
}

# Test: Login timeout
Test-Command -Name "Login Timeout (-l)" -Description "Verify login timeout parameter works" `
    -Command { Invoke-TpcesimExplicit -S "10.255.255.1" -d $Database -E -n 1 -r 1 -l 2 } `
    -ExpectedError "timeout|Connection failed|FAILED" `
    -ShouldFail $true

# ============================================================
# SECTION 9: DATABASE VALIDATION TESTS
# ============================================================
if (-not $SkipDbValidation -and -not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "DATABASE VALIDATION TESTS" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan

    # Test: Missing database options (READ_COMMITTED_SNAPSHOT/SNAPSHOT)
    Write-TestOutput "TEST: Database Validation - Missing Options" -ForegroundColor Yellow
    Write-TestOutput "  Description: Detect missing READ_COMMITTED_SNAPSHOT/SNAPSHOT isolation" -ForegroundColor Gray
    $testDb1 = "tpce_fulltest_" + (Get-Random)
    try {
        sqlcmd -S $Server -E -Q "CREATE DATABASE [$testDb1]" 2>&1 | Out-Null
        $output1 = Invoke-TpcesimExplicit -S $Server -d $testDb1 -E -n 1 -r 1 2>&1 | Out-String
        $exitCode1 = $LASTEXITCODE
        sqlcmd -S $Server -E -Q "DROP DATABASE [$testDb1]" 2>&1 | Out-Null
        
        if ($exitCode1 -ne 0 -and $output1 -match "VALIDATION FAILED") {
            Write-TestOutput "  PASSED" -ForegroundColor Green
            $script:testsPassed++
            $script:testResults += @{ Name = "Database Validation - Missing Options"; Passed = $true; FailReason = "" }
        } else {
            Write-TestOutput "  FAILED: Expected validation failure" -ForegroundColor Red
            $script:testsFailed++
            $script:testResults += @{ Name = "Database Validation - Missing Options"; Passed = $false; FailReason = "Expected validation failure" }
        }
    } catch {
        Write-TestOutput "  FAILED: Exception - $_" -ForegroundColor Red
        $script:testsFailed++
        $script:testResults += @{ Name = "Database Validation - Missing Options"; Passed = $false; FailReason = $_.Exception.Message }
    }
    Write-TestOutput ""

    # Test: Missing tables and procedures
    Write-TestOutput "TEST: Database Validation - Missing Schema" -ForegroundColor Yellow
    Write-TestOutput "  Description: Detect missing tables and stored procedures" -ForegroundColor Gray
    $testDb2 = "tpce_fulltest_" + (Get-Random)
    try {
        sqlcmd -S $Server -E -Q "CREATE DATABASE [$testDb2]; ALTER DATABASE [$testDb2] SET READ_COMMITTED_SNAPSHOT ON; ALTER DATABASE [$testDb2] SET ALLOW_SNAPSHOT_ISOLATION ON;" 2>&1 | Out-Null
        $output2 = Invoke-TpcesimExplicit -S $Server -d $testDb2 -E -n 1 -r 1 2>&1 | Out-String
        $exitCode2 = $LASTEXITCODE
        sqlcmd -S $Server -E -Q "DROP DATABASE [$testDb2]" 2>&1 | Out-Null
        
        if ($exitCode2 -ne 0 -and $output2 -match "Required table missing|Required stored procedure missing") {
            Write-TestOutput "  PASSED" -ForegroundColor Green
            $script:testsPassed++
            $script:testResults += @{ Name = "Database Validation - Missing Schema"; Passed = $true; FailReason = "" }
        } else {
            Write-TestOutput "  FAILED: Expected validation failure with missing schema" -ForegroundColor Red
            $script:testsFailed++
            $script:testResults += @{ Name = "Database Validation - Missing Schema"; Passed = $false; FailReason = "Expected validation failure" }
        }
    } catch {
        Write-TestOutput "  FAILED: Exception - $_" -ForegroundColor Red
        $script:testsFailed++
        $script:testResults += @{ Name = "Database Validation - Missing Schema"; Passed = $false; FailReason = $_.Exception.Message }
    }
    Write-TestOutput ""

} elseif (-not $stopExecution) {
    Skip-Test -Name "Database Validation - Missing Options" -Reason "-SkipDbValidation specified or Azure SQL Database"
    Skip-Test -Name "Database Validation - Missing Schema" -Reason "-SkipDbValidation specified or Azure SQL Database"
}

# ============================================================
# SECTION 10: STRESS TESTS
# ============================================================
if (-not $SkipStress -and -not $stopExecution) {
    Write-TestOutput "========================================" -ForegroundColor Cyan
    Write-TestOutput "STRESS TESTS" -ForegroundColor Cyan
    Write-TestOutput "========================================`n" -ForegroundColor Cyan

    # Test: High iteration count
    $highIter = [int](500 * $iterMultiplier)
    Test-Command -Name "High Iterations ($highIter)" -Description "Sustained workload with high iteration count" `
        -Command { Invoke-Tpcesim -n 4 -r $highIter } `
        -ExpectedOutput "Total Runtime:"

    # Test: Selected dataset with high concurrency
    $stressIter = [int](100 * $iterMultiplier)
    Test-Command -Name "Dataset + High Concurrency" -Description "Selected $Customers-customer dataset with 16 threads" `
        -Command { Invoke-Tpcesim -n 16 -r $stressIter } `
        -ExpectedOutput "Total Runtime:"

    # Test: Maximum practical concurrency
    $maxIter = [int](300 * $iterMultiplier)
    Test-Command -Name "Max Concurrency (32 threads, $maxIter iter)" -Description "Push transaction management to limits" `
        -Command { Invoke-Tpcesim -n 32 -r $maxIter } `
        -ExpectedOutput "Total Runtime:"

} elseif (-not $stopExecution) {
    Skip-Test -Name "High Iterations" -Reason "-SkipStress specified"
    Skip-Test -Name "Dataset + High Concurrency" -Reason "-SkipStress specified"
    Skip-Test -Name "Max Concurrency" -Reason "-SkipStress specified"
}

# ============================================================
# RESULTS SUMMARY
# ============================================================

$endTime = Get-Date
$duration = $endTime - $startTime
$totalTests = $testsPassed + $testsFailed + $testsSkipped

Write-TestOutput "`n========================================" -ForegroundColor Cyan
Write-TestOutput "FULL TEST SUITE RESULTS" -ForegroundColor Cyan
Write-TestOutput "========================================" -ForegroundColor Cyan
Write-TestOutput "Passed : $testsPassed" -ForegroundColor Green
Write-TestOutput "Failed : $testsFailed" -ForegroundColor $(if ($testsFailed -eq 0) { "Green" } else { "Red" })
Write-TestOutput "Skipped: $testsSkipped" -ForegroundColor Yellow
Write-TestOutput "Total  : $totalTests" -ForegroundColor White
Write-TestOutput "Duration: $([math]::Round($duration.TotalSeconds, 2)) seconds" -ForegroundColor White
Write-TestOutput "========================================`n" -ForegroundColor Cyan

if ($OutputFile) {
    Write-TestOutput "Results saved to: $OutputFile" -ForegroundColor Cyan
    
    # Write detailed results to file
    Add-Content -Path $OutputFile -Value "`n========================================`nDETAILED RESULTS`n========================================"
    foreach ($result in $testResults) {
        $status = if ($result.Passed -eq $null) { "SKIPPED" } elseif ($result.Passed) { "PASSED" } else { "FAILED" }
        Add-Content -Path $OutputFile -Value "[$status] $($result.Name)"
        if ($result.FailReason) {
            Add-Content -Path $OutputFile -Value "  Reason: $($result.FailReason)"
        }
    }
    
    # Summary at end of file
    Add-Content -Path $OutputFile -Value "`n========================================`nSUMMARY`n========================================"
    Add-Content -Path $OutputFile -Value "Passed: $testsPassed"
    Add-Content -Path $OutputFile -Value "Failed: $testsFailed"
    Add-Content -Path $OutputFile -Value "Skipped: $testsSkipped"
    Add-Content -Path $OutputFile -Value "Total: $totalTests"
    Add-Content -Path $OutputFile -Value "Duration: $([math]::Round($duration.TotalSeconds, 2)) seconds"
}

# Restore original directory
Pop-Location

if ($testsFailed -eq 0) {
    Write-TestOutput "ALL TESTS PASSED! Full regression verified." -ForegroundColor Green
    exit 0
} else {
    Write-TestOutput "SOME TESTS FAILED! Check output above." -ForegroundColor Red
    exit 1
}

#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Smoke test suite for tpcesim - Quick validation of core functionality.
    For comprehensive testing, use full-test-suite.ps1 instead.

.DESCRIPTION
    This script performs essential validation tests (~26 tests) for quick verification.
    Tests cover basic connection, TPC-E workload execution, multi-threaded operations,
    authentication modes, JSON output, file output, and key parameters.
    Expected duration: 10-30 seconds depending on options.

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

.EXAMPLE
    .\smoke-test.ps1 -Server localhost -Database tpce_1000
    Run all tests against localhost with Windows Authentication

.EXAMPLE
    .\smoke-test.ps1 -Server "myserver.database.windows.net" -Database "tpce"
    Run tests against Azure SQL Database (auto-detects Azure and uses Entra auth)

.EXAMPLE
    $token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
    .\smoke-test.ps1 -Server "myserver.database.windows.net" -Database "tpce" -UseToken $token
    Run tests against Azure SQL Database using access token (automated, non-interactive)

.EXAMPLE
    .\smoke-test.ps1 -Server localhost -Database tpce_1000 -StopOnError -OutputFile "results.txt"
    Run tests, stop on first failure, save results to file

.EXAMPLE
    .\smoke-test.ps1 -Server localhost -Database tpce_1000 -Verbose 2
    Run tests with detailed output showing full command output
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
    [int]$Verbose = 0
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
    Set-Content -Path $OutputFile -Value "TPCESIM SMOKE TEST RESULTS - $timestamp`n"
}

Write-TestOutput "`n========================================" -ForegroundColor Cyan
Write-TestOutput "TPCESIM SMOKE TEST - Quick Validation" -ForegroundColor Cyan
Write-TestOutput "========================================" -ForegroundColor Cyan
Write-TestOutput "Server  : $Server" -ForegroundColor White
Write-TestOutput "Database: $Database" -ForegroundColor White
Write-TestOutput "Auth    : $AuthMethod" -ForegroundColor White
if ($IsAzure) {
    Write-TestOutput "Environment: Azure SQL Database" -ForegroundColor Cyan
} else {
    Write-TestOutput "Environment: SQL Server (on-premises or local)" -ForegroundColor Cyan
}
Write-TestOutput "Test Set: Essential core functionality (~26 tests)" -ForegroundColor White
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
# BASIC FUNCTIONALITY TESTS
# ============================================================
Write-TestOutput "--- BASIC FUNCTIONALITY ---" -ForegroundColor Cyan

# Test 1: Help output
Test-Command -Name "Help Display" -Description "Verify help text is shown" `
    -Command { & $exe -h } `
    -ExpectedOutput "TPC-E SQL Workload Simulator"

# Test 2: Usage without args
Test-Command -Name "No Arguments" -Description "Run without arguments shows usage" `
    -Command { & $exe } `
    -ExpectedOutput "Usage:" `
    -ShouldFail $true

# Test 3: Basic TPC-E workload
Test-Command -Name "Basic TPC-E Workload" -Description "Execute basic TPC-E workload with 1 thread, 5 iterations" `
    -Command { Invoke-Tpcesim -n 1 -r 5 } `
    -ExpectedOutput "Total Runtime:"

# Test 4: Default server only when localhost was explicitly selected.
if ($Server -eq 'localhost' -and -not $stopExecution) {
    Test-Command -Name "Default Server (localhost)" -Description "Run with -E and -d without -S defaults to localhost" `
        -Command { Invoke-TpcesimExplicit -E -d $Database -n 1 -r 3 } `
        -ExpectedOutput "Total Runtime:"
} elseif (-not $stopExecution) {
    Skip-Test -Name "Default Server (localhost)" -Reason "Selected target is not localhost"
}

# ============================================================
# MULTI-THREADED TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "--- MULTI-THREADED TESTS ---" -ForegroundColor Cyan
}

# Test 5: 2 threads
Test-Command -Name "Multi-threaded (2 threads)" -Description "Run with 2 threads and 5 iterations" `
    -Command { Invoke-Tpcesim -n 2 -r 5 } `
    -ExpectedOutput "Threads: 2"

# Test 6: 4 threads
Test-Command -Name "Multi-threaded (4 threads)" -Description "Run with 4 threads and 10 iterations" `
    -Command { Invoke-Tpcesim -n 4 -r 10 } `
    -ExpectedOutput "Threads: 4"

# Test 7: 8 threads with higher iterations
Test-Command -Name "Multi-threaded (8 threads)" -Description "Run with 8 threads and 25 iterations" `
    -Command { Invoke-Tpcesim -n 8 -r 25 } `
    -ExpectedOutput "Threads: 8"

# Test 8: 16 threads stress
Test-Command -Name "Multi-threaded (16 threads)" -Description "Run with 16 threads and 50 iterations for concurrency stress" `
    -Command { Invoke-Tpcesim -n 16 -r 50 } `
    -ExpectedOutput "Threads: 16"

# ============================================================
# JSON OUTPUT TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "--- JSON OUTPUT TESTS ---" -ForegroundColor Cyan
}

# Test: JSON output is valid JSON
Test-Command -Name "JSON Output Valid" -Description "Verify JSON output is parseable JSON" `
    -Command { 
        $jsonOutput = Invoke-Tpcesim -n 1 -r 5 -json
        try {
            $parsed = ConvertFrom-WorkloadJson $jsonOutput
            if ($parsed.success -eq $true -and $parsed.tpsE -ge 0) {
                Write-Output "Valid JSON with success=true"
            } else {
                Write-Output "JSON parsed but missing expected fields"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
            Write-Output "Raw output: $jsonOutput"
        }
    } `
    -ExpectedOutput "Valid JSON with success=true"

# Test: JSON with verbose adds connection_operations
Test-Command -Name "JSON Verbose Output" -Description "Verify JSON verbose mode adds connection operations" `
    -Command { 
        $jsonOutput = Invoke-Tpcesim -n 1 -r 5 -json -v
        try {
            $parsed = ConvertFrom-WorkloadJson $jsonOutput
            if ($parsed.connection_operations) {
                Write-Output "Valid JSON with connection_operations"
            } else {
                Write-Output "JSON parsed but missing connection_operations"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
        }
    } `
    -ExpectedOutput "Valid JSON with connection_operations"

# Test: JSON error output (validation failure) is valid JSON
Test-Command -Name "JSON Error Output Valid" -Description "Verify JSON error output is parseable JSON with success=false" `
    -Command { 
        $jsonOutput = Invoke-TpcesimExplicit -S $Server -d master -E -n 1 -r 1 -json 2>&1
        try {
            $parsed = $jsonOutput | ConvertFrom-Json
            if ($parsed.success -eq $false -and $parsed.errors -and $parsed.errors.total -ge 0) {
                Write-Output "Valid JSON with success=false and errors block"
            } else {
                Write-Output "JSON parsed but missing expected error fields"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
            Write-Output "Raw output: $jsonOutput"
        }
    } `
    -ExpectedOutput "Valid JSON with success=false and errors block" `
    -ShouldFail $true

# ============================================================
# FILE OUTPUT TESTS (-o option)
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "--- FILE OUTPUT TESTS ---" -ForegroundColor Cyan
}

# Test: File output basic
$testOutputFile = "test-output-smoke.txt"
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
$testJsonFile = "test-output-smoke.json"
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

# ============================================================
# PARAMETER TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "--- PARAMETER TESTS ---" -ForegroundColor Cyan
}

# Test 9: Explicit customer count must match the selected fixture.
Test-Command -Name "Dataset Customer Count" -Description "Run with selected dataset customer count $Customers" `
    -Command { Invoke-Tpcesim -n 1 -r 2 -s $Customers } `
    -ExpectedOutput "Scale Factor: $Customers"

# Test 10: Verbose mode
Test-Command -Name "Verbose Output" -Description "Verify verbose mode shows progress updates" `
    -Command { Invoke-Tpcesim -n 1 -r 5 -v 1 } `
    -ExpectedOutput "\[PHASE"

# Test 11: Think time
Test-Command -Name "Think Time" -Description "Run with 10ms think time between operations" `
    -Command { Invoke-Tpcesim -n 1 -r 2 -w 10 } `
    -ExpectedOutput "Think time: 10"

# Test 12: TPC-E think times
Test-Command -Name "TPC-E Think Times" -Description "Run with approximate per-transaction think times" `
    -Command { Invoke-Tpcesim -n 1 -r 2 --tpce-think-times } `
    -ExpectedOutput "Think times: TPC-E per-transaction"

# Test 13: Administrative transactions
Test-Command -Name "Admin Transactions" -Description "Run with administrative transactions enabled" `
    -Command { Invoke-Tpcesim -n 1 -r 2 --admin-txns } `
    -ExpectedOutput "Administrative transactions enabled|Administrative Transactions: Enabled"

# Test 14: Concatenated parameters
Test-Command -Name "Concatenated Parameters" -Description "Support parameters without spaces (-n2 -r3)" `
    -Command { $cmdArgs = $BaseAuthArgs + @("-n2", "-r3", "-s$Customers"); & $exe $cmdArgs }.GetNewClosure() `
    -ExpectedOutput "Total Runtime:"

# ============================================================
# PARAMETER VALIDATION TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "--- PARAMETER VALIDATION ---" -ForegroundColor Cyan
}

# Test 15: Invalid thread count
Test-Command -Name "Invalid Thread Count" -Description "Reject invalid thread count" `
    -Command { Invoke-Tpcesim -n invalid -r 1 } `
    -ExpectedError "Invalid.*thread" `
    -ShouldFail $true

# Test 16: Thread count zero
Test-Command -Name "Thread Count Zero" -Description "Reject thread count of 0" `
    -Command { Invoke-Tpcesim -n 0 -r 1 } `
    -ExpectedError "between 1 and" `
    -ShouldFail $true

# Test 17: Invalid scale factor (too small)
Test-Command -Name "Scale Factor Too Small" -Description "Reject customer count below 1000" `
    -Command { Invoke-Tpcesim -n 1 -r 1 -s 100 } `
    -ExpectedError "between 1000 and 50000" `
    -ShouldFail $true

# ============================================================
# CONNECTION TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "--- CONNECTION TESTS ---" -ForegroundColor Cyan
}

# Test 18: Invalid server name (use short login timeout for faster failure)
Test-Command -Name "Invalid Server" -Description "Reject connection to non-existent server (with -l 2 timeout)" `
    -Command { Invoke-TpcesimExplicit -S "nonexistent.server.invalid" -d $Database -E -n 1 -r 1 -l 2 } `
    -ExpectedError "Connection failed|FAILED|login timeout|TCP Provider|server was not found" `
    -ShouldFail $true

# Test 19: Connection string mode (skip if using token - requires token in connection string)
if (-not $UseToken -and -not $IsAzure -and -not $stopExecution) {
    $TestConnectionString = "Driver={ODBC Driver 18 for SQL Server};Server=$Server;Database=$Database;Trusted_Connection=yes;TrustServerCertificate=yes;"
    Test-Command -Name "Connection String Mode" -Description "Execute using full connection string" `
        -Command { Invoke-TpcesimExplicit -c $TestConnectionString -n 1 -r 2 }.GetNewClosure() `
        -ExpectedOutput "Total Runtime:"
} elseif (-not $stopExecution) {
    Skip-Test -Name "Connection String Mode" -Reason "Connection string mode with token/Azure requires special handling"
}

# Test 20: Random mixed sample; deterministic transaction coverage belongs in unit tests.
Test-Command -Name "Mixed EGen Workload Sample" -Description "Run 100 iterations without assuming every transaction type is selected" `
    -Command { Invoke-Tpcesim -n 2 -r 100 } `
    -ExpectedOutput "Total Runtime:"

# Test 21: Administrative mode sample, not exhaustive type coverage.
Test-Command -Name "Mixed EGen Workload Sample + Admin" -Description "Run 100 iterations with administrative mode enabled; no all-types guarantee" `
    -Command { Invoke-Tpcesim -n 2 -r 100 --admin-txns } `
    -ExpectedOutput "Total Runtime:"

# ============================================================
# ERROR HANDLING REGRESSION TESTS
# ============================================================
if (-not $stopExecution) {
    Write-TestOutput "--- ERROR HANDLING REGRESSION TESTS ---" -ForegroundColor Cyan
}

# Test 22: Chained error messages captured (regression test for multi-record diagnostic capture)
# Connection failures typically produce multiple chained diagnostic records
if (-not $stopExecution) {
    Write-TestOutput "Testing: Chained error messages captured (multiple diagnostic records)" -NoNewline
    $output = Invoke-TpcesimExplicit -S "InvalidServerXYZ123" -d "tempdb" -E -n 1 -r 1 -l 1 2>&1 | Out-String
    $testExitCode = $LASTEXITCODE
    # Connection errors produce multiple diagnostic records, each on its own line
    # We expect multiple SQLSTATE errors (e.g., 08001, HYT00) on separate lines
    $errorLineCount = ([regex]::Matches($output, "\d{5}:")).Count
    $hasChainedErrors = $errorLineCount -ge 2
    if ($testExitCode -ne 0 -and $hasChainedErrors) {
        Write-TestOutput "  PASSED" -ForegroundColor Green
        $script:testsPassed++
        $script:testResults += @{ Name = "Chained error messages"; Passed = $true }
    } else {
        Write-TestOutput "  FAILED" -ForegroundColor Red
        if (-not $hasChainedErrors) { Write-TestOutput "    Expected multiple SQLSTATE errors on separate lines (found $errorLineCount)" -ForegroundColor Gray }
        $script:testsFailed++
        $script:testResults += @{ Name = "Chained error messages"; Passed = $false; FailReason = "Expected multiple SQLSTATE errors" }
    }
}

# ============================================================
# RESULTS SUMMARY
# ============================================================

$endTime = Get-Date
$duration = $endTime - $startTime
$totalTests = $testsPassed + $testsFailed + $testsSkipped

Write-TestOutput "`n========================================" -ForegroundColor Cyan
Write-TestOutput "SMOKE TEST RESULTS" -ForegroundColor Cyan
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
}

# Restore original directory
Pop-Location

if ($testsFailed -eq 0) {
    Write-TestOutput "ALL TESTS PASSED! Core functionality verified." -ForegroundColor Green
    Write-TestOutput "Run full-test-suite.ps1 for comprehensive validation." -ForegroundColor Cyan
    exit 0
} else {
    Write-TestOutput "SOME TESTS FAILED! Check output above." -ForegroundColor Red
    exit 1
}

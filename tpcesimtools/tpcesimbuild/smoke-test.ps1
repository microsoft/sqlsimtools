#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Essential offline CLI checks plus an optional real EGen database build.
    For comprehensive testing, use full-test-suite.ps1 instead.

.DESCRIPTION
    This script performs essential validation tests covering:
    - Help display and basic parameter handling
    - Script generation (-generate-script)
    - File output (-o)
    - JSON output (-json) with validation
    - Basic scale factor and thread validation
    - Input validation (security)
    Offline checks are quick; real EGen generation can take substantial time and disk space.

.PARAMETER Server
    Explicit dedicated test SQL Server instance; required unless -SkipDbOperations.
    Automatically detects Azure SQL Database if name contains 'database.windows.net'

.PARAMETER Database
    Optional fixture-name prefix; never an existing database to overwrite.

.PARAMETER EGenInput
    Official EGen flat_in directory (default: TPC_EGEN_INPUT).

.PARAMETER EGenScale
    EGen customers per tpsE (default: 500).

.PARAMETER EGenDays
    Eight-hour days of initial trades (default: 300). Live generation can take substantial time/disk.

.PARAMETER SkipDbOperations
    Run offline CLI/script tests only, without database operations or connection probes.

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
    .\smoke-test.ps1 -SkipBuild -SkipDbOperations
    Run offline smoke tests without a live SQL target

.EXAMPLE
    .\smoke-test.ps1 -SkipBuild -Server dedicated-test-host -EGenInput C:\EGen\flat_in
    Build and remove a uniquely named disposable fixture using Windows Authentication

.EXAMPLE
    .\smoke-test.ps1 -Server "myserver.database.windows.net" -Database "tpce"
    Run CLI tests only; this suite cannot create disposable Azure SQL databases

.EXAMPLE
    $token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
    .\smoke-test.ps1 -Server "myserver.database.windows.net" -Database "tpce" -UseToken $token
    Run CLI tests only; access-token authentication cannot create disposable databases
#>

param(
    [string]$Server = "",
    [string]$Database = "",
    [string]$EGenInput = $env:TPC_EGEN_INPUT,
    [ValidateRange(1, 1000000)][int]$EGenScale = 500,
    [ValidateRange(1, 3650)][int]$EGenDays = 300,
    [string]$UseToken = "",
    [switch]$SkipBuild,
    [switch]$StopOnError,
    [switch]$SkipDbOperations,
    [string]$OutputFile = "",
    [int]$Verbose = 0
)

$ErrorActionPreference = "Continue"

if (-not $SkipDbOperations -and [string]::IsNullOrWhiteSpace($Server)) {
    throw "Live tests require an explicit -Server naming a dedicated disposable test instance, or -SkipDbOperations."
}
if ($Database -and ($Database -notmatch '^[A-Za-z][A-Za-z0-9_]{0,47}$' -or
    $Database -in @('master', 'model', 'msdb', 'tempdb'))) {
    throw "-Database must be a non-system fixture prefix of at most 48 letters, digits or underscores."
}
if ([string]::IsNullOrWhiteSpace($Server)) { $Server = 'offline.invalid' }
if ($Server -match '[;{}]') { throw "Invalid -Server." }
if ($Server -match 'database\.windows\.net|fabric\.microsoft\.com' -or $UseToken) {
    $SkipDbOperations = $true
}
if (-not $SkipDbOperations -and (-not $EGenInput -or -not (Test-Path -LiteralPath $EGenInput -PathType Container))) {
    throw "Live tests require -EGenInput <official-flat_in> or TPC_EGEN_INPUT."
}
if ($EGenInput -and (Test-Path -LiteralPath $EGenInput -PathType Container)) {
    $EGenInput = (Resolve-Path -LiteralPath $EGenInput).Path
}
if (-not $SkipDbOperations -and -not (Get-Command sqlcmd -ErrorAction SilentlyContinue)) {
    throw "Live fixture cleanup requires sqlcmd and Windows CREATE/ALTER/DROP DATABASE permissions."
}
$script:EGenArgs = @('-egen-input', $EGenInput, '-egen-scale', "$EGenScale", '-egen-days', "$EGenDays")
$script:fixturePrefix = if ($Database) { $Database } else { 'TPCESIM_SMOKE' }
$Database = $script:fixturePrefix
$script:ownedFixtures = @{}

# Ensure we're in the script directory for relative paths (sql/ folder)
Push-Location $PSScriptRoot

$script:testsPassed = 0
$script:testsFailed = 0
$script:testsSkipped = 0
$startTime = Get-Date
$script:testResults = @()
$script:stopExecution = $false

$exe = ".\build\Release\tpcesimbuild.exe"

function New-FixtureName {
    "$($script:fixturePrefix)_$([guid]::NewGuid().ToString('N'))"
}

function Invoke-FixtureBuild {
    param([string]$Name, [string[]]$BuildArguments = @())
    $result = & $exe -S $Server -E -d $Name @script:EGenArgs @BuildArguments
    $code = $LASTEXITCODE
    if ($code -eq 0) {
        $script:ownedFixtures[$Name] = $true
    } else {
        Write-Warning "Build failed for $Name; ownership is unproven, so the suite will not drop it."
    }
    $global:LASTEXITCODE = $code
    $result
}

function Remove-OwnedFixtures {
    foreach ($name in @($script:ownedFixtures.Keys)) {
        $cleanup = & sqlcmd -S $Server -E -d master -b -Q "ALTER DATABASE [$name] SET SINGLE_USER WITH ROLLBACK IMMEDIATE; DROP DATABASE [$name];"
        if ($LASTEXITCODE -ne 0) {
            Write-TestOutput "FAILED: Could not remove owned fixture $name. $cleanup" -ForegroundColor Red
            $script:testsFailed++
        } else {
            $script:ownedFixtures.Remove($name)
        }
    }
}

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
    Set-Content -Path $OutputFile -Value "TPCESIMBUILD SMOKE TEST RESULTS - $timestamp`n"
}

Write-TestOutput "`n========================================" -ForegroundColor Cyan
Write-TestOutput "TPCESIMBUILD SMOKE TEST - Quick Validation" -ForegroundColor Cyan
Write-TestOutput "========================================" -ForegroundColor Cyan
Write-TestOutput "Server  : $Server" -ForegroundColor White
Write-TestOutput "Database: $Database" -ForegroundColor White
Write-TestOutput "Auth    : $AuthMethod" -ForegroundColor White
if ($SkipDbOperations) {
    Write-TestOutput "Mode    : Offline checks; database creation and connection probes disabled" -ForegroundColor Yellow
}
if ($IsAzure) {
    Write-TestOutput "Environment: Azure SQL Database" -ForegroundColor Cyan
} else {
    Write-TestOutput "Environment: SQL Server (on-premises or local)" -ForegroundColor Cyan
}
Write-TestOutput "Test Set: Essential core functionality (~22 tests)" -ForegroundColor White
if ($StopOnError) {
    Write-TestOutput "Mode    : Stop on first error" -ForegroundColor Yellow
}
if ($OutputFile) {
    Write-TestOutput "Output  : $OutputFile" -ForegroundColor White
}
Write-TestOutput "========================================`n" -ForegroundColor Cyan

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
    Write-TestOutput "Building tpcesimbuild..." -ForegroundColor Cyan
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

# Test 1: Help output with -h
Test-Command -Name "Help Display (-h)" -Description "Verify help text is shown with -h" `
    -Command { & $exe -h } `
    -ExpectedOutput "TPC-E Database Builder"

# Test 2: Help output with -?
Test-Command -Name "Help Display (-?)" -Description "Verify help text is shown with -?" `
    -Command { & $exe '-?' } `
    -ExpectedOutput "TPC-E Database Builder"

# Test 3: Help output with --help
Test-Command -Name "Help Display (--help)" -Description "Verify help text is shown with --help" `
    -Command { & $exe --help } `
    -ExpectedOutput "TPC-E Database Builder"

# ============================================================
# SCRIPT GENERATION TESTS
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- SCRIPT GENERATION TESTS ---" -ForegroundColor Cyan
}

# Cleanup test files first
Remove-Item "smoke_test_*.sql" -Force -ErrorAction SilentlyContinue

# Test 4: Basic script generation
Test-Command -Name "Script Generation (basic)" -Description "Generate database creation script" `
    -Command { & $exe -S $Server -E -generate-script smoke_test_basic.sql } `
    -ExpectedOutput "Script generated"

# Test 5: Script generation with scale factor
Test-Command -Name "Script Generation (scaled)" -Description "Generate script with scale factor 1000" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script smoke_test_scaled.sql } `
    -ExpectedOutput "1000 customers"

# Test 6: Verify script was created
if (-not $script:stopExecution) {
    $scriptExists = Test-Path "smoke_test_basic.sql"
    if ($scriptExists) {
        Write-TestOutput "TEST: Verify Script Created" -ForegroundColor Yellow
        Write-TestOutput "  PASSED" -ForegroundColor Green
        Write-TestOutput ""
        $script:testsPassed++
        $script:testResults += @{ Name = "Verify Script Created"; Passed = $true; ExitCode = 0; FailReason = "" }
    } else {
        Write-TestOutput "TEST: Verify Script Created" -ForegroundColor Yellow
        Write-TestOutput "  FAILED: Script file not found" -ForegroundColor Red
        Write-TestOutput ""
        $script:testsFailed++
        $script:testResults += @{ Name = "Verify Script Created"; Passed = $false; ExitCode = 1; FailReason = "Script not created" }
    }
}

# ============================================================
# SCALE FACTOR VALIDATION
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- SCALE FACTOR VALIDATION ---" -ForegroundColor Cyan
}

# Test 7: Minimum customer count (1000)
Test-Command -Name "Scale Factor 1000 (minimum)" -Description "Accept one EGen customer load unit" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script smoke_test_s1000_min.sql } `
    -ExpectedOutput "1000 customers"

# Test 8: Scale factor 1000
Test-Command -Name "Scale Factor 1000" -Description "Accept scale factor 1000" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script smoke_test_s1000.sql } `
    -ExpectedOutput "1000 customers"

# Test 9: Invalid scale factor (too small)
Test-Command -Name "Scale Factor Too Small (100)" -Description "Reject customer count below 1000" `
    -Command { & $exe -S $Server -E -s 100 } `
    -ExpectedError "must be between 1000" `
    -ShouldFail $true

# Test 10: Invalid scale factor (negative)
Test-Command -Name "Scale Factor Negative" -Description "Reject negative scale factor" `
    -Command { & $exe -S $Server -E -s -100 } `
    -ShouldFail $true

Test-Command -Name "Incomplete EGen Load Unit" -Description "Reject a customer count not divisible by 1000" `
    -Command { & $exe -S $Server -E -s 1500 -generate-script smoke_test_partial.sql } `
    -ExpectedError "multiple of 1000" -ShouldFail $true

Test-Command -Name "EGen Scale Zero" -Description "Reject zero customers per tpsE" `
    -Command { & $exe -S $Server -E -egen-scale 0 } `
    -ExpectedError "egen-scale" -ShouldFail $true

Test-Command -Name "EGen Days Zero" -Description "Reject zero initial trade days" `
    -Command { & $exe -S $Server -E -egen-days 0 } `
    -ExpectedError "egen-days" -ShouldFail $true

# ============================================================
# THREAD CONFIGURATION
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- THREAD CONFIGURATION ---" -ForegroundColor Cyan
}

# Test 11: Default threads
Test-Command -Name "Default Thread Count" -Description "Run with default single thread" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script smoke_test_t1.sql } `
    -ExpectedOutput "Script generated"

# Test 12: 4 threads
Test-Command -Name "Thread Count 4" -Description "Run with 4 threads" `
    -Command { & $exe -S $Server -E -s 1000 -n 4 -generate-script smoke_test_t4.sql } `
    -ExpectedOutput "Script generated"

# Test 13: Invalid thread count (0)
Test-Command -Name "Thread Count Zero" -Description "Reject thread count of 0" `
    -Command { & $exe -S $Server -E -n 0 } `
    -ExpectedError "Thread count" `
    -ShouldFail $true

# Test 14: Invalid thread count (too high)
Test-Command -Name "Thread Count Too High (2000)" -Description "Reject thread count > 1024" `
    -Command { & $exe -S $Server -E -n 2000 } `
    -ExpectedError "Thread count" `
    -ShouldFail $true

# ============================================================
# FILE OUTPUT TESTS
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- FILE OUTPUT TESTS ---" -ForegroundColor Cyan
}

# Test 15: File output (-o)
Test-Command -Name "File Output (-o)" -Description "Write output to file" `
    -Command { 
        & $exe -S $Server -E -s 1000 -generate-script smoke_test_o.sql -o smoke_test_output.txt
        if (Test-Path "smoke_test_output.txt") {
            $content = Get-Content "smoke_test_output.txt" -Raw
            if ($content -match "Script generated") {
                Write-Output "Output written to: smoke_test_output.txt"
                Write-Output "Script generated"
            }
        }
    } `
    -ExpectedOutput "Script generated"

# Test 16: File output invalid path
Test-Command -Name "File Output Invalid Path" -Description "Reject invalid output file path" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script smoke_test_badpath.sql -o "Z:\nonexistent\path\file.txt" } `
    -ExpectedError "Cannot open output file" `
    -ShouldFail $true

# ============================================================
# JSON OUTPUT TESTS
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- JSON OUTPUT TESTS ---" -ForegroundColor Cyan
}

# Test 17: JSON output flag accepted with script generation
Test-Command -Name "JSON Output Flag Accepted" -Description "Verify -json flag produces valid JSON with script generation" `
    -Command { 
        $output = & $exe -S $Server -E -s 1000 -generate-script smoke_test_json.sql -json 2>&1 | Out-String
        try {
            $parsed = $output | ConvertFrom-Json
            if ($parsed.success -eq $true) {
                Write-Output "Valid JSON with success=true"
            } else {
                Write-Output "JSON parsed but success is not true"
            }
        } catch {
            Write-Output "INVALID JSON: $($_.Exception.Message)"
        }
    } `
    -ExpectedOutput "Valid JSON with success=true"

# Test 18: JSON output validation (actual database build)
# Note: tpcesimbuild outputs progress text + JSON result at the end
# We extract the JSON portion and validate it
if (-not $SkipDbOperations) {
Test-Command -Name "JSON Output Valid" -Description "Verify JSON output during build is valid parseable JSON" `
    -Command { 
        $fixture = New-FixtureName
        $output = Invoke-FixtureBuild -Name $fixture -BuildArguments @('-s', '1000', '-n', '4', '-json') | Out-String
        # Find start of JSON (first line starting with {) and end (line with just })
        $lines = $output -split "`n"
        $jsonStartIdx = -1
        $jsonEndIdx = -1
        for ($i = 0; $i -lt $lines.Count; $i++) {
            $line = $lines[$i].Trim()
            if ($jsonStartIdx -eq -1 -and $line -eq '{') {
                $jsonStartIdx = $i
            }
            if ($jsonStartIdx -ge 0 -and $line -eq '}') {
                $jsonEndIdx = $i
            }
        }
        if ($jsonStartIdx -ge 0 -and $jsonEndIdx -gt $jsonStartIdx) {
            $jsonLines = $lines[$jsonStartIdx..$jsonEndIdx] -join "`n"
            try {
                $parsed = $jsonLines | ConvertFrom-Json
                if ($parsed.success -eq $true -and $parsed.database_size.total_consumed_mb -gt 0) {
                    Write-Output "Valid JSON with success=true and database_size"
                } else {
                    Write-Output "JSON parsed but missing expected fields"
                }
            } catch {
                Write-Output "INVALID JSON: $($_.Exception.Message)"
            }
        } else {
            Write-Output "No JSON found in output"
        }
    } `
    -ExpectedOutput "Valid JSON with success=true and database_size"
} else {
    Skip-Test -Name "JSON Output Valid" -Reason "Database creation tests require an explicit disposable SQL Server fixture; Azure/token creation is unsupported"
}

# ============================================================
# INPUT VALIDATION (Security)
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- INPUT VALIDATION (Security) ---" -ForegroundColor Cyan
}

# Test 19: Server name with semicolon rejected
Test-Command -Name "Server Name Injection Blocked" -Description "Reject server names with semicolons" `
    -Command { & $exe -S "server;DROP DATABASE test" -E -d $Database -generate-script smoke_test_inject.sql } `
    -ExpectedError "Invalid server|dangerous characters|invalid characters" `
    -ShouldFail $true

# Test 20: Mutually exclusive flags (-drop and -use-existing)
Test-Command -Name "Mutually Exclusive Flags" -Description "Reject -drop and -use-existing together" `
    -Command { & $exe -S $Server -E -d "test" -drop -use-existing } `
    -ExpectedError "mutually exclusive" `
    -ShouldFail $true

# ============================================================
# -NOINDEX OPTION TEST
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- NOINDEX OPTION TEST ---" -ForegroundColor Cyan
}

# Test 21: -noindex option accepted
Test-Command -Name "-noindex Option" -Description "Verify -noindex option is accepted" `
    -Command { & $exe -S $Server -E -s 1000 -noindex -generate-script smoke_test_noindex.sql } `
    -ExpectedOutput "Script generated"

# ============================================================
# ERROR HANDLING REGRESSION TEST
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- ERROR HANDLING REGRESSION TEST ---" -ForegroundColor Cyan
}

# Test 21: Chained error messages captured (regression test for multi-record diagnostic capture)
# Connection failures typically produce multiple chained diagnostic records
# Note: This test takes ~16 seconds due to connection timeout
if (-not $script:stopExecution -and -not $SkipDbOperations) {
    Write-TestOutput "Testing: Chained error messages captured (multiple diagnostic records)" -NoNewline
    $output = & $exe -S "tpcesim-unreachable.invalid" -E -d $script:fixturePrefix -s 1000 @script:EGenArgs 2>&1 | Out-String
    $testExitCode = $LASTEXITCODE
    # Connection errors produce multiple diagnostic records, each on its own line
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
    Remove-Item "smoke_chained_test.sql" -Force -ErrorAction SilentlyContinue
} elseif (-not $script:stopExecution) {
    Skip-Test -Name "Chained error messages" -Reason "Connection probes disabled by SkipDbOperations"
}

# ============================================================
# CLEANUP
# ============================================================
Write-TestOutput "Cleaning up test files..." -ForegroundColor Gray
Remove-OwnedFixtures
Remove-Item "smoke_test_*.sql" -Force -ErrorAction SilentlyContinue
Remove-Item "smoke_test_*.txt" -Force -ErrorAction SilentlyContinue

# ============================================================
# RESULTS SUMMARY
# ============================================================

$endTime = Get-Date
$duration = $endTime - $startTime
$totalTests = $script:testsPassed + $script:testsFailed + $script:testsSkipped

Write-TestOutput "`n========================================" -ForegroundColor Cyan
Write-TestOutput "SMOKE TEST RESULTS" -ForegroundColor Cyan
Write-TestOutput "========================================" -ForegroundColor Cyan
Write-TestOutput "Passed : $($script:testsPassed)" -ForegroundColor Green
Write-TestOutput "Failed : $($script:testsFailed)" -ForegroundColor $(if ($script:testsFailed -eq 0) { "Green" } else { "Red" })
Write-TestOutput "Skipped: $($script:testsSkipped)" -ForegroundColor Yellow
Write-TestOutput "Total  : $totalTests" -ForegroundColor White
Write-TestOutput "Duration: $([math]::Round($duration.TotalSeconds, 2)) seconds" -ForegroundColor White
Write-TestOutput "========================================`n" -ForegroundColor Cyan

if ($OutputFile) {
    Write-TestOutput "Results saved to: $OutputFile" -ForegroundColor Cyan
    
    # Write detailed results to file
    Add-Content -Path $OutputFile -Value "`n========================================`nDETAILED RESULTS`n========================================"
    foreach ($result in $script:testResults) {
        $status = if ($result.Passed -eq $null) { "SKIPPED" } elseif ($result.Passed) { "PASSED" } else { "FAILED" }
        Add-Content -Path $OutputFile -Value "[$status] $($result.Name)"
        if ($result.FailReason) {
            Add-Content -Path $OutputFile -Value "  Reason: $($result.FailReason)"
        }
    }
}

# Restore original directory
Pop-Location

if ($script:testsFailed -eq 0) {
    Write-TestOutput "ALL TESTS PASSED! Core functionality verified." -ForegroundColor Green
    Write-TestOutput "Run full-test-suite.ps1 for comprehensive validation." -ForegroundColor Cyan
    exit 0
} else {
    Write-TestOutput "SOME TESTS FAILED! Check output above." -ForegroundColor Red
    exit 1
}

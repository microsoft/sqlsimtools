#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Comprehensive test suite for tpcesimbuild - Full regression testing.
    For quick validation, use smoke-test.ps1 instead.

.DESCRIPTION
    This script performs comprehensive validation tests (~40 tests) covering:
    - All basic functionality and parameter handling
    - Script generation with various scale factors
    - Database operations (create, populate, verify)
    - Multi-threaded index/foreign-key creation with sequential official EGen generation
    - Authentication modes (Windows, Entra, Token)
    - Connection options and validation
    - Stress tests with large scale factors
    - Custom SQL scripts path validation
    - File output (-o)
    - JSON output (-json) with validation
    - Azure SQL Database compatibility (when applicable)
    Offline checks are quick; repeated real EGen builds can take substantial time and disk space.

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
    Skip time-consuming stress tests (large scale factors, high thread counts)

.PARAMETER SkipDbOperations
    Skip database operation tests that create/modify databases
    (Useful for Azure SQL Database where CREATE DATABASE may not be supported)

.PARAMETER QuickMode
    Run in quick mode with reduced test coverage (50% faster)

.EXAMPLE
    .\full-test-suite.ps1 -SkipBuild -SkipDbOperations
    Run offline tests without a live SQL target

.EXAMPLE
    .\full-test-suite.ps1 -Server dedicated-test-host -EGenInput C:\EGen\flat_in -SkipStress
    Build uniquely named disposable Windows-authenticated fixtures, excluding stress tests

.EXAMPLE
    .\full-test-suite.ps1 -SkipBuild -SkipDbOperations
    Run tests using existing executable, skipping database operations

.EXAMPLE
    .\full-test-suite.ps1 -Server "myserver.database.windows.net" -Database "tpce" -SkipDbOperations
    Run CLI tests only; this suite cannot create disposable Azure SQL databases

.EXAMPLE
    $token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
    .\full-test-suite.ps1 -Server "myserver.database.windows.net" -Database "tpce" -UseToken $token -SkipDbOperations
    Run CLI tests only; access-token authentication cannot create disposable databases

.EXAMPLE
    .\full-test-suite.ps1 -SkipDbOperations -StopOnError -OutputFile "results.txt" -Verbose 2
    Run tests, stop on first failure, save results to file with detailed output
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
    [string]$OutputFile = "",
    [int]$Verbose = 0,
    [switch]$SkipStress,
    [switch]$SkipDbOperations,
    [switch]$QuickMode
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
    throw "Live fixtures require sqlcmd and Windows CREATE/ALTER/DROP DATABASE permissions."
}
$script:EGenArgs = @('-egen-input', $EGenInput, '-egen-scale', "$EGenScale", '-egen-days', "$EGenDays")
$script:fixturePrefix = if ($Database) { $Database } else { 'TPCESIM_FULL' }
$Database = $script:fixturePrefix
$script:ownedFixtures = @{}
$runId = [guid]::NewGuid().ToString('N')
$script:testsPassed = 0
$script:testsFailed = 0
$script:testsSkipped = 0
$startTime = Get-Date
$script:testResults = @()
$script:stopExecution = $false

# Ensure we're in the script directory for relative paths (sql/ folder)
Push-Location $PSScriptRoot

$exe = ".\build\Release\tpcesimbuild.exe"

function New-FixtureName {
    "$($script:fixturePrefix)_$([guid]::NewGuid().ToString('N'))"
}

function New-OwnedEmptyFixture {
    param([string]$Name)
    $result = & sqlcmd -S $Server -E -d master -b -Q "CREATE DATABASE [$Name];"
    if ($LASTEXITCODE -ne 0) { throw "Fixture creation failed for $Name; it will not be populated or dropped. $result" }
    $script:ownedFixtures[$Name] = $true
}

function Invoke-FixtureBuild {
    param([string]$Name, [string[]]$BuildArguments = @(), [switch]$Existing)
    $mode = @()
    if ($Existing) {
        if (-not $script:ownedFixtures.ContainsKey($Name)) { throw "Refusing an unowned existing fixture: $Name" }
        $mode = @('-use-existing')
    }
    $result = & $exe -S $Server -E -d $Name @script:EGenArgs @mode @BuildArguments
    $code = $LASTEXITCODE
    if ($code -eq 0) {
        $script:ownedFixtures[$Name] = $true
    } elseif (-not $script:ownedFixtures.ContainsKey($Name)) {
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

# Auto-skip DB operations for Azure (CREATE DATABASE often not supported)
if ($IsAzure) {
    $SkipDbOperations = $true
}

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
    Set-Content -Path $OutputFile -Value "TPCESIMBUILD FULL TEST SUITE RESULTS - $timestamp`n"
}

Write-TestOutput "`n========================================" -ForegroundColor Cyan
Write-TestOutput "TPCESIMBUILD FULL TEST SUITE" -ForegroundColor Cyan
Write-TestOutput "========================================" -ForegroundColor Cyan
Write-TestOutput "Server  : $Server" -ForegroundColor White
Write-TestOutput "Database: $Database" -ForegroundColor White
Write-TestOutput "Auth    : $AuthMethod" -ForegroundColor White
if ($IsAzure) {
    Write-TestOutput "Environment: Azure SQL Database" -ForegroundColor Cyan
} else {
    Write-TestOutput "Environment: SQL Server (on-premises or local)" -ForegroundColor Cyan
}
Write-TestOutput "Test Set: Comprehensive validation (~35 tests)" -ForegroundColor White
if ($SkipStress) {
    Write-TestOutput "Mode    : Skipping stress tests" -ForegroundColor Yellow
}
if ($SkipDbOperations) {
    Write-TestOutput "Mode    : Skipping database operations" -ForegroundColor Yellow
}
if ($QuickMode) {
    Write-TestOutput "Mode    : Quick mode (reduced coverage)" -ForegroundColor Yellow
}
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

# Cleanup test files first
Remove-Item "full_test_*.sql" -Force -ErrorAction SilentlyContinue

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

# Test 4: Default server/database
Test-Command -Name "Default Server/Database" -Description "Should default to localhost/TPCE" `
    -Command { & $exe -E -s 1000 -generate-script full_test_default.sql } `
    -ExpectedOutput "Script generated"

# Test 5: Parameter format with spaces
Test-Command -Name "Parameter Format (spaces)" -Description "Test -S server format with spaces" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script full_test_spaces.sql } `
    -ExpectedOutput "Script generated"

# Test 6: Parameter format without spaces
Test-Command -Name "Parameter Format (no spaces)" -Description "Test -Sserver format without spaces" `
    -Command { & $exe -S$Server -E -s1000 -generate-script full_test_nospaces.sql } `
    -ExpectedOutput "Script generated"

# ============================================================
# SCRIPT GENERATION TESTS
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- SCRIPT GENERATION TESTS ---" -ForegroundColor Cyan
}

# Test 7: Basic script generation
Test-Command -Name "Script Generation (basic)" -Description "Generate database creation script" `
    -Command { & $exe -S $Server -E -generate-script full_test_script.sql } `
    -ExpectedOutput "Script generated successfully"

# Test 8: Verify script exists
if (-not $script:stopExecution) {
    $scriptExists = Test-Path "full_test_script.sql"
    if ($scriptExists) {
        Write-TestOutput "TEST: Verify Script Exists" -ForegroundColor Yellow
        Write-TestOutput "  PASSED" -ForegroundColor Green
        Write-TestOutput ""
        $script:testsPassed++
        $script:testResults += @{ Name = "Verify Script Exists"; Passed = $true; ExitCode = 0; FailReason = "" }
    } else {
        Write-TestOutput "TEST: Verify Script Exists" -ForegroundColor Yellow
        Write-TestOutput "  FAILED: Script file not found" -ForegroundColor Red
        Write-TestOutput ""
        $script:testsFailed++
        $script:testResults += @{ Name = "Verify Script Exists"; Passed = $false; ExitCode = 1; FailReason = "Script not created" }
    }
}

# Test 9: Script with scale factor
Test-Command -Name "Script Generation (scaled)" -Description "Generate script with scale factor 1000" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script full_test_scaled.sql } `
    -ExpectedOutput "1000 customers"

# ============================================================
# SCALE FACTOR VALIDATION
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- SCALE FACTOR VALIDATION ---" -ForegroundColor Cyan
}

# Test 10: One complete EGen load unit (1000 customers)
Test-Command -Name "Scale Factor 1000 (minimum)" -Description "Test minimum EGen customer count" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script full_test_s1000_min.sql } `
    -ExpectedOutput "1000 customers"

# Test 11: Scale 1000
Test-Command -Name "Scale Factor 1000" -Description "Test scale factor 1000" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script full_test_s1000.sql } `
    -ExpectedOutput "1000 customers"

# Test 12: Scale 5000
Test-Command -Name "Scale Factor 5000" -Description "Test scale factor 5000" `
    -Command { & $exe -S$Server -E -s5000 -generate-script full_test_s5000.sql } `
    -ExpectedOutput "5000 customers"

# Test 13: Scale invalid (too small)
Test-Command -Name "Scale Factor Too Small (100)" -Description "Should reject customer count < 1000" `
    -Command { & $exe -S $Server -E -s 100 } `
    -ExpectedError "must be between 1000" `
    -ShouldFail $true

# Test 14: Scale invalid (negative)
Test-Command -Name "Scale Factor Negative" -Description "Should reject negative scale" `
    -Command { & $exe -S $Server -E -s -100 } `
    -ShouldFail $true

Test-Command -Name "Incomplete EGen Load Unit" -Description "Reject a customer count not divisible by 1000" `
    -Command { & $exe -S $Server -E -s 1500 -generate-script full_test_partial.sql } `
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

# Test 15: Default threads (1)
Test-Command -Name "Default Threads (1)" -Description "Test default sequential loading" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script full_test_t1.sql } `
    -ExpectedOutput "Script generated"

# Test 16: 4 threads
Test-Command -Name "Thread Count 4" -Description "Test with 4 threads" `
    -Command { & $exe -S $Server -E -s 1000 -n 4 -generate-script full_test_t4.sql } `
    -ExpectedOutput "Script generated"

# Test 17: 16 threads
Test-Command -Name "Thread Count 16" -Description "Test with 16 threads" `
    -Command { & $exe -S$Server -E -s1000 -n16 -generate-script full_test_t16.sql } `
    -ExpectedOutput "Script generated"

# Test 18: Invalid threads (0)
Test-Command -Name "Thread Count Zero" -Description "Should reject 0 threads" `
    -Command { & $exe -S $Server -E -n 0 } `
    -ExpectedError "Thread count" `
    -ShouldFail $true

# Test 19: Invalid threads (>1024)
Test-Command -Name "Thread Count Too High (2000)" -Description "Should reject threads > 1024" `
    -Command { & $exe -S $Server -E -n 2000 } `
    -ExpectedError "Thread count" `
    -ShouldFail $true

# ============================================================
# CUSTOM SQL SCRIPTS PATH
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- CUSTOM SQL SCRIPTS PATH ---" -ForegroundColor Cyan
}

# Create a temporary copy of sql folder for testing
$tempSqlPath = ".\full_test_sql_$runId"
if (Test-Path ".\sql") {
    Copy-Item -Path ".\sql" -Destination $tempSqlPath -Recurse

    # Test 20: Default SQL path
    Test-Command -Name "Default SQL Path" -Description "Use default sql/ folder location" `
        -Command { & $exe -S $Server -E -s 1000 -generate-script full_test_sqlpath_default.sql } `
        -ExpectedOutput "Script generated"

    # Test 21: Custom SQL path (relative)
    Test-Command -Name "Custom SQL Path (relative)" -Description "Use custom relative path for SQL scripts" `
        -Command { & $exe -S $Server -E -s 1000 -buildscripts $tempSqlPath -generate-script full_test_sqlpath_relative.sql }.GetNewClosure() `
        -ExpectedOutput "Script generated"

    # Test 22: Custom SQL path (absolute)
    Test-Command -Name "Custom SQL Path (absolute)" -Description "Use custom absolute path for SQL scripts" `
        -Command { & $exe -S $Server -E -s 1000 -buildscripts "$PWD\$tempSqlPath" -generate-script full_test_sqlpath_absolute.sql }.GetNewClosure() `
        -ExpectedOutput "Script generated"

    # Cleanup temp folder
    Remove-Item $tempSqlPath -Recurse -Force -ErrorAction SilentlyContinue
} else {
    Skip-Test -Name "Default SQL Path" -Reason "No sql folder found"
    Skip-Test -Name "Custom SQL Path (relative)" -Reason "No sql folder found"
    Skip-Test -Name "Custom SQL Path (absolute)" -Reason "No sql folder found"
}

# Test 23: Invalid SQL path
if (-not $SkipDbOperations) {
Test-Command -Name "Invalid SQL Path" -Description "Should fail with non-existent SQL scripts path" `
    -Command {
        $fixture = New-FixtureName
        New-OwnedEmptyFixture -Name $fixture
        Invoke-FixtureBuild -Name $fixture -Existing -BuildArguments @('-s', '1000', '-buildscripts', '.\nonexistent')
    } `
    -ExpectedError "Could not open SQL file" `
    -ShouldFail $true
} else {
    Skip-Test -Name "Invalid SQL Path" -Reason "Requires an owned live database to reach stored-procedure deployment"
}

# ============================================================
# INPUT VALIDATION (Security)
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- INPUT VALIDATION (Security) ---" -ForegroundColor Cyan
}

# Test 24: Server name with semicolon rejected
Test-Command -Name "Server Name Injection Blocked" -Description "Reject server names with semicolons" `
    -Command { & $exe -S "server;DROP DATABASE test" -E -d $Database -generate-script full_test_inject.sql } `
    -ExpectedError "Invalid server|dangerous characters|invalid characters" `
    -ShouldFail $true

# Test 25: Server name with brace rejected (connection string delimiter)
Test-Command -Name "Server Name Brace Blocked" -Description "Reject server names with braces" `
    -Command { & $exe -S "server{name" -E -d $Database -generate-script full_test_brace.sql } `
    -ExpectedError "Invalid server|dangerous characters|invalid characters" `
    -ShouldFail $true

# Test 26: Database name injection blocked
Test-Command -Name "Database Name Injection Blocked" -Description "Reject database names with dangerous characters" `
    -Command { & $exe -S $Server -E -d "db;DROP" -generate-script full_test_dbinject.sql } `
    -ExpectedError "Invalid database|dangerous characters|invalid characters" `
    -ShouldFail $true

# Test 27: Username injection blocked
Test-Command -Name "Username Injection Blocked" -Description "Reject usernames with dangerous characters" `
    -Command { & $exe -S $Server -d $Database -U "user;DROP" -P "pass" -generate-script full_test_userinject.sql } `
    -ExpectedError "Invalid username|dangerous characters|invalid characters" `
    -ShouldFail $true

# Test 28: Mutually exclusive flags (-drop and -use-existing)
Test-Command -Name "Mutually Exclusive Flags" -Description "Reject -drop and -use-existing together" `
    -Command { & $exe -S $Server -E -d "test" -drop -use-existing } `
    -ExpectedError "mutually exclusive" `
    -ShouldFail $true

# ============================================================
# DATABASE OPERATION TESTS
# ============================================================
if (-not $SkipDbOperations -and -not $script:stopExecution) {
    Write-TestOutput "--- DATABASE OPERATION TESTS ---" -ForegroundColor Cyan
    
    $testDb = New-FixtureName

    # Test 28: Create database
    Test-Command -Name "Create Database (1000)" -Description "Create a new database with one EGen load unit" `
        -Command { Invoke-FixtureBuild -Name $testDb -BuildArguments @('-s', '1000') }.GetNewClosure() `
        -ExpectedOutput "built successfully"

    # Test 29: Use existing database
    $testDb2 = New-FixtureName

    Test-Command -Name "Use Existing Database" -Description "Populate pre-created database" `
        -Command {
            New-OwnedEmptyFixture -Name $testDb2
            Invoke-FixtureBuild -Name $testDb2 -Existing -BuildArguments @('-s', '1000')
        }.GetNewClosure() `
        -ExpectedOutput "Using existing database"

    # Test 30: -noindex build (heap tables, no indexes)
    $testDb3 = New-FixtureName

    Test-Command -Name "-noindex Build" -Description "Create database without indexes" `
        -Command { Invoke-FixtureBuild -Name $testDb3 -BuildArguments @('-s', '1000', '-noindex') }.GetNewClosure() `
        -ExpectedOutput "Skipping index creation"

    # Query only a fixture whose successful build establishes ownership.
    if ($script:ownedFixtures.ContainsKey($testDb3)) {
        Test-Command -Name "TRADE Heap Verified" -Description "Verify -noindex left TRADE as a heap" `
            -Command {
                & sqlcmd -S $Server -d $testDb3 -E -b -Q "SELECT type_desc FROM sys.indexes WHERE object_id = OBJECT_ID('dbo.TRADE')" -h -1 -W
            }.GetNewClosure() `
            -ExpectedOutput "HEAP"
    } else {
        Skip-Test -Name "TRADE Heap Verified" -Reason "The prerequisite -noindex build failed; no owned database to query"
    }

} elseif (-not $script:stopExecution) {
    Skip-Test -Name "Create Database (1000)" -Reason "SkipDbOperations specified or Azure SQL Database"
    Skip-Test -Name "Use Existing Database" -Reason "SkipDbOperations specified or Azure SQL Database"
    Skip-Test -Name "-noindex Build" -Reason "SkipDbOperations specified or Azure SQL Database"
}

# ============================================================
# STRESS TESTS
# ============================================================
if (-not $SkipStress -and -not $script:stopExecution) {
    Write-TestOutput "--- STRESS TESTS ---" -ForegroundColor Cyan
    
    # Test 30: Large scale factor (10000)
    Test-Command -Name "Large Scale Factor (10000)" -Description "Generate scripts for scale factor 10000" `
        -Command { & $exe -S $Server -E -s 10000 -generate-script full_test_stress_scale.sql } `
        -ExpectedOutput "10000 customers"
    
    # Test 31: High thread count (32)
    Test-Command -Name "High Thread Count (32)" -Description "Run with 32 threads" `
        -Command { & $exe -S $Server -E -s 1000 -n 32 -generate-script full_test_stress_threads.sql } `
        -ExpectedOutput "Script generated"
    
    # Test 32: Large scale with multiple threads
    if (-not $QuickMode -and -not $script:stopExecution) {
        Test-Command -Name "Large Scale + Multi-Thread" -Description "Scale 5000 with 8 threads" `
            -Command { & $exe -S $Server -E -s 5000 -n 8 -generate-script full_test_stress_combined.sql } `
            -ExpectedOutput "5000 customers"
    } else {
        Skip-Test -Name "Large Scale + Multi-Thread" -Reason "QuickMode enabled"
    }
} elseif (-not $script:stopExecution) {
    Skip-Test -Name "Large Scale Factor (10000)" -Reason "SkipStress specified"
    Skip-Test -Name "High Thread Count (32)" -Reason "SkipStress specified"
    Skip-Test -Name "Large Scale + Multi-Thread" -Reason "SkipStress specified"
}

# ============================================================
# VERBOSE AND OUTPUT MODES
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- VERBOSE AND OUTPUT MODES ---" -ForegroundColor Cyan
}

# Test 33: Verbose mode (-v)
Test-Command -Name "Verbose Mode" -Description "Run with verbose output" `
    -Command { & $exe -S $Server -E -s 1000 -v -generate-script full_test_verbose.sql } `
    -ExpectedOutput "Script generated|\|"

# Test 34: Timestamp format in output
Test-Command -Name "Timestamp Format" -Description "Verify timestamped output format" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script full_test_timestamp.sql } `
    -ExpectedOutput "\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3} \|"

# ============================================================
# FILE OUTPUT TESTS
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- FILE OUTPUT TESTS ---" -ForegroundColor Cyan
}

# Test 35: File output (-o)
Test-Command -Name "File Output (-o)" -Description "Write output to file" `
    -Command { 
        & $exe -S $Server -E -s 1000 -generate-script full_test_o.sql -o full_test_output.txt
        if (Test-Path "full_test_output.txt") {
            $content = Get-Content "full_test_output.txt" -Raw
            if ($content -match "Script generated") {
                Write-Output "Output written to: full_test_output.txt"
                Write-Output "Script generated"
            }
        }
    } `
    -ExpectedOutput "Script generated"

# Test 36: Verbose file output (-o -v)
Test-Command -Name "Verbose File Output (-o -v)" -Description "Write verbose output to file" `
    -Command { 
        & $exe -S $Server -E -s 1000 -v -generate-script full_test_ov.sql -o full_test_verbose_output.txt
        if (Test-Path "full_test_verbose_output.txt") {
            $content = Get-Content "full_test_verbose_output.txt" -Raw
            if ($content -match "VERBOSE") {
                Write-Output "Output written to: full_test_verbose_output.txt"
                Write-Output "VERBOSE output captured"
            }
        }
    } `
    -ExpectedOutput "VERBOSE"

# Test 37: File output console message
Test-Command -Name "File Output Console Message" -Description "Verify console shows file output status" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script full_test_console.sql -o full_test_console_output.txt } `
    -ExpectedOutput "Output written to:"

# Test 38: File output invalid path
Test-Command -Name "File Output Invalid Path" -Description "Reject invalid output file path" `
    -Command { & $exe -S $Server -E -s 1000 -generate-script full_test_badpath.sql -o "Z:\nonexistent\path\file.txt" } `
    -ExpectedError "Cannot open output file" `
    -ShouldFail $true

# ============================================================
# JSON OUTPUT TESTS
# ============================================================
if (-not $script:stopExecution) {
    Write-TestOutput "--- JSON OUTPUT TESTS ---" -ForegroundColor Cyan
}

# Test 39: JSON output flag accepted with script generation
Test-Command -Name "JSON Flag Accepted" -Description "Verify -json flag produces valid JSON with script generation" `
    -Command { 
        $output = & $exe -S $Server -E -s 1000 -generate-script full_test_json.sql -json 2>&1 | Out-String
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

# Test 40: JSON output validation (actual database build)
# Note: tpcesimbuild outputs progress text + JSON result at the end
# We extract the JSON portion and validate it
if (-not $SkipDbOperations -and -not $QuickMode) {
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
    
    # Test 41: JSON output has table counts
    Test-Command -Name "JSON Table Counts" -Description "Verify JSON contains table row counts" `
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
                    if ($parsed.tables -and $parsed.tables.TRADE -gt 0) {
                        Write-Output "Valid JSON with table counts including TRADE"
                    } else {
                        Write-Output "JSON missing table counts"
                    }
                } catch {
                    Write-Output "INVALID JSON: $($_.Exception.Message)"
                }
            } else {
                Write-Output "No JSON found in output"
            }
        } `
        -ExpectedOutput "Valid JSON with table counts including TRADE"
} else {
        Skip-Test -Name "JSON Output Valid" -Reason "SkipDbOperations or QuickMode specified"
        Skip-Test -Name "JSON Table Counts" -Reason "SkipDbOperations or QuickMode specified"
}

# ============================================================
# CLEANUP
# ============================================================
Write-TestOutput "Cleaning up test files..." -ForegroundColor Gray
Remove-OwnedFixtures
Remove-Item "full_test_*.sql" -Force -ErrorAction SilentlyContinue
Remove-Item "full_test_*.txt" -Force -ErrorAction SilentlyContinue

# ============================================================
# RESULTS SUMMARY
# ============================================================

$endTime = Get-Date
$duration = $endTime - $startTime
$totalTests = $script:testsPassed + $script:testsFailed + $script:testsSkipped

Write-TestOutput "`n========================================" -ForegroundColor Cyan
Write-TestOutput "FULL TEST SUITE RESULTS" -ForegroundColor Cyan
Write-TestOutput "========================================" -ForegroundColor Cyan
Write-TestOutput "Passed : $($script:testsPassed)" -ForegroundColor Green
Write-TestOutput "Failed : $($script:testsFailed)" -ForegroundColor $(if ($script:testsFailed -eq 0) { "Green" } else { "Red" })
Write-TestOutput "Skipped: $($script:testsSkipped)" -ForegroundColor Yellow
Write-TestOutput "Total  : $totalTests" -ForegroundColor White
Write-TestOutput "Duration: $([math]::Round($duration.TotalSeconds, 2)) seconds" -ForegroundColor White

if ($SkipStress) {
    Write-TestOutput "Note   : Stress tests were skipped" -ForegroundColor DarkYellow
}
if ($SkipDbOperations) {
    Write-TestOutput "Note   : Database operation tests were skipped" -ForegroundColor DarkYellow
}
if ($QuickMode) {
    Write-TestOutput "Note   : Quick mode - some tests were skipped" -ForegroundColor DarkYellow
}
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
    Write-TestOutput "ALL TESTS PASSED! Full validation complete." -ForegroundColor Green
    exit 0
} else {
    Write-TestOutput "SOME TESTS FAILED! Check output above." -ForegroundColor Red
    exit 1
}

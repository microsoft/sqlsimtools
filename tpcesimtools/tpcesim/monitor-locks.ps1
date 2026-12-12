<#
.SYNOPSIS
    Monitor lock waits and version store during TPC-E benchmark runs.

.DESCRIPTION
    Runs in a separate process to capture lock contention and version store metrics.
    Results are stored in ##lock_captures and ##version_store_captures temp tables.
    Run this BEFORE starting your benchmark, then query the temp tables after.

.PARAMETER Server
    SQL Server instance name. Default: localhost

.PARAMETER Database
    Database to monitor. Default: tpce_5000

.PARAMETER IntervalMs
    Polling interval in milliseconds. Default: 100

.PARAMETER DurationSeconds
    How long to monitor. Default: 120

.PARAMETER UseWindowsAuth
    Use Windows Authentication. Default: true

.EXAMPLE
    .\monitor-locks.ps1 -Database tpce_5000 -DurationSeconds 60

.EXAMPLE
    .\monitor-locks.ps1 -Server myserver -Database tpce_1000 -IntervalMs 50
#>

param(
    [string]$Server = "localhost",
    [string]$Database = "tpce_5000",
    [int]$IntervalMs = 100,
    [int]$DurationSeconds = 120,
    [switch]$UseWindowsAuth = $true
)

$connectionString = if ($UseWindowsAuth) {
    "Server=$Server;Database=$Database;Integrated Security=True;TrustServerCertificate=True"
} else {
    "Server=$Server;Database=$Database;TrustServerCertificate=True"
}

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "LOCK & VERSION STORE MONITOR" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "Server:    $Server"
Write-Host "Database:  $Database"
Write-Host "Interval:  ${IntervalMs}ms"
Write-Host "Duration:  ${DurationSeconds}s"
Write-Host ""

$setupSql = @"
-- Create global temp tables for results
IF OBJECT_ID('tempdb..##lock_captures') IS NOT NULL DROP TABLE ##lock_captures;
CREATE TABLE ##lock_captures (
    capture_time DATETIME2(3) DEFAULT SYSDATETIME(),
    session_id INT,
    wait_type NVARCHAR(60),
    wait_duration_ms BIGINT,
    resource_type NVARCHAR(60),
    resource_description NVARCHAR(256),
    object_name NVARCHAR(128)
);

IF OBJECT_ID('tempdb..##version_store_captures') IS NOT NULL DROP TABLE ##version_store_captures;
CREATE TABLE ##version_store_captures (
    capture_time DATETIME2(3) DEFAULT SYSDATETIME(),
    database_name NVARCHAR(128),
    reserved_page_count BIGINT,
    reserved_space_kb BIGINT
);

PRINT 'Monitoring tables created: ##lock_captures, ##version_store_captures';
"@

$monitorSql = @"
DECLARE @end_time DATETIME2 = DATEADD(SECOND, $DurationSeconds, SYSDATETIME());
DECLARE @interval_ms INT = $IntervalMs;
DECLARE @db_id INT = DB_ID('$Database');
DECLARE @captures INT = 0;
DECLARE @lock_captures INT = 0;
DECLARE @version_captures INT = 0;

WHILE SYSDATETIME() < @end_time
BEGIN
    -- Capture lock waits (only OBJECT-level locks have valid object_id for OBJECT_NAME)
    INSERT INTO ##lock_captures (session_id, wait_type, wait_duration_ms, resource_type, resource_description, object_name)
    SELECT 
        wt.session_id,
        wt.wait_type,
        wt.wait_duration_ms,
        tl.resource_type,
        tl.resource_description,
        CASE 
            WHEN tl.resource_type = 'OBJECT' 
            THEN OBJECT_NAME(CAST(tl.resource_associated_entity_id AS INT), @db_id)
            ELSE NULL 
        END
    FROM sys.dm_os_waiting_tasks wt
    JOIN sys.dm_tran_locks tl ON wt.resource_address = tl.lock_owner_address
    WHERE wt.wait_type LIKE 'LCK%'
      AND tl.resource_database_id = @db_id;
    
    SET @lock_captures = @lock_captures + @@ROWCOUNT;

    -- Capture version store usage EVERY iteration (not every 10th)
    INSERT INTO ##version_store_captures (database_name, reserved_page_count, reserved_space_kb)
    SELECT 
        DB_NAME(database_id),
        reserved_page_count,
        reserved_space_kb
    FROM sys.dm_tran_version_store_space_usage
    WHERE database_id = @db_id;
    
    SET @version_captures = @version_captures + @@ROWCOUNT;

    SET @captures = @captures + 1;
    WAITFOR DELAY '00:00:00.010'; -- 10ms for aggressive sampling
END

-- Print summary
PRINT 'Monitoring complete.';
PRINT 'Total captures: ' + CAST(@captures AS VARCHAR(10));
PRINT 'Lock wait events: ' + CAST(@lock_captures AS VARCHAR(10));
PRINT 'Version store samples: ' + CAST(@version_captures AS VARCHAR(10));
"@

$summarySql = @"
-- Lock wait summary
PRINT '';
PRINT '=== LOCK WAIT SUMMARY ===';
SELECT 
    object_name AS [Object],
    wait_type AS [Wait Type],
    COUNT(*) AS [Count],
    AVG(wait_duration_ms) AS [Avg Ms],
    MAX(wait_duration_ms) AS [Max Ms]
FROM ##lock_captures
WHERE object_name IS NOT NULL
GROUP BY object_name, wait_type
ORDER BY COUNT(*) DESC;

-- Version store summary
PRINT '';
PRINT '=== VERSION STORE SUMMARY ===';
SELECT 
    database_name AS [Database],
    MIN(reserved_space_kb) AS [Min KB],
    AVG(reserved_space_kb) AS [Avg KB],
    MAX(reserved_space_kb) AS [Max KB]
FROM ##version_store_captures
GROUP BY database_name;

-- Total lock events
SELECT COUNT(*) AS [Total Lock Wait Events] FROM ##lock_captures;
"@

try {
    $connection = New-Object System.Data.SqlClient.SqlConnection($connectionString)
    $connection.Open()
    
    # Setup temp tables
    Write-Host "Creating monitoring tables..." -ForegroundColor Yellow
    $cmd = $connection.CreateCommand()
    $cmd.CommandText = $setupSql
    $cmd.CommandTimeout = 10
    $cmd.ExecuteNonQuery() | Out-Null
    
    # Run monitoring loop
    Write-Host "Monitoring for $DurationSeconds seconds..." -ForegroundColor Green
    Write-Host "(Run your benchmark now in another terminal)" -ForegroundColor Cyan
    Write-Host ""
    
    $cmd.CommandText = $monitorSql
    $cmd.CommandTimeout = $DurationSeconds + 30
    $cmd.ExecuteNonQuery() | Out-Null
    
    Write-Host ""
    Write-Host "========================================" -ForegroundColor Cyan
    Write-Host "RESULTS" -ForegroundColor Cyan
    Write-Host "========================================" -ForegroundColor Cyan
    
    # Get summary results
    $cmd.CommandText = $summarySql
    $cmd.CommandTimeout = 30
    $reader = $cmd.ExecuteReader()
    
    # Lock wait summary
    Write-Host ""
    Write-Host "LOCK WAIT SUMMARY:" -ForegroundColor Yellow
    if ($reader.HasRows) {
        $results = @()
        while ($reader.Read()) {
            $results += [PSCustomObject]@{
                Object = $reader["Object"]
                WaitType = $reader["Wait Type"]
                Count = $reader["Count"]
                AvgMs = $reader["Avg Ms"]
                MaxMs = $reader["Max Ms"]
            }
        }
        if ($results.Count -gt 0) {
            $results | Format-Table -AutoSize
        } else {
            Write-Host "  No lock waits captured! (This is good)" -ForegroundColor Green
        }
    }
    $reader.NextResult() | Out-Null
    
    # Version store summary
    Write-Host "VERSION STORE SUMMARY:" -ForegroundColor Yellow
    if ($reader.HasRows) {
        while ($reader.Read()) {
            Write-Host "  Database: $($reader["Database"])"
            Write-Host "  Min KB:   $($reader["Min KB"])"
            Write-Host "  Avg KB:   $($reader["Avg KB"])"
            Write-Host "  Max KB:   $($reader["Max KB"])"
        }
    } else {
        Write-Host "  No version store data captured" -ForegroundColor Yellow
    }
    $reader.NextResult() | Out-Null
    
    # Total count
    if ($reader.Read()) {
        $totalLocks = $reader["Total Lock Wait Events"]
        Write-Host ""
        Write-Host "Total lock wait events captured: $totalLocks" -ForegroundColor $(if ($totalLocks -eq 0) { "Green" } else { "Yellow" })
    }
    
    $reader.Close()
    
    Write-Host ""
    Write-Host "Temp tables ##lock_captures and ##version_store_captures are available for queries." -ForegroundColor Cyan
    Write-Host "This connection will stay open. Press Ctrl+C to close." -ForegroundColor Gray
    
    # Keep connection open so temp tables persist
    Write-Host ""
    Read-Host "Press Enter to close connection and cleanup"
    
} catch {
    Write-Host "Error: $_" -ForegroundColor Red
} finally {
    if ($connection.State -eq 'Open') {
        $connection.Close()
    }
}

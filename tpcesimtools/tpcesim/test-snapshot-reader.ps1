<#
.SYNOPSIS
    Hold a SNAPSHOT transaction open for testing version store behavior
#>
Write-Host "Starting SNAPSHOT transaction reader..." -ForegroundColor Cyan
Write-Host "This will hold a transaction open for 30 seconds." -ForegroundColor Yellow
Write-Host ""

$sql = @"
SET TRANSACTION ISOLATION LEVEL SNAPSHOT;
BEGIN TRANSACTION;
PRINT 'SNAPSHOT transaction started at ' + CONVERT(VARCHAR, GETDATE(), 120);
SELECT TOP 1 C_ID FROM CUSTOMER;
PRINT 'Holding transaction open for 30 seconds...';
PRINT 'Run updates in another session to see version store grow.';
WAITFOR DELAY '00:00:30';
PRINT 'Committing at ' + CONVERT(VARCHAR, GETDATE(), 120);
COMMIT;
PRINT 'Done';
"@

sqlcmd -S localhost -d tpce_5000 -E -Q $sql

Write-Host ""
Write-Host "Press Enter to close..." -ForegroundColor Gray
Read-Host

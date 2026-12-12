# Example 8: Azure SQL Database with Microsoft Entra Interactive Authentication
# Connect to Azure SQL using browser-based authentication

# Prerequisites:
# - Azure SQL Database pre-created
# - User has permissions on the database
# - Database has snapshot isolation enabled (automatic for Azure SQL)

$serverName = "myserver.database.windows.net"
$databaseName = "tpce"
$scaleFactor = 1000

Write-Host "Creating TPC-E database in Azure SQL..." -ForegroundColor Cyan
Write-Host "Server: $serverName" -ForegroundColor White
Write-Host "Database: $databaseName" -ForegroundColor White
Write-Host "A browser window will open for authentication..." -ForegroundColor Yellow

tpcesimbuild.exe -S $serverName -d $databaseName -A -use-existing -s $scaleFactor

Write-Host "`nDatabase populated successfully!" -ForegroundColor Green
Write-Host "Note: Azure SQL is slower than on-premises (network latency)" -ForegroundColor Yellow

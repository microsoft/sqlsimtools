# Example 9: Azure SQL with Access Token (Automation/CI/CD)
# Use Azure CLI to get an access token for non-interactive authentication

# Prerequisites:
# - Azure CLI installed and logged in (az login)
# - Azure SQL Database pre-created
# - Service principal or user has permissions on the database

$serverName = "myserver.database.windows.net"
$databaseName = "tpce"
$scaleFactor = 1000

Write-Host "Getting Azure access token..." -ForegroundColor Cyan
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)

if (-not $token) {
    Write-Host "ERROR: Failed to get access token. Run 'az login' first." -ForegroundColor Red
    exit 1
}

Write-Host "Creating TPC-E database in Azure SQL with access token..." -ForegroundColor Cyan
Write-Host "Server: $serverName" -ForegroundColor White
Write-Host "Database: $databaseName" -ForegroundColor White

tpcesimbuild.exe -S $serverName -d $databaseName -T $token -use-existing -s $scaleFactor

Write-Host "`nDatabase populated successfully!" -ForegroundColor Green

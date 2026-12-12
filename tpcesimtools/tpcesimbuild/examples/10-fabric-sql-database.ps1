# Example 10: Microsoft Fabric SQL Database
# Populate a SQL database in Microsoft Fabric

# Prerequisites:
# - Microsoft Fabric workspace with SQL Database created
# - Azure CLI installed and logged in (az login)
# - User has permissions on the Fabric SQL database

$serverName = "myendpoint.fabric.microsoft.com"  # or *.msit-database.fabric.microsoft.com
$databaseName = "tpce-guid"  # Your Fabric SQL database name
$scaleFactor = 1000

Write-Host "Getting Azure access token for Fabric..." -ForegroundColor Cyan
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)

if (-not $token) {
    Write-Host "ERROR: Failed to get access token. Run 'az login' first." -ForegroundColor Red
    exit 1
}

Write-Host "Creating TPC-E database in Microsoft Fabric..." -ForegroundColor Cyan
Write-Host "Server: $serverName" -ForegroundColor White
Write-Host "Database: $databaseName" -ForegroundColor White

tpcesimbuild.exe -S $serverName -d $databaseName -T $token -use-existing -s $scaleFactor -n 8

Write-Host "`nDatabase populated successfully!" -ForegroundColor Green
Write-Host "Note: Fabric SQL is slower than on-premises due to network latency" -ForegroundColor Yellow

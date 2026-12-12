# Example 11: Azure SQL with Managed Identity
# Use system-assigned or user-assigned managed identity for authentication
# Common in Azure VMs, Container Instances, or App Services

# Prerequisites:
# - Running in Azure VM, Container Instance, or App Service
# - Managed identity configured and assigned to Azure SQL database
# - Azure SQL Database pre-created

$serverName = "myserver.database.windows.net"
$databaseName = "tpce"
$scaleFactor = 1000

Write-Host "Creating TPC-E database with Managed Identity..." -ForegroundColor Cyan

# Option A: System-Assigned Managed Identity
Write-Host "`nUsing System-Assigned Managed Identity..." -ForegroundColor Yellow
tpcesimbuild.exe -S $serverName -d $databaseName -A ActiveDirectoryMsi -use-existing -s $scaleFactor

# Option B: User-Assigned Managed Identity (uncomment and replace <client-id>)
# Write-Host "`nUsing User-Assigned Managed Identity..." -ForegroundColor Yellow
# $clientId = "<your-managed-identity-client-id>"
# tpcesimbuild.exe -S $serverName -d $databaseName -A ActiveDirectoryMsi -U $clientId -use-existing -s $scaleFactor

Write-Host "`nDatabase populated successfully!" -ForegroundColor Green

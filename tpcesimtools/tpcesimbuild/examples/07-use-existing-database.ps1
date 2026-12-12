# Example 7: Populate Existing Empty Database
# Use when database already exists (required for Azure SQL and Fabric)

# Prerequisites:
# - SQL Server running locally
# - Empty database already created with snapshot isolation enabled

$databaseName = "TPCE_EXISTING"

Write-Host "Populating existing database: $databaseName" -ForegroundColor Cyan

# First, ensure the database exists and has required settings
Write-Host "`nStep 1: Creating database with required settings..." -ForegroundColor Yellow
sqlcmd -S localhost -E -Q "
CREATE DATABASE [$databaseName];
ALTER DATABASE [$databaseName] SET ALLOW_SNAPSHOT_ISOLATION ON;
ALTER DATABASE [$databaseName] SET READ_COMMITTED_SNAPSHOT ON;
"

Write-Host "`nStep 2: Populating database with TPC-E schema and data..." -ForegroundColor Yellow
tpcesimbuild.exe -S localhost -E -d $databaseName -use-existing -s 1000
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "`nDatabase populated successfully!" -ForegroundColor Green

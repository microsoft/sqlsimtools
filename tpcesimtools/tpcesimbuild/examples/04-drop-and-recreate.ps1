# Example 4: Drop and Recreate Existing Database
# Useful for resetting test databases to clean state

# Prerequisites:
# - SQL Server running locally
# - Database may or may not exist

$databaseName = "TPCE_TEST"

Write-Host "Dropping and recreating database: $databaseName" -ForegroundColor Cyan
Write-Host "WARNING: All existing data will be lost!" -ForegroundColor Yellow

# Confirm with user
$confirm = Read-Host "Continue? (yes/no)"
if ($confirm -ne "yes") {
    Write-Host "Operation cancelled." -ForegroundColor Yellow
    exit
}

tpcesimbuild.exe -S localhost -E -d $databaseName -s 1000 -drop
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "`nDatabase recreated successfully!" -ForegroundColor Green

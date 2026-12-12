# Example 12: Custom SQL Scripts Location
# Specify a different location for stored procedure scripts

# Prerequisites:
# - SQL Server running locally
# - SQL scripts copied to custom location

# Example scenario: Scripts in a network share or custom deployment folder
$customScriptsPath = "C:\CustomPath\sql"
# Or network share: $customScriptsPath = "\\fileserver\share\tpce\sql"
# Or relative path: $customScriptsPath = "..\shared\sql"

Write-Host "Creating TPC-E database with custom SQL scripts path..." -ForegroundColor Cyan
Write-Host "Scripts location: $customScriptsPath" -ForegroundColor White

# Verify scripts exist
if (-not (Test-Path "$customScriptsPath\*.sql")) {
    Write-Host "ERROR: SQL scripts not found at: $customScriptsPath" -ForegroundColor Red
    Write-Host "Ensure all 12 .sql files are present in the directory." -ForegroundColor Yellow
    exit 1
}

tpcesimbuild.exe -S localhost -E -d TPCE -s 1000 -buildscripts $customScriptsPath
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "`nDatabase created successfully!" -ForegroundColor Green

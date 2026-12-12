# Example 1: Basic Local SQL Server
# Create a TPC-E database on localhost with minimal configuration
# Uses default database name (TPCE) and customer count (1000)

# Prerequisites:
# - SQL Server running locally
# - Windows Authentication enabled

Write-Host "Creating TPC-E database on localhost..." -ForegroundColor Cyan

tpcesimbuild.exe -S localhost -E
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "`nDatabase created successfully!" -ForegroundColor Green
Write-Host "Database: TPCE" -ForegroundColor White
Write-Host "Customers: 1000" -ForegroundColor White
Write-Host "Size depends on EGen scale and initial-history settings." -ForegroundColor White

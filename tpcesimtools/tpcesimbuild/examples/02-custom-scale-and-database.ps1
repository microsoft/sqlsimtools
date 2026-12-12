# Example 2: Custom Scale Factor and Database Name
# Create a larger TPC-E database with custom name and scale

# Prerequisites:
# - SQL Server running locally
# - At least 5 GB free disk space

$databaseName = "MyTPCE"
$scaleFactor = 5000  # 5,000 customers = ~5 GB database

Write-Host "Creating TPC-E database with custom configuration..." -ForegroundColor Cyan
Write-Host "Database: $databaseName" -ForegroundColor White
Write-Host "Scale Factor: $scaleFactor customers" -ForegroundColor White

tpcesimbuild.exe -S localhost -E -d $databaseName -s $scaleFactor

Write-Host "`nDatabase created successfully!" -ForegroundColor Green
Write-Host "Expected size: ~5 GB" -ForegroundColor White

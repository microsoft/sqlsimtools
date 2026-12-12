# Example 3: Parallel Loading for Faster Performance
# Use multiple threads to speed up data generation and loading

# Prerequisites:
# - SQL Server running locally
# - Multi-core CPU (8+ cores recommended)

$threads = 8  # Use 8 threads for parallel operations
$scaleFactor = 10000  # 10,000 customers

Write-Host "Creating TPC-E database with parallel loading..." -ForegroundColor Cyan
Write-Host "Threads: $threads" -ForegroundColor White
Write-Host "Scale Factor: $scaleFactor customers" -ForegroundColor White

$startTime = Get-Date

tpcesimbuild.exe -S localhost -E -d TPCE_PARALLEL -s $scaleFactor -n $threads

$duration = (Get-Date) - $startTime

Write-Host "`nDatabase created successfully!" -ForegroundColor Green
Write-Host "Build time: $($duration.TotalSeconds) seconds" -ForegroundColor White
Write-Host "Expected size: ~10 GB" -ForegroundColor White

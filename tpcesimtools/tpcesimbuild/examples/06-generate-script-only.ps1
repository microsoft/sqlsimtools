# Example 6: Generate CREATE DATABASE Script
# Create a SQL script for database creation without loading data
# Useful for custom file locations or manual review

# Prerequisites:
# - None (just generates a script file)

$outputScript = "create_tpce_database.sql"
$scaleFactor = 5000

Write-Host "Generating database creation script..." -ForegroundColor Cyan
Write-Host "Output file: $outputScript" -ForegroundColor White
Write-Host "Scale Factor: $scaleFactor customers" -ForegroundColor White

tpcesimbuild.exe -S localhost -E -s $scaleFactor -generate-script $outputScript

if (Test-Path $outputScript) {
    Write-Host "`nScript generated successfully!" -ForegroundColor Green
    Write-Host "Next steps:" -ForegroundColor Cyan
    Write-Host "1. Review and customize file paths in: $outputScript" -ForegroundColor White
    Write-Host "2. Execute the script: sqlcmd -S localhost -E -i $outputScript" -ForegroundColor White
    Write-Host "3. Load data: tpcesimbuild.exe -S localhost -E -d TPCE -use-existing -s $scaleFactor" -ForegroundColor White
}

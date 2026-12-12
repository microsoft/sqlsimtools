# Example 5: SQL Server Authentication
# Connect using SQL Server username and password

# Prerequisites:
# - SQL Server with SQL Authentication enabled
# - Valid SQL login with dbcreator role

$serverName = "localhost"
$username = "sa"
# NOTE: Never hardcode passwords in production scripts!
# Use secure credential storage or prompt for password

Write-Host "Creating TPC-E database with SQL Authentication..." -ForegroundColor Cyan

# Prompt for password securely
$securePassword = Read-Host "Enter SQL Server password for $username" -AsSecureString
$password = [Runtime.InteropServices.Marshal]::PtrToStringAuto(
    [Runtime.InteropServices.Marshal]::SecureStringToBSTR($securePassword)
)

tpcesimbuild.exe -S $serverName -U $username -P $password -d TPCE -s 1000
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "`nDatabase created successfully!" -ForegroundColor Green

# Clear password from memory
$password = $null
$securePassword = $null

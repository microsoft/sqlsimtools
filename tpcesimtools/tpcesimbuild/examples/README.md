# TPC-E Database Builder Examples

This folder contains practical PowerShell examples demonstrating various usage scenarios for `tpcesimbuild.exe`.

## Prerequisites

All examples assume:
- `tpcesimbuild.exe` is in your PATH or current directory
- The `sql/` folder is in the same directory as the executable (or use `-buildscripts` parameter)
- ODBC Driver 18 for SQL Server is installed
- Set `TPC_EGEN_INPUT` to the separately licensed EGen 1.14.0 kit's `flat_in`
- Select an authorized disposable target; these examples are not automatic tests

The minimum/default customer count is now 1,000 in units of 1,000. Examples use
default `-egen-scale 500` and `-egen-days 300`; the runner must match these
settings. Dataset size depends on scale/history, not the old synthetic estimates.
The performance setup presets are Small=1,000, Medium=2,000, Large=5,000 customers.
Old synthetic datasets cannot be reused.

## Examples Overview

| # | Example | Description | Use Case |
|---|---------|-------------|----------|
| 00 | [Minimal with Defaults](00-minimal-defaults.ps1) | Uses all defaults (localhost/TPCE/1000); EGen input required | Basic setup |
| 01 | [Basic Local SQL Server](01-basic-local-sql-server.ps1) | Minimal configuration with defaults | Quick testing |
| 02 | [Custom Scale and Database](02-custom-scale-and-database.ps1) | Custom database name and scale factor | Production-like testing |
| 03 | [Parallel Loading](03-parallel-loading.ps1) | Multi-threaded loading for speed | Large databases |
| 04 | [Drop and Recreate](04-drop-and-recreate.ps1) | Reset existing database | Test automation |
| 05 | [SQL Authentication](05-sql-authentication.ps1) | SQL Server username/password | Non-Windows environments |
| 06 | [Generate Script Only](06-generate-script-only.ps1) | Create DDL script without loading | Custom deployments |
| 07 | [Use Existing Database](07-use-existing-database.ps1) | Populate pre-created database | Azure SQL/Fabric |
| 08 | [Azure SQL - Entra Interactive](08-azure-sql-entra-interactive.ps1) | Browser-based authentication | Development |
| 09 | [Azure SQL - Access Token](09-azure-sql-access-token.ps1) | Non-interactive authentication | CI/CD pipelines |
| 10 | [Fabric SQL Database](10-fabric-sql-database.ps1) | Microsoft Fabric SQL endpoint | Cloud analytics |
| 11 | [Managed Identity](11-managed-identity.ps1) | System/User-assigned MI | Azure VMs, containers |
| 12 | [Custom SQL Scripts Path](12-custom-sql-scripts-path.ps1) | Custom stored procedure location | Network shares |

## Quick Start

1. **Choose an example** that matches your scenario
2. **Review prerequisites** at the top of the script
3. **Customize parameters** (server name, database name, etc.)
4. **Run the script**:
   ```powershell
   .\examples\01-basic-local-sql-server.ps1
   ```

## Common Parameters

| Parameter | Description | Default |
|-----------|-------------|---------|
| `-S <server>` | SQL Server name | localhost |
| `-d <database>` | Database name | TPCE |
| `-E` | Windows Authentication | None |
| `-A` | Microsoft Entra auth | None |
| `-T <token>` | Access token | None |
| `-U <user>` | SQL username | None |
| `-P <pass>` | SQL password | None |
| `-s <customers>` | Customers in multiples of 1000 | 1000 |
| `-egen-input <path>` | Licensed kit's `flat_in` | `TPC_EGEN_INPUT` |
| `-egen-scale <number>` | Customers per tpsE; match runner | 500 |
| `-egen-days <number>` | Initial-history workdays; match runner | 300 |
| `-n <threads>` | Parallel threads | 1 |
| `-drop` | Drop existing database | None |
| `-use-existing` | Use existing database | None |
| `-buildscripts` | SQL scripts path | sql/ |

## Tips

### For Development
- Use 1,000 customers for the minimum dataset; history settings also affect size
- Enable verbose mode with `-v` for troubleshooting
- Use `-drop` to reset databases quickly

### For Performance Testing
- Use scale factors that match production size
- Enable parallel loading with `-n 8` or `-n 16`
- Measure build times for capacity planning

### For Azure SQL / Fabric
- Always pre-create the database
- Always use `-use-existing`
- Use `-A` for interactive or `-T` for automation
- Expect 3-5x slower build times vs. on-premises

### For CI/CD
- Use access tokens (`-T`) instead of passwords
- Store connection strings in secure vaults
- Use `-generate-script` for review processes
- Automate with PowerShell or Azure DevOps

## Getting Help

- Full documentation: [tpcesimbuild.md](../tpcesimbuild.md)
- Command reference: `tpcesimbuild.exe -h`
- Troubleshooting: See [tpcesimbuild.md - Troubleshooting](../tpcesimbuild.md#troubleshooting)

## Contributing

Have a useful example? Submit a pull request with:
- Clear use case description
- Commented code explaining each step
- Prerequisites section
- Test verification steps

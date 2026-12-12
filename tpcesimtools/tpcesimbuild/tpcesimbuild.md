# TPC-E Database Builder (tpcesimbuild) v1.0

**Source-only checkout:** imported stored-procedure scripts are excluded.
Build and run offline tests first; live setup requires original replacements
supplied with `-buildscripts`. Missing scripts are rejected before connecting or
changing a database. See [FRESH-START.md](../FRESH-START.md).

User Manual for TPC-E Database Builder (tpcesimbuild).

**⚠️ Important:** tpcesimbuild creates a **TPC-E-inspired database schema** for testing and benchmarking purposes. It is **NOT a TPC-E compliant implementation** and cannot be used for official TPC-E benchmark submissions.

**Evaluation only:** Candidate platform is Windows x64. Historical measurements
are not fresh validation. Packaging is blocked pending
[redistribution review](../README.md#redistribution-status).
Use only an authorized disposable test database. The default refuses an existing
name; `-drop -d <name>` explicitly destroys it. `-use-existing` requires an empty
database and never deletes objects. System database targets are rejected.

**EGen migration:** Data now comes from the separately licensed TPC-E EGen
1.14.0 generators, not the historical synthetic loader. Source builds require
`.\build.ps1 -EGenRoot 'C:\TPC-E'`. At runtime use `-egen-input <kit-flat_in>`
or `TPC_EGEN_INPUT`. `-s` is the customer count (minimum/default 1,000; multiples
of 1,000), distinct from `-egen-scale` customers/tpsE (default 500).
`-egen-days` selects initial trade-history workdays (default 300). Use the same
settings in `tpcesim`, and build a fresh disposable fixture. Historical
500-customer examples, size estimates, and measurements below describe the old
loader and are not valid EGen guidance or fresh acceptance evidence. See
[EGen architecture](../README.md#egen-architecture).

**How This Tool Was Built:**
Tool development used GitHub Copilot in VS Code, orchestrated by Bob Ward. Imported SQL has separate Benchmark Kit provenance; redistribution permission has not been established.

## Table of Contents

- [Overview](#overview)
- [Prerequisites](#prerequisites)
  - [Required Software](#required-software)
  - [Required Permissions](#required-permissions)
- [Getting Started](#getting-started)
  - [Download the Executable](#download-the-executable)
  - [Quick Start Example](#quick-start-example)
  - [Basic Workflow](#basic-workflow)
- [Command Reference](#command-reference)
  - [Connection Options](#connection-options)
  - [Database Options](#database-options)
  - [Output Options](#output-options)
  - [Scale Factor Guidelines](#scale-factor-guidelines)
- [Usage Examples](#usage-examples)
- [Using Microsoft Entra Authentication](#using-microsoft-entra-authentication)
  - [Method 1: Interactive Authentication (-A)](#method-1-interactive-authentication--a)
  - [Method 2: Managed Identity Authentication (-A ActiveDirectoryMsi)](#method-2-managed-identity-authentication--a-activedirectorymsi)
  - [Method 3: Access Token Authentication (-T)](#method-3-access-token-authentication--t)
- [Understanding Output](#understanding-output)
  - [Build Phases](#build-phases)
  - [Performance Optimizations](#performance-optimizations)
  - [Exit Codes](#exit-codes)
- [TPC-E Schema Overview](#tpc-e-schema-overview)
- [Troubleshooting](#troubleshooting)
  - [Connection Issues](#connection-issues)
  - [Authentication Issues](#authentication-issues)
  - [Build Issues](#build-issues)
  - [Performance Issues](#performance-issues)
  - [Data Validation Issues](#data-validation-issues)
- [Best Practices](#best-practices)
  - [For Development/Testing](#for-developmenttesting)
  - [For Performance Testing](#for-performance-testing)
  - [For Azure SQL Database](#for-azure-sql-database)
  - [For Microsoft Fabric SQL Database](#for-microsoft-fabric-sql-database)
  - [For Production Benchmarking](#for-production-benchmarking)
- [Security Considerations](#security-considerations)
- [Getting Help](#getting-help)
- [Appendix: Technical Details](#appendix-technical-details)

## Overview

**tpcesimbuild** is a high-performance database builder that simulates the TPC-E benchmark schema and data generation for SQL Server and Azure SQL Database. It generates realistic financial trading data similar to the TPC-E specification and loads it using optimized bulk operations.

**Note:** This tool is not an official TPC-E benchmark implementation. It creates a TPC-E-like database schema and generates representative data for testing and development purposes.

### Key Features

- **TPC-E-Inspired Schema**: Creates the 33 EGen workload tables and a dataset-compatibility marker, without a conformance claim
- **EGen Data Generation**: Official EGen 1.14.0 generators, with typed BCP mappings for all 33 tables
- **High-Performance Loading**: BCP (Bulk Copy Program) for fast data insertion
- **Setup Concurrency**: Index/FK finalization can be parallel; EGen loading preserves generator order
- **Multi-Platform Support**: Works with SQL Server, Azure SQL Database, and Microsoft Fabric SQL Database
- **Multiple Authentication Methods**: Windows Auth, SQL Auth, Microsoft Entra (Interactive & Managed Identity), Access Tokens
- **Scalable**: Supports 1,000 to 50,000 customers in units of 1,000; history size also depends on EGen scale and days
- **Index Impact Testing**: Use `-noindex` to create heap-only databases for demonstrating 11x performance differences

### What is TPC-E?

TPC-E is a benchmark that simulates an online transaction processing (OLTP) workload of a brokerage firm. It includes:
- Customer accounts and trades
- Securities and market data
- Financial transactions and holdings
- Realistic data distributions and temporal characteristics

## Prerequisites

### Required Software

**Windows:**
- Windows 10/11 or Windows Server 2019+
- ODBC Driver 18 for SQL Server
  - Download: https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server
  - Verify installation: `Get-OdbcDriver` in PowerShell

**SQL Server Options:**

**Option A: SQL Server (On-Premises)**
- SQL Server 2019 or later recommended
- SQL Server 2025 RTM tested and supported
- Required features: Database Engine
- Installation guide: https://learn.microsoft.com/en-us/sql/database-engine/install-windows/install-sql-server

**Option B: Azure SQL Database**
- Azure SQL Database (PaaS)
- Service tiers: Basic, Standard, General Purpose, Business Critical, Hyperscale
- Creation guide: https://learn.microsoft.com/en-us/azure/azure-sql/database/single-database-create-quickstart
- Authentication: Microsoft Entra (`-A`), Access Token (`-T`)
- Server format: `xxx.database.windows.net`
- **Required parameters**: `-d <database-name>` and `-use-existing`
- Note: Database must be pre-created (tpcesimbuild cannot create Azure SQL databases)

**Option C: Azure SQL Managed Instance**
- Fully managed SQL Server instance
- Creation guide: https://learn.microsoft.com/en-us/azure/azure-sql/managed-instance/instance-create-quickstart

**Option D: Microsoft Fabric SQL Database**
- **SQL Database in Fabric** (Fully managed database service in Microsoft Fabric)
- Create: Microsoft Fabric Portal → Create → SQL Database
- Guide: https://learn.microsoft.com/en-us/fabric/database/sql/create
- Authentication: Microsoft Entra (`-A`), Access Token (`-T`)
- Server format: `xxx.fabric.microsoft.com` or `xxx.msit-database.fabric.microsoft.com`
- **Required parameters**: `-d <database-name>` and `-use-existing`
- Note: Database must be pre-created (tpcesimbuild cannot create Fabric databases)
- Supports parallel operations with automatic throttling protection

### Required Permissions

**For SQL Server:**
- `CREATE DATABASE` permission (for new databases)
- `dbcreator` server role (recommended)
- `db_owner` database role (if using `-use-existing`)

**For Azure SQL Database:**
- Pre-create the database in Azure Portal
- `db_owner` role on the target database
- **Required parameters**: `-d <database-name>` and `-use-existing`
- Authentication: Microsoft Entra (`-A`), Access Token (`-T`)
- **Not supported**: `-drop` parameter (cannot drop/create Azure SQL databases)

**For Microsoft Fabric SQL Database:**
- Pre-create the database in Fabric Portal
- Appropriate permissions on the target database
- **Required parameters**: `-d <database-name>` and `-use-existing`
- Authentication: Microsoft Entra (`-A`), Access Token (`-T`)
- **Not supported**: `-drop` parameter (cannot drop/create Fabric databases), SQL Authentication (`-U`/`-P`)

## Getting Started

### Download the Executable

- Download `tpcesimbuild.exe` from the release package
- **Important:** Also download the `sql/` folder (contains stored procedure scripts)
- No compilation needed (statically linked, portable)

### Required File Structure

The executable requires the following structure:

```
tpcesimbuild/
├── tpcesimbuild.exe          # Main executable
└── sql/                      # Required: Stored procedure scripts
    ├── BrokerVolume.sql
    ├── CustomerPosition.sql
    ├── DataMaintenance.sql
    ├── Get_Next_T_ID.sql     # Helper procedure
    ├── MarketFeed.sql
    ├── MarketWatch.sql
    ├── SecurityDetail.sql
    ├── TradeLookup.sql
    ├── TradeOrder.sql
    ├── TradeResult.sql
    ├── TradeStatus.sql
    └── TradeUpdate.sql
```

**Note:** The `sql/` folder must be in the same directory as `tpcesimbuild.exe` or in the current working directory when running the executable. You can specify a different location using the `-buildscripts <path>` parameter.

**Important:** You must use the SQL stored procedure scripts provided with tpcesimbuild. These scripts are specifically designed for the TPC-E schema and data structures created by this tool.

### Quick Start Example

1. **Open PowerShell**

2. **Navigate to tpcesimbuild directory:**
   ```powershell
   cd C:\path\to\tpcesimbuild
   ```

3. **Verify the sql folder exists:**
   ```powershell
   # Should show 12 .sql files
   Get-ChildItem sql\*.sql
   ```

4. **Run your first build:**
   ```powershell
   # Uses all defaults: server=localhost, database=TPCE, scale=500
   .\tpcesimbuild.exe -E
   ```

   This minimal command:
   - Connects to **localhost** (default server)
   - Creates database **TPCE** (default database name)
   - Generates **500 customers** (minimum scale factor)
   - Uses **Windows Authentication** (-E)
   - Loads data sequentially (single thread)

5. **View help for all options:**
   ```powershell
   .\tpcesimbuild.exe -h
   ```

### Basic Workflow

1. **Specify Server and Database:**
   - `-S` for server name (e.g., `-S localhost` or `-S myserver.database.windows.net`)
   - `-d` for database name (e.g., `-d TPCE`)

2. **Choose Authentication Method:**
   - `-E` for Windows Authentication (SQL Server)
   - `-A` for Microsoft Entra Interactive Authentication (Azure SQL)
   - `-A ActiveDirectoryMsi` for Managed Identity (Azure VMs, Azure Functions, etc.)
   - `-U` and `-P` for SQL Authentication
   - `-T` for access token

3. **Set Scale Factor:**
   - `-s` for number of customers (500 to 100,000)
   - Determines database size (500 customers ≈ 250 MB)

4. **Optional Parameters:**
   - `-drop` to drop existing database before creating (SQL Server only - not supported for Azure SQL Database or Fabric)
   - `-use-existing` to use an existing database (required for Azure SQL Database and Fabric)
   - `-n <threads>` to control parallel operations (default: 1 for sequential, recommended: 8-16 for parallel)
   - `-v` for verbose output

## Command Reference

**Note:** Spaces after parameters are optional (e.g., `-S server` or `-Sserver`).

### Connection Options

**Choose one connection method:**

#### Method 1: Full Connection String

| Parameter | Description | Example |
|-----------|-------------|---------|
| `-c <connection_string>` | Full ODBC connection string | `-c "Driver={ODBC Driver 18 for SQL Server};Server=localhost;..."` |

#### Method 2: Build Connection String

| Parameter | Description | Example |
|-----------|-------------|---------|
| `-S <server>` | SQL Server name or address (required) | `-S localhost`<br>`-S myserver.database.windows.net` |

**Choose one authentication method:**

| Parameter | Description | Example |
|-----------|-------------|---------|
| `-E` | Windows Integrated Authentication | `-E` |
| `-A [type]` | Microsoft Entra Authentication<br>Types:<br>• `ActiveDirectoryInteractive` (default) - prompts for login<br>• `ActiveDirectoryMsi` - uses managed identity<br><br>**Managed Identity:**<br>• System-assigned: `-A ActiveDirectoryMsi`<br>• User-assigned: `-A ActiveDirectoryMsi -U <client_id>` | `-A`<br>`-A ActiveDirectoryInteractive`<br>`-A ActiveDirectoryMsi`<br>`-A ActiveDirectoryMsi -U abc123...` |
| `-T <token>` | Access token authentication | `-T $token` |
| `-U <username>`<br>`-P <password>` | **SQL Authentication:** SQL Server username and password<br>**OR**<br>**User-assigned MI:** Client ID (use with `-A ActiveDirectoryMsi`) | **SQL Auth:**<br>`-U myuser -P mypass`<br><br>**User-assigned MI:**<br>`-A ActiveDirectoryMsi -U <client_id>` |

### Build Options

> **Note:** All build options are optional and have defaults. Minimal command: `tpcesimbuild -S localhost -E`

| Parameter | Description | Example |
|-----------|-------------|------|
| `-d <database>` | Database name to create/use (default: TPCE)<br>Database created if `-use-existing` not specified<br>**Required** for Azure SQL Database and SQL database in Fabric | `-d TPCE` |
| `-s <customers>` | EGen customer count; multiples of 1000<br>Range: 1000-50000 (default: 1000) | `-s 1000` |
| `-egen-input <path>` | Licensed EGen 1.14.0 `flat_in` directory; alternatively `TPC_EGEN_INPUT` | `-egen-input 'C:\TPC-E\flat_in'` |
| `-egen-scale <number>` | Customers per tpsE; range 1-1000000 (default: 500); match runner | `-egen-scale 500` |
| `-egen-days <number>` | Initial trade-history workdays; range 1-3650 (default: 300); match runner | `-egen-days 300` |
| `-n <threads>` | Number of threads for parallel operations<br>Range: 1-1024 (default: 1)<br>Use 1 for sequential, 8-16 for typical workloads | `-n 1` (sequential)<br>`-n 8` (parallel) |
| `-drop` | **Destructive opt-in**: drop and recreate the explicitly named `-d` database<br>Default refuses existing databases; system targets are rejected<br>**Not allowed** for Azure SQL Database and SQL database in Fabric | `-d disposable_fixture -drop` |
| `-noindex` | Skip all indexes and foreign keys (creates heap tables)<br>All 34 tables created as heaps with no clustered or non-clustered indexes<br>Useful for demonstrating index impact on performance | `-noindex` |
| `-use-existing` | Use an existing **empty** database; never deletes objects<br>Refuses user objects or unverifiable metadata; `-c` must connect to the named target<br>**Required** for Azure SQL Database, SQL database in Fabric, and token builds<br>**Important:** Database must have snapshot isolation enabled (see below) | `-use-existing` |
| `-buildscripts <path>` | Path to SQL stored procedure scripts (default: `sql/`)<br>Use absolute or relative path<br>**Must use the SQL scripts provided with tpcesimbuild** | `-buildscripts C:\Scripts\sql`<br>`-buildscripts ../sql` |

### Connection Behavior: With and Without `-use-existing`

The `-use-existing` flag changes how tpcesimbuild connects to SQL Server:

**Without `-use-existing` (default):**
- Connects to `master` database first
- Creates the target database (specified by `-d`)
- Refuses an existing name unless `-drop` and an explicit `-d` authorize destruction
- Switches to the new database to create schema and load data
- Requires `CREATE DATABASE` permission or `dbcreator` server role

**With `-use-existing`:**
- Connects directly to the target database (specified by `-d`)
- Assumes database already exists
- Refuses existing user objects; no tables, foreign keys, sequences, or procedures are removed
- Verifies the connected database matches the target and metadata is visible
- Requires `db_owner` role on the target database
- **Required** for Azure SQL Database and Fabric (they don't support programmatic database creation)

### Database Requirements for `-use-existing`

The target must be an empty disposable fixture. If a prior build failed partway,
inspect and explicitly clean up that fixture before retrying. This flag is not a
reset option. Metadata query failures stop the build before schema creation.

When using `-use-existing`, the database must have snapshot isolation enabled before running tpcesimbuild. This is required for TPC-E stored procedures to execute correctly.

**For SQL Server (run these commands first):**
```sql
ALTER DATABASE [YourDatabaseName] SET ALLOW_SNAPSHOT_ISOLATION ON;
ALTER DATABASE [YourDatabaseName] SET READ_COMMITTED_SNAPSHOT ON;
```

**For Azure SQL Database and Fabric:**
- Snapshot isolation is enabled by default
- No manual configuration needed

**Why required:**
- TPC-E stored procedures use SNAPSHOT isolation level for some transactions
- READ_COMMITTED_SNAPSHOT reduces blocking and improves concurrency
- Automatically configured when creating new databases (without `-use-existing`)

### Output Options

| Parameter | Description |
|-----------|-------------|
| `-o <file>` | Write all output to file |
| `-json` | Output build results in JSON format (useful for automation) |
| `-v` | Verbose mode - show detailed execution information including command line (with sensitive parameters redacted) |
| `-h`, `-?`, `--help` | Show help message (default if no parameters specified) |
| `-generate-script <file>` | Generate database creation script instead of building (SQL Server with filegroups)<br>Note: Only generates CREATE DATABASE script - does not create tables or load data |

### Timestamped Output

All timestamped messages follow the format: `YYYY-MM-DD HH:MM:SS.mmm | message`

- Phase markers and progress messages include timestamps
- Error messages are always timestamped for troubleshooting
- When verbose mode (`-v`) is enabled, the command line is displayed with sensitive parameters (`-T`, `-P`) redacted

### JSON Output Format

When using `-json`, build results are output in JSON format for automation and scripting:

```json
{
  "version": "1.0",
  "start_time": "2026-01-21T22:15:30.123",
  "end_time": "2026-01-21T22:15:48.456",
  "success": true,
  "configuration": {
    "database": "TPCE",
    "scale_factor": 500,
    "threads": 8,
    "server_edition": "Developer Edition (64-bit)"
  },
  "timing": {
    "total_seconds": 18,
    "phases": {}
  },
  "tables": {
    "ACCOUNT_PERMISSION": 500,
    "CUSTOMER": 500,
    "TRADE": 1250000,
    ...
  },
  "database_size": {
    "total_consumed_mb": 251,
    "data_used_mb": 230,
    "data_allocated_mb": 700,
    "log_used_mb": 21,
    "log_allocated_mb": 100
  },
  "errors": {
    "total": 0,
    "list": []
  }
}
```

**Key fields:**
- `version`: tpcesimbuild version (e.g., "1.0")
- `success`: Boolean indicating if the build completed successfully
- `configuration`: Build parameters used
- `timing.total_seconds`: Total build duration in seconds
- `tables`: Row counts for each TPC-E table
- `database_size.total_consumed_mb`: Final database size in megabytes (consumed space)
- `database_size.data_used_mb`: Data file used space
- `database_size.data_allocated_mb`: Data file allocated space
- `database_size.log_used_mb`: Log file used space
- `database_size.log_allocated_mb`: Log file allocated space
- `errors.total`: Total error count
- `errors.list`: Array of error objects, each with `type`, `timestamp`, and `message` fields

### Scale Factor Guidelines

| Customers | Trades | Data Size (Consumed) | Data Size (Allocated)** | Log Size** | Build Time* | Use Case |
|-----------|--------|---------------------|------------------------|-----------|-------------|----------|
| 500 | 1.25M | 250 MB | 700 MB | 100 MB | ~10 sec | Development, testing |
| 1,000 | 2.5M | 500 MB | 1,400 MB | 200 MB | ~20 sec | Small workload testing |
| 5,000 | 12.5M | 2.5 GB | 7 GB | 1 GB | ~2 min | Medium workload |
| 10,000 | 25M | 5 GB | 14 GB | 2 GB | ~4 min | Performance testing |
| 50,000 | 125M | 25 GB | 70 GB | 10 GB | ~20 min | Large-scale testing |
| 100,000 | 250M | 50 GB | 140 GB | 20 GB | ~40 min | Enterprise benchmark |

*Approximate times on modern hardware with SSD storage and 8 parallel threads (`-n 8`)

**For SQL Server with filegroups. Azure SQL Database and Fabric automatically manage file sizing.

### Sample Build Times

Build times vary based on hardware, network latency, and storage performance. The following are actual measured build times using 8 parallel threads (`-n 8`):

**SQL Server localhost (Windows 11, NVMe SSD, 32GB RAM):**

| Database | Scale Factor | Build Time | Database Size |
|----------|-------------|------------|---------------|
| tpce_500 | 500 customers | 10 sec | 251 MB |
| tpce_1000 | 1,000 customers | 17 sec | 472 MB |
| tpce_5000 | 5,000 customers | 117 sec | 2.18 GB |

*Tested January 2026 with SQL Server Developer Edition on localhost. Windows authentication (`-E`) with 8 parallel loading threads (`-n 8`).*

**Azure SQL Database Hyperscale (same-region Azure VM, East US):**

| Database | Scale Factor | vCores | Build Time | Database Size |
|----------|-------------|--------|------------|---------------|
| tpce_500 | 500 customers | 8 | 14 sec | 244 MB |
| tpce_1000 | 1,000 customers | 16 | 24 sec | 464 MB |
| tpce_5000 | 5,000 customers | 32 | 114 sec | 2.18 GB |

*Tested January 2026 with tpcesimbuild running on Azure VM (East US) connected to Azure SQL Hyperscale in the same region. Token authentication (`-T`) used with 8 parallel loading threads (`-n 8`).*

> **Note:** For optimal build performance, run tpcesimbuild from an Azure VM in the same region as the database to minimize network latency.

### Understanding Database Sizing

**Data Size (Consumed):** Actual space used by tables, indexes, and data after the build completes. This is what you see in database properties as "Used Space" and what Azure SQL Database charges for.

**Data Size (Allocated):** Total space reserved for the database files on SQL Server. Files are pre-sized during creation to avoid frequent auto-growth operations. Allocated size is typically 2.8x the consumed size to allow for:
- Future data growth
- Index reorganization and maintenance
- Transaction log operations requiring temporary space

**Log Size:** Transaction log file size. Set to SIMPLE recovery model during build to minimize log usage, then restored to FULL after completion.

**Azure SQL Database and Fabric:** These platforms manage file allocation automatically. You only see and pay for consumed space. Choose a service tier/SKU that accommodates the consumed size plus growth.

### Disk Space Requirements

When planning storage capacity, consider:

| Component | Size Formula | Example (500 customers) |
|-----------|--------------|------------------------|
| Data files (allocated) | Scale factor × 1.4 MB per customer | 700 MB |
| Transaction log | 20% of data allocated | 100 MB |
| Temp space (during build) | 40% of data consumed | 100 MB |
| **Total required** | **Data + Log + Temp** | **900 MB** |

**Recommendation:** Allocate 2x the total required size for comfortable margin (e.g., 2 GB free space for 500 customer build).

**For larger scale factors:**
- 10,000 customers: 16 GB required → Recommend 32 GB free
- 50,000 customers: 80 GB required → Recommend 160 GB free
- 100,000 customers: 160 GB required → Recommend 320 GB free

## Script Generation

The `-generate-script` option creates a `CREATE DATABASE` script with optimized filegroup layout instead of building the database directly. This is useful for:

- **Custom file locations**: Modify the script to place data files on specific drives
- **Custom sizing**: Adjust initial sizes and growth increments
- **Multiple data files**: Add additional files to filegroups for parallelism
- **Review before execution**: Inspect the database structure before creating it

### What Gets Generated

The script creates a database with **4 filegroups** optimized for TPC-E workload characteristics:

1. **PRIMARY** (10% of data) - System tables and metadata
2. **fixed_fg** (15% of data) - Reference data that rarely changes (exchanges, industries, status types)
3. **scaling_fg** (35% of data) - Data that scales with customers (companies, securities, customers, accounts)
4. **growing_fg** (40% of data) - Transactional data that grows over time (trades, holdings, history)

### Example Output

```sql
CREATE DATABASE [TPCE]
ON PRIMARY
(
    NAME = 'TPCE_Data',
    FILENAME = 'C:\SQLData\TPCE_Data.mdf',
    SIZE = 50MB,
    FILEGROWTH = 25MB
),
FILEGROUP fixed_fg
(
    NAME = 'TPCE_Fixed',
    FILENAME = 'C:\SQLData\TPCE_Fixed.ndf',
    SIZE = 75MB,
    FILEGROWTH = 37MB
),
FILEGROUP scaling_fg
(
    NAME = 'TPCE_Scaling',
    FILENAME = 'C:\SQLData\TPCE_Scaling.ndf',
    SIZE = 175MB,
    FILEGROWTH = 87MB
),
FILEGROUP growing_fg
(
    NAME = 'TPCE_Growing',
    FILENAME = 'C:\SQLData\TPCE_Growing.ndf',
    SIZE = 200MB,
    FILEGROWTH = 100MB
)
LOG ON
(
    NAME = 'TPCE_Log',
    FILENAME = 'C:\SQLData\TPCE_Log.ldf',
    SIZE = 128MB,
    FILEGROWTH = 64MB
);
GO
```

### Usage Workflow

1. **Generate the script:**
   ```powershell
   .\tpcesimbuild.exe -S localhost -E -generate-script create_tpce.sql
   ```

2. **(Optional) Customize the script** - Edit file paths, sizes, or add multiple files per filegroup

3. **Execute the script:**
   ```powershell
   sqlcmd -S localhost -E -i create_tpce.sql
   ```

4. **Populate the database:**
   ```powershell
   .\tpcesimbuild.exe -S localhost -E -d TPCE -use-existing -s 500
   ```

> **Note:** The `-generate-script` option is only for SQL Server. Azure SQL Database and Fabric do not support filegroups or `CREATE DATABASE` statements.

## Usage Examples

> **💡 Tip:** For ready-to-run PowerShell scripts covering all scenarios, see the [examples/](examples/) folder. Each example includes detailed comments, prerequisites, and best practices.

### Example 1: Minimal Command (Uses Defaults)
Create a TPC-E database using all defaults (database: TPCE, scale: 500, threads: 1):
```powershell
.\tpcesimbuild.exe -S localhost -E
```

### Example 2: Simple Local Database
Create a TPC-E database with 500 customers on local SQL Server:
```powershell
.\tpcesimbuild.exe -S localhost -d TPCE -E -s 500
```

### Example 3: Drop and Recreate
Drop existing database and create a fresh one:
```powershell
.\tpcesimbuild.exe -S localhost -d TPCE -E -s 500 -drop
```

### Example 4: Larger Database
Create a 10,000 customer database for performance testing:
```powershell
.\tpcesimbuild.exe -S localhost -d TPCE_Large -E -s 10000 -drop
```

### Example 5: SQL Authentication
Use SQL Server authentication:
```powershell
.\tpcesimbuild.exe -S localhost -d TPCE -U sqladmin -P MyPassword123 -s 500
```
Note: Command-line passwords are visible in process lists - use Windows Auth when possible

### Example 6: Generate CREATE DATABASE Script Only
Generate a SQL script file instead of building the database:
```powershell
.\tpcesimbuild.exe -S localhost -E -generate-script create_tpce.sql
```
This creates a `CREATE DATABASE` script with filegroup definitions for SQL Server. You can then execute the script and use `-use-existing` to populate the database.

### Example 7: Azure SQL Database with Entra Auth
Connect to Azure SQL Database using Microsoft Entra Interactive authentication:
```powershell
# Pre-create the database in Azure Portal first
.\tpcesimbuild.exe -S myserver.database.windows.net -d tpce -A -use-existing -s 500
```
This will open a browser window for authentication. The `-d` and `-use-existing` parameters are **required** for Azure SQL Database.

**Real example:**
```powershell
.\tpcesimbuild.exe -S sqlparityserver.database.windows.net -d tpc -A -use-existing -s 500
```

### Example 5b: Microsoft Fabric SQL Database
Connect to Microsoft Fabric SQL Database using Microsoft Entra authentication:
```powershell
# Pre-create the database in Fabric Portal first
.\tpcesimbuild.exe -S myworkspace.fabric.microsoft.com -d my-database -A -use-existing -s 500
```

**Real example with hyphenated database name:**
```powershell
.\tpcesimbuild.exe -S x6eps4xrq2xudenlfv6naeo3i4-vl5k36bzrviejfstmhxeau45uu.msit-database.fabric.microsoft.com -d tpce-be83620c-541d-409b-b2e0-fe6b5a54c152 -A -use-existing -s 500
```

Fabric SQL Database requires Microsoft Entra authentication (no SQL authentication support). The `-d` and `-use-existing` parameters are **required**.

### Example 8: Azure SQL with Managed Identity

**System-Assigned Managed Identity:**
Use managed identity from an Azure VM, App Service, or Container Instance:
```powershell
.\tpcesimbuild.exe -S myserver.database.windows.net -d TPCE -A ActiveDirectoryMsi -use-existing -s 500
```

**User-Assigned Managed Identity:**
Specify the client ID of the user-assigned managed identity:
```powershell
.\tpcesimbuild.exe -S myserver.database.windows.net -d TPCE -A ActiveDirectoryMsi -U <client_id> -use-existing -s 500
```

> **Note:** The client ID can be found in the Azure Portal under the managed identity's properties (Object/Principal ID).

### Example 9: Access Token Authentication
Use a pre-acquired Microsoft Entra access token for Azure SQL Database or Fabric:
```powershell
# Acquire token using Azure CLI
$token = az account get-access-token --resource https://database.windows.net/ --query accessToken -o tsv

# Azure SQL Database
.\tpcesimbuild.exe -S sqlparityserver.database.windows.net -d tpc -T $token -use-existing -s 500

# Fabric SQL Database
.\tpcesimbuild.exe -S myworkspace.fabric.microsoft.com -d my-database -T $token -use-existing -s 500
```

**Combined example (one-liner):**
```powershell
# Use token with tpcesimbuild
.\tpcesimbuild.exe -S myserver.database.windows.net -d TPCE -T $token -use-existing -s 500
```

### Example 10: Verbose Mode for Debugging
See detailed execution information:
```powershell
.\tpcesimbuild.exe -S localhost -d TPCE -E -s 500 -v
```

### Example 11: Thread Configuration
Control parallel operations with the `-n` parameter:
```powershell
# Sequential loading (1 thread) - default
.\tpcesimbuild.exe -S localhost -d TPCE -E -s 500

# Or explicitly specify sequential
.\tpcesimbuild.exe -S localhost -d TPCE -E -s 500 -n 1

# Parallel loading with 8 threads (recommended)
.\tpcesimbuild.exe -S localhost -d TPCE -E -s 500 -n 8

# High-performance parallel loading with 16 threads
.\tpcesimbuild.exe -S localhost -d TPCE -E -s 5000 -n 16
```

### Example 12: Custom SQL Scripts Location
Specify a different location for SQL stored procedure scripts:
```powershell
# Use absolute path
.\tpcesimbuild.exe -S localhost -E -d TPCE -s 500 -buildscripts "C:\CustomPath\sql"

# Use relative path
.\tpcesimbuild.exe -S localhost -E -d TPCE -s 500 -buildscripts "..\shared\sql"

# Different folder name
.\tpcesimbuild.exe -S localhost -E -d TPCE -s 500 -buildscripts "stored_procedures"
```
**Note:** The SQL scripts must be the ones provided with tpcesimbuild. Do not use custom or modified scripts.

### Example 13: Remote Server
Connect to a remote SQL Server:
```powershell
# Remote server with Windows Auth
.\tpcesimbuild.exe -S SERVER01 -d TPCE -E -s 1000

# Remote server with SQL Auth
.\tpcesimbuild.exe -S 192.168.1.100 -d TPCE -U sa -P Password123 -s 1000

# Custom port (non-default 1433)
.\tpcesimbuild.exe -S SERVER01,1435 -d TPCE -E -s 1000
```

## Connection String Examples for Common Scenarios

This section provides ready-to-use connection string examples for various scenarios. You can use these with the `-c` parameter or build them using individual parameters.

### Local SQL Server Development

```powershell
# Windows Authentication (most common for local dev)
.	pcesimbuild.exe -S localhost -E -d TPCE -s 500

# SQL Authentication
.	pcesimbuild.exe -S localhost -U sa -P YourPassword -d TPCE -s 500

# Named instance
.	pcesimbuild.exe -S localhost\SQLEXPRESS -E -d TPCE -s 500

# Custom port
.	pcesimbuild.exe -S localhost,1435 -E -d TPCE -s 500
```

### Remote SQL Server

```powershell
# Windows Authentication (requires domain or trust relationship)
.	pcesimbuild.exe -S SERVER01 -E -d TPCE -s 1000

# SQL Authentication
.	pcesimbuild.exe -S 192.168.1.100 -U sqladmin -P Password123 -d TPCE -s 1000

# Full connection string with encryption
.	pcesimbuild.exe -c "Driver={ODBC Driver 18 for SQL Server};Server=SERVER01;Database=TPCE;Trusted_Connection=Yes;Encrypt=Yes;TrustServerCertificate=Yes"
```

### Azure SQL Database

```powershell
# Microsoft Entra Interactive (prompts for login in browser)
.	pcesimbuild.exe -S myserver.database.windows.net -d tpce -A -use-existing -s 500

# Microsoft Entra with full connection string
.	pcesimbuild.exe -c "Driver={ODBC Driver 18 for SQL Server};Server=myserver.database.windows.net;Database=tpce;Authentication=ActiveDirectoryInteractive;Encrypt=Yes" -use-existing -s 500

# Access token (from Azure CLI)
$token = az account get-access-token --resource https://database.windows.net/ --query accessToken -o tsv
.	pcesimbuild.exe -S myserver.database.windows.net -d tpce -T $token -use-existing -s 500

# System-assigned managed identity (from Azure VM)
.	pcesimbuild.exe -S myserver.database.windows.net -d tpce -A ActiveDirectoryMsi -use-existing -s 500

# User-assigned managed identity
.	pcesimbuild.exe -S myserver.database.windows.net -d tpce -A ActiveDirectoryMsi -U <client-id> -use-existing -s 500
```

### Azure SQL Managed Instance

```powershell
# Public endpoint with Entra authentication
.	pcesimbuild.exe -S myinstance.public.abc123.database.windows.net,3342 -d TPCE -A -use-existing -s 1000

# Private endpoint (from within VNet)
.	pcesimbuild.exe -S myinstance.abc123.database.windows.net -d TPCE -A -use-existing -s 1000
```

### Microsoft Fabric SQL Database

```powershell
# Standard Fabric workspace
.	pcesimbuild.exe -S myworkspace.fabric.microsoft.com -d my-database -A -use-existing -s 500

# MSIT Fabric (internal Microsoft)
.	pcesimbuild.exe -S x6eps4xrq2xudenlfv6naeo3i4-vl5k36bzrviejfstmhxeau45uu.msit-database.fabric.microsoft.com -d tpce-be83620c-541d-409b-b2e0-fe6b5a54c152 -A -use-existing -s 500

# With access token
$token = az account get-access-token --resource https://database.fabric.microsoft.com/ --query accessToken -o tsv
.	pcesimbuild.exe -S myworkspace.fabric.microsoft.com -d my-database -T $token -use-existing -s 500
```

### CI/CD Pipeline Examples

```powershell
# GitHub Actions / Azure DevOps with service principal
$token = az account get-access-token --resource https://database.windows.net/ --query accessToken -o tsv
.	pcesimbuild.exe -S $env:SQL_SERVER -d $env:DATABASE_NAME -T $token -use-existing -s 500

# Docker container with SQL Server
.	pcesimbuild.exe -S localhost,1433 -U sa -P $env:SA_PASSWORD -d TPCE -s 500
```

### Troubleshooting Connection Strings

```powershell
# Test connection with verbose output
.	pcesimbuild.exe -S myserver.database.windows.net -d tpce -A -use-existing -s 500 -v

# Use full connection string for advanced scenarios
# Example: Custom timeout, encryption settings
.	pcesimbuild.exe -c "Driver={ODBC Driver 18 for SQL Server};Server=myserver.database.windows.net;Database=tpce;Authentication=ActiveDirectoryInteractive;Encrypt=Yes;Connection Timeout=60" -use-existing -s 500
```

### Connection String Tips

- **Azure SQL:** Always requires `-use-existing` and pre-created database
- **Fabric:** Requires Microsoft Entra auth (no SQL authentication)
- **Encryption:** Azure services require `Encrypt=Yes` (automatic with `-S` parameter)
- **Passwords:** Avoid `-P` in scripts; use Windows Auth, Entra, or managed identity when possible
- **Ports:** Azure SQL uses 1433 (default), Managed Instance public endpoint uses 3342
- **Connection timeout:** Default is 30 seconds; increase for slow networks

## Using Microsoft Entra Authentication

Microsoft Entra (formerly Azure Active Directory) authentication is used for connecting to Azure SQL Database, Azure SQL Managed Instance, and Microsoft Fabric SQL Database.

### Method 1: Interactive Authentication (-A)

Opens a browser window for you to sign in with your Microsoft account.

**Basic syntax:**
```powershell
.\tpcesimbuild.exe -S myserver.database.windows.net -d TPCE -A -use-existing -s 500
```

**With explicit type:**
```powershell
.\tpcesimbuild.exe -S myserver.database.windows.net -d TPCE -A ActiveDirectoryInteractive -use-existing -s 500
```

**Use cases:**
- Development and testing from your workstation
- One-time database builds
- When you have a user account with appropriate permissions

### Method 2: Managed Identity Authentication (-A ActiveDirectoryMsi)

Uses Azure Managed Identity for authentication. No credentials needed - the Azure resource's identity is used automatically.

**Supported platforms:** Azure SQL Database, Azure SQL Managed Instance

**Not supported:** Microsoft Fabric SQL Database (Fabric supports `ActiveDirectoryInteractive`, `ActiveDirectoryServicePrincipal`, and `ActiveDirectoryPassword` only)

**Basic syntax:**
```powershell
# System-assigned managed identity
.\tpcesimbuild.exe -S myserver.database.windows.net -d TPCE -A ActiveDirectoryMsi -use-existing -s 500

# User-assigned managed identity (with object/client ID)
.\tpcesimbuild.exe -S myserver.database.windows.net -d TPCE -A ActiveDirectoryMsi -U <object-id> -use-existing -s 500
```

**Use cases:**
- Running from Azure VMs with managed identity enabled
- Azure Functions or App Service with managed identity
- Automated database builds in Azure
- Production workloads requiring credential-less authentication

#### Setting Up Managed Identity (One-Time Setup)

**Step 1: Enable Managed Identity on Your Azure Resource**

For Azure VM using Azure Portal:
1. Navigate to your VM in Azure Portal
2. Go to **Identity** under Settings
3. Under **System assigned** tab, toggle **Status** to **On**
4. Click **Save**
5. Note the **Object (principal) ID** that appears

Using Azure CLI:
```bash
# Enable system-assigned identity
az vm identity assign --resource-group <resource-group> --name <vm-name>

# Get the principal ID
az vm identity show --resource-group <resource-group> --name <vm-name> --query principalId -o tsv
```

**Step 2: Grant SQL Database Permissions**

Connect to your Azure SQL Database using SSMS or Azure Data Studio with admin credentials, then run:

```sql
-- Create a user for the managed identity (use the VM/resource name)
CREATE USER [<vm-name>] FROM EXTERNAL PROVIDER;

-- Grant db_owner for database creation capabilities
ALTER ROLE db_owner ADD MEMBER [<vm-name>];

-- Verify the user was created
SELECT name, type_desc, authentication_type_desc
FROM sys.database_principals
WHERE name = '<vm-name>';
```

**Step 3: Test the Connection**

```powershell
# Test connectivity
.\tpcesimbuild.exe -S myserver.database.windows.net -d TPCE -A ActiveDirectoryMsi -use-existing -s 500 -v
```

### Method 3: Access Token Authentication (-T)

Uses a pre-acquired Microsoft Entra access token.

**Step 1: Acquire token using Azure CLI**

First, ensure you're logged in (one-time setup):
```powershell
az login
```

Then acquire the token and run tpcesimbuild:
```powershell
# Get access token for Azure SQL Database
$token = (az account get-access-token --resource https://database.windows.net/ --query accessToken -o tsv)

# Use the token with tpcesimbuild
.\tpcesimbuild.exe -S myserver.database.windows.net -d TPCE -T $token -use-existing -s 500
```

**Use cases:**
- Automated scripts that need token refresh control
- CI/CD pipelines
- Custom token caching or rotation logic
- Integration with other Azure authentication flows

**Token lifetime:**
- Access tokens are typically valid for 1 hour
- The `az` CLI session stays valid for days (until you need to re-run `az login`)
- Each call to `az account get-access-token` generates a fresh token from cached credentials

### Choosing the Right Method

| Method | Best For | Requires |
|--------|----------|----------|
| `-A` (Interactive) | Development, testing, ad-hoc builds | User account, browser access |
| `-A ActiveDirectoryMsi` | Production builds in Azure | Azure resource with managed identity |
| `-T <token>` | Automation, scripts, CI/CD | Azure CLI or custom token provider |

## Understanding Output

### Build Phases

The build process executes in three main phases with detailed sub-steps:

#### Phase 1: ODBC Driver Check
```
2026-01-21 20:24:30.216 | ======================================================================
2026-01-21 20:24:30.216 | [PHASE 1] Checking ODBC Driver Availability
2026-01-21 20:24:30.216 | ======================================================================
2026-01-21 20:24:30.217 | ODBC Driver check: OK
```
**What happens:**
- Checks for ODBC Driver 18 for SQL Server
- Verifies driver is properly installed and accessible
- Exits if driver not found (required for all operations)

#### Phase 2: Building TPC-E Database

**What happens:**

1. **Database Creation** (if not using `-use-existing`)
   - Drops existing database if `-drop` specified
   - Creates new database with optimal filegroups (SQL Server only)
   - Sets SIMPLE recovery model for bulk load performance

2. **Table Creation**
   - Creates all 34 tables with clustered primary keys
   - Tables placed on appropriate filegroups based on data characteristics
   - TRADE table PK deferred until after bulk load

3. **Reference Data Loading**
   - Loads small static tables (STATUS_TYPE, TRADE_TYPE, etc.)
   - Uses INSERT statements (small datasets)

4. **Bulk Data Generation and Loading** (parallel by default with `-n > 1`)
   - **Group 1:** Independent reference tables (COMPANY, BROKER, ZIP_CODE, etc.)
   - **Group 2:** Dependent reference tables (SECURITY, ADDRESS, etc.)
   - **Group 3:** CUSTOMER table (sequential - determines load order)
   - **Group 4:** CUSTOMER_ACCOUNT and TRADE tables (parallel)
   - **Group 5:** HOLDING table (depends on trades)
   - Uses BCP bulk copy for maximum throughput
   - Multi-threaded when `-n` > 1 (separate connections per thread)

5. **Post-Load Constraints**
   - Adds PRIMARY KEY to TRADE table
   - Adds CHECK constraints
   - Resets TRADE_ID_SEQ sequence to max(T_ID) + 1

6. **Index Creation**
   - Creates 8 non-clustered indexes
   - Parallel creation when `-n` > 1 (each index on separate connection)

7. **Foreign Key Creation**
   - Adds 11 foreign key constraints
   - Parallel creation when `-n` > 1

8. **Schema Validation**
   - Verifies all 34 tables exist
   - Checks table row counts

9. **Recovery Model Restoration**
   - Changes recovery model from SIMPLE back to FULL (SQL Server only)

**Example output:**

**Startup Banner**
```
2026-01-21 20:38:59.748 | ======================================================================
2026-01-21 20:38:59.748 | TPC-E Database Builder (tpcesimbuild) v1.0
2026-01-21 20:38:59.749 | ======================================================================
2026-01-21 20:38:59.749 | Server:       localhost
2026-01-21 20:38:59.749 | Auth:         Windows Authentication
2026-01-21 20:38:59.749 | Database:     TPCE
2026-01-21 20:38:59.749 | Scale Factor: 500 customers
2026-01-21 20:38:59.750 | Trades:       ~1250000
2026-01-21 20:38:59.750 | Drop:         YES (will drop and recreate)
2026-01-21 20:38:59.751 | ======================================================================
```

**Phase 1: ODBC Driver Check**
```
2026-01-21 20:38:59.751 | [PHASE 1] Checking ODBC Driver Availability
2026-01-21 20:38:59.751 | ======================================================================
2026-01-21 20:38:59.752 | ODBC Driver check: OK
```

**Phase 2: Building TPC-E Database**
```
2026-01-21 20:38:59.752 | ======================================================================
2026-01-21 20:38:59.752 | [PHASE 2] Building TPC-E Database
2026-01-21 20:38:59.752 | ======================================================================
2026-01-21 20:38:59.752 | Connecting to database server... Connected successfully (24 ms)
2026-01-21 20:38:59.778 | Microsoft SQL Server 2025 (RTM) - 17.0.1000.7 (X64)
2026-01-21 20:39:00.003 | Creating database 'TPCE' (Data: 700 MB, Log: 100 MB)... Done
2026-01-21 20:39:00.006 | Enabling snapshot isolation... OK
2026-01-21 20:39:00.096 | Enabling read committed snapshot... OK
2026-01-21 20:39:00.096 | Creating 34 TPC-E tables...
2026-01-21 20:39:00.096 |   [1/34] Creating STATUS_TYPE... OK
2026-01-21 20:39:00.103 |   [2/34] Creating TAXRATE... OK
  ...
2026-01-21 20:39:00.182 | All 34 tables created successfully
2026-01-21 20:39:00.183 | Setting recovery model to SIMPLE for bulk load... OK
2026-01-21 20:39:00.186 | Loading reference data...
2026-01-21 20:39:00.187 |   Loading STATUS_TYPE... OK (6 rows)
2026-01-21 20:39:00.197 |   Loading TRADE_TYPE... OK (5 rows)
  ...
2026-01-21 20:39:00.244 | Generating TPC-E data for scale factor 500...
2026-01-21 20:39:00.244 |   Customers: 500
2026-01-21 20:39:00.244 |   Accounts: ~2500
2026-01-21 20:39:00.245 |   Trades: 1250000
2026-01-21 20:39:00.245 |   Securities: 6850
2026-01-21 20:39:00.245 |   Companies: 5000
2026-01-21 20:39:00.245 |   Parallel loading: DISABLED
2026-01-21 20:39:00.245 | Generating ZIP codes...
2026-01-21 20:39:00.266 |   Inserting into ZIP_CODE: 1000 rows... OK (17 ms)
2026-01-21 20:39:00.266 | Generating addresses...
2026-01-21 20:39:00.267 |   Inserting into ADDRESS: 600 rows... OK (105 ms)
2026-01-21 20:24:31.810 | Generating customers (500)...
2026-01-21 20:24:31.814 |   Inserting into CUSTOMER: 500 rows... OK (300 ms)
2026-01-21 20:24:32.122 | Generating customer accounts...
2026-01-21 20:24:32.125 |   Inserting into CUSTOMER_ACCOUNT: 1002 rows... OK (180 ms)
2026-01-21 20:24:32.376 | Generating brokers...
2026-01-21 20:24:32.376 |   Inserting into BROKER: 100 rows... OK (10 ms)
2026-01-21 20:24:32.386 | Generating companies (5000)...
2026-01-21 20:24:32.400 |   Progress: 5000/5000 companies (100%)
2026-01-21 20:24:32.405 |   Completed: 5000 companies
2026-01-21 20:24:32.405 | Generating securities (6850)...
2026-01-21 20:24:32.446 |   Completed: 6850 securities
2026-01-21 20:24:32.446 | Generating trades (1250000)...
2026-01-21 20:24:33.415 |   Progress: 252500/1250000 trades (20% - customer 1100)
2026-01-21 20:24:34.381 |   Progress: 502500/1250000 trades (40% - customer 1200)
2026-01-21 20:24:35.590 |   Progress: 752500/1250000 trades (60% - customer 1300)
2026-01-21 20:24:36.896 |   Progress: 1002500/1250000 trades (80% - customer 1400)
2026-01-21 20:24:37.989 |   Completed: 1250000 trades in 5 seconds
2026-01-21 20:24:37.989 |   Average throughput: 250000 trades/second
2026-01-21 20:24:37.989 | Generating holdings...
2026-01-21 20:24:38.157 |   Completed: 50000 holdings
2026-01-21 20:24:38.157 | Data generation completed successfully!
2026-01-21 20:24:38.157 | Creating indexes...
2026-01-21 20:24:38.157 |   Resetting TRADE_ID_SEQ to match loaded data... OK
2026-01-21 20:24:38.220 |   Adding PRIMARY KEY to TRADE table... OK
2026-01-21 20:24:39.485 |   Adding CHECK constraints to TRADE table... OK
2026-01-21 20:24:40.209 |   [1/8] Creating index... OK
  ...
2026-01-21 20:24:42.353 | Indexes created: 8/8 successful
2026-01-21 20:24:42.353 | Creating foreign keys...
2026-01-21 20:24:42.353 |   [1/11] Creating foreign key... OK
  ...
2026-01-21 20:24:42.584 | Foreign keys created: 11/11 successful
2026-01-21 20:24:42.584 | Creating TPC-E stored procedures...
2026-01-21 20:24:42.625 | Created 11 transactions (25 stored procedures) + 1 helper in 167 ms
2026-01-21 20:24:42.751 | Validating schema... OK (34/34 tables)
2026-01-21 20:24:42.878 | Restoring recovery model to FULL... OK
```

**Phase 3: Build Complete**
```
2026-01-21 20:24:42.920 | ======================================================================
2026-01-21 20:24:42.920 | [PHASE 3] Build Complete
2026-01-21 20:39:11.889 | ========================================
2026-01-21 20:39:11.889 |   BUILD STATISTICS
2026-01-21 20:39:11.889 | ========================================
2026-01-21 20:39:11.889 |   Total Build Time: 12 seconds
2026-01-21 20:39:11.889 |   Database Size (consumed): 251 MB
2026-01-21 20:39:11.889 | ========================================
2026-01-21 20:39:11.890 | ======================================================================
2026-01-21 20:39:11.890 | [PHASE 3] Build Complete
2026-01-21 20:39:11.890 | ======================================================================
2026-01-21 20:39:11.890 | Database 'TPCE' built successfully!
2026-01-21 20:39:11.890 | Ready for TPC-E workload simulation.
2026-01-21 20:39:11.890 |   Completed in 0.2 minutes
```

### Performance Optimizations

tpcesimbuild uses several optimizations:
- **Parallel data loading**: 5 dependency groups load data concurrently (when `-n` > 1)
- **BCP bulk operations**: 50,000 row batches for maximum throughput
- **Configurable thread pool**: 1-1024 threads via `-n` parameter (default: 1 for sequential)
- **Parallel index creation**: Uses configured thread count for concurrent index building
- **Parallel FK creation**: Uses configured thread count for concurrent FK creation
- **SIMPLE recovery model**: Minimal logging during bulk load
- **Thread-local RNG**: Eliminates contention in parallel operations

### Exit Codes

- **0**: Success - database built successfully
- **1**: Error - connection failed, invalid parameters, or build errors

## TPC-E Schema Overview

The TPC-E schema consists of 34 tables organized into functional areas:

### Database Objects Created

**Tables:** 34 tables with clustered primary keys  
**Indexes:** 8 non-clustered indexes on frequently queried columns  
**Foreign Keys:** 11 foreign key constraints enforcing referential integrity  
**Constraints:** Primary key constraints on all tables, plus check constraints  
**Partitioning:** None (tables are not partitioned)

### Administrative Tables

**DM_Audit_Table** is created to support the Data-Maintenance administrative transaction. This table records audit information when data maintenance operations modify reference tables. It is required when running tpcesim with the `--admin-txns` option enabled.

| Column | Type | Description |
|--------|------|-------------|
| Table_Name | VARCHAR(18) | Name of table being modified |
| Cust_ID | BIGINT | Customer ID (if applicable) |
| Acct_ID | BIGINT | Account ID (if applicable) |
| Company_ID | BIGINT | Company ID (if applicable) |
| Day_of_Month | TINYINT | Day of month for operation |
| Symbol | VARCHAR(15) | Security symbol (if applicable) |
| Tax_ID | CHAR(4) | Tax ID (if applicable) |
| Vol_Increment | SMALLINT | Volume increment value |
| TimeStamp | DATETIME | When the operation occurred |

### Generating Full Schema Scripts

If you need to generate complete DDL scripts for the entire TPC-E schema, use SQL Server Management Studio (SSMS) or Azure Data Studio after building the database:

**Option 1: SQL Server Management Studio (SSMS)**
1. Connect to your database server
2. Right-click the database (e.g., `TPCE`)
3. Select **Tasks → Generate Scripts...**
4. Choose **Select specific database objects** → Check **Tables**
5. Click **Next** → Set **Scripting Options**:
   - **Types of data to script:** Schema only
   - **Script Indexes:** True
   - **Script Primary Keys:** True
   - **Script Foreign Keys:** True
   - **Script Constraints:** True
6. Choose output location (single file or per-object files)
7. Click **Next → Finish** to generate complete DDL script

**Option 2: SQL Server mssql-scripter (Command-Line)**
```powershell
# Install mssql-scripter (one-time)
pip install mssql-scripter

# Generate full schema script
mssql-scripter -S localhost -d TPCE -E --schema-and-data false --file-per-object

# Generate to single file
mssql-scripter -S localhost -d TPCE -E --schema-and-data false > tpce_schema.sql
```

**Option 3: sqlpackage (Command-Line)**
```powershell
# Extract schema as DACPAC
sqlpackage /Action:Extract /SourceServerName:localhost /SourceDatabaseName:TPCE /TargetFile:tpce.dacpac

# Generate script from DACPAC
sqlpackage /Action:Script /SourceFile:tpce.dacpac /OutputPath:tpce_schema.sql
```

These tools generate complete CREATE TABLE, CREATE INDEX, and ALTER TABLE statements for the entire schema, which can be useful for:
- Reviewing the complete schema structure
- Deploying to other environments
- Version control and documentation
- Schema comparisons

### Primary Keys

All 34 tables have **clustered primary key constraints** defined inline during table creation. Examples:
- Single-column PKs: `CUSTOMER(C_ID)`, `TRADE(T_ID)`, `SECURITY(S_SYMB)`
- Composite PKs: `CHARGE(CH_TT_ID, CH_C_TIER)`, `DAILY_MARKET(DM_DATE, DM_S_SYMB)`
- Trade table: PK added after bulk load for performance (allows faster BCP import)

### Non-Clustered Indexes

8 performance-critical indexes created after data load:

| Index Name | Table | Columns | Purpose |
|------------|-------|---------|---------|
| `IX_TRADE_DTS` | TRADE | T_DTS | Trade date/time queries |
| `IX_TRADE_SYMB` | TRADE | T_S_SYMB | Security symbol lookups |
| `IX_TRADE_CA` | TRADE | T_CA_ID | Customer account trades |
| `IX_HOLDING_CA` | HOLDING | H_CA_ID | Account holdings |
| `IX_HOLDING_SYMB` | HOLDING | H_S_SYMB | Security holdings |
| `IX_CUSTOMER_TAX` | CUSTOMER | C_TAX_ID | Tax ID lookups |
| `IX_SECURITY_CO` | SECURITY | S_CO_ID | Company securities |
| `IX_DAILY_MARKET_SYMB` | DAILY_MARKET | DM_S_SYMB | Market data by symbol |

### Foreign Key Constraints

11 referential integrity constraints (subset of full TPC-E spec for essential relationships):

| Constraint | Child Table | Parent Table | Relationship |
|------------|-------------|--------------|--------------|
| `FK_AD_ZC` | ADDRESS | ZIP_CODE | Address → ZIP |
| `FK_IN_SC` | INDUSTRY | SECTOR | Industry → Sector |
| `FK_CO_IN` | COMPANY | INDUSTRY | Company → Industry |
| `FK_S_CO` | SECURITY | COMPANY | Security → Company |
| `FK_S_EX` | SECURITY | EXCHANGE | Security → Exchange |
| `FK_C_AD` | CUSTOMER | ADDRESS | Customer → Address |
| `FK_CA_C` | CUSTOMER_ACCOUNT | CUSTOMER | Account → Customer |
| `FK_CA_B` | CUSTOMER_ACCOUNT | BROKER | Account → Broker |
| `FK_T_S` | TRADE | SECURITY | Trade → Security |
| `FK_T_CA` | TRADE | CUSTOMER_ACCOUNT | Trade → Account |
| `FK_H_T` | HOLDING | TRADE | Holding → Trade |

### Special Constraints

- **TRADE table:** CHECK constraint on `T_QTY` ensuring positive quantity values (added after bulk load)
- **TRADE_ID_SEQ:** Sequence reset to max(T_ID) + 1 after data load to support future inserts

### Tables by Functional Area

### Customer & Account Management
- `CUSTOMER` - Customer information with realistic names, addresses, birth dates
- `CUSTOMER_ACCOUNT` - Customer accounts (avg 3-5 per customer)
- `ACCOUNT_PERMISSION` - Account access permissions
- `CUSTOMER_TAXRATE` - Customer tax rates
- `WATCH_LIST`, `WATCH_ITEM` - Customer security watch lists

### Trading & Transactions
- `TRADE` - Trade transactions with varied timestamps over 365 days
- `TRADE_HISTORY` - Trade status history
- `TRADE_REQUEST` - Trade requests
- `SETTLEMENT` - Trade settlements
- `CASH_TRANSACTION` - Cash transactions
- `HOLDING` - Security holdings with 2-year date spread
- `HOLDING_HISTORY` - Historical holding changes
- `HOLDING_SUMMARY` - Aggregated holdings

### Securities & Market Data
- `SECURITY` - 6,850 securities (fixed count)
- `COMPANY` - 5,000 companies (fixed count) with founding dates 1950-2023
- `COMPANY_COMPETITOR` - Company relationships
- `DAILY_MARKET` - Daily market data
- `LAST_TRADE` - Last trade prices
- `FINANCIAL` - Company financials
- `NEWS_ITEM`, `NEWS_XREF` - News articles

### Reference Data
- `STATUS_TYPE` - Status codes
- `TRADE_TYPE` - Trade types (TMB, TMS, etc.)
- `TAXRATE` - Tax rates
- `SECTOR`, `INDUSTRY` - Industry classifications
- `EXCHANGE` - Stock exchanges (NYSE, NASDAQ)
- `CHARGE` - Commission charges
- `COMMISSION_RATE` - Broker commissions
- `BROKER` - 100 brokers (fixed count)

### Geographic Data
- `ADDRESS` - Street addresses with realistic US data
- `ZIP_CODE` - ZIP codes with city/state mappings

### Data Characteristics

**Realistic Date Distributions:**
- Birth dates: 1935-2007 (ages 18-90)
- Company founding: 1950-2023
- Trade timestamps: 365-day distribution (not uniform)
- Holdings: 2-year spread from current date

**Realistic Name Data:**
- US Census popular first/last names
- Fortune 500 style company names
- Real US cities and states
- Proper address formats

**Financial Realism:**
- Trade prices: $10-$500
- Account balances: $1,000-$1,000,000
- Trade quantities: 10-1,000 shares
- Realistic commission structures

## Demonstrating Index Impact on Performance

The `-noindex` option creates a TPC-E database with **all 34 tables as heaps** (no indexes). This is useful for:

1. **DBA training**: Demonstrate why indexes matter for OLTP workloads
2. **Index strategy validation**: Compare performance with/without indexes
3. **Performance baselines**: Establish worst-case performance bounds

### Creating Databases for Comparison

```powershell
# Create indexed database (normal)
tpcesimbuild.exe -S localhost -d TPCE_Indexed -E -s 500 -drop -n 8

# Create unindexed database (all heap tables)
tpcesimbuild.exe -S localhost -d TPCE_NoIndex -E -s 500 -drop -noindex -n 8
```

### What `-noindex` Does

- **Strips PRIMARY KEY constraints** from all 34 table definitions (creates true heaps)
- **Skips all non-clustered indexes** (8 indexes normally created)
- **Skips all foreign key constraints** (11 foreign keys normally created)
- **Stored procedures still work** (they operate on heap tables)

### Measured Performance Impact (SF=500, 1.25M trades)

The following results were measured using tpcesim with 4 threads and 100 iterations per thread:

#### Build Time and Storage

| Configuration | Build Time | Database Size | Notes |
|---------------|------------|---------------|-------|
| **With Indexes** | 18 sec | 251 MB | Normal TPC-E database |
| **No Indexes (Heaps)** | 12 sec | 160 MB | 36% smaller, faster build |

#### Runtime Performance

| Configuration | tpsE (throughput) | Elapsed Time | Relative |
|---------------|-------------------|--------------|----------|
| **With Indexes** | **199 tps** | 2.0 sec | Baseline |
| **No Indexes (Heaps)** | 18 tps | 22.1 sec | **11x slower** |

#### Per-Transaction Latency (avg ms)

| Transaction | With Indexes | No Indexes | Slowdown |
|-------------|--------------|------------|----------|
| Broker-Volume | 2.98 | 4.52 | 1.5x |
| Customer-Position | 1.36 | 3.18 | 2.3x |
| Market-Watch | 1.02 | 3.81 | 3.7x |
| Security-Detail | 1.43 | 14.70 | **10x** |
| Trade-Lookup | 3.88 | **797 ms** | **205x** |
| Trade-Order | 7.08 | 22.26 | 3x |
| Trade-Status | 5.99 | **304 ms** | **51x** |
| Trade-Update | 6.24 | **1,433 ms** | **230x** |

### Why These Results Matter

TPC-E is an OLTP benchmark that relies heavily on:
- **Primary key lookups** (e.g., find trade by T_ID)
- **Index seeks** (e.g., find trades for account)
- **Foreign key navigation** (e.g., customer → accounts → trades)

Without indexes, all operations become **full table scans**. The Trade-Lookup, Trade-Status, and Trade-Update transactions scan the 1.25M row TRADE table, causing catastrophic slowdowns (50-230x).

For complete per-transaction breakdown and analysis, see the [tpcesim documentation](../tpcesim/tpcesim.md#demonstrating-index-impact-on-performance).

## Troubleshooting

### File Structure Issues

**Problem:** "ERROR: Could not open SQL file: sql/BrokerVolume.sql"
- **Cause:** The `sql/` folder is missing or not in the correct location
- **Solution:** Ensure the `sql/` folder is in the same directory as `tpcesimbuild.exe`
- **Verify:** Run `Get-ChildItem sql\*.sql` (should show 11 files)
- **Fix:** Download the complete package including the `sql/` folder
- **Structure required:**
  ```
  tpcesimbuild/
  ├── tpcesimbuild.exe
  └── sql/
      ├── BrokerVolume.sql
      ├── CustomerPosition.sql
      ├── Get_Next_T_ID.sql
      └── ... (9 more .sql files)
  ```

**Problem:** Build succeeds but stored procedures are not created
- **Check:** Look for "ERROR: Could not open SQL file" messages in output
- **Check:** Verify all 12 .sql files are present in the sql/ folder (11 transactions + 1 helper)
- **Expected output:** "Created 11 transactions (25 stored procedures) + 1 helper in XXX ms"

### Connection Issues

**Problem:** "Unable to connect to server"
- **Check:** SQL Server is running and accessible
- **Check:** Server name is correct (use `localhost` for local instance)
- **Check:** Windows Firewall allows SQL Server connections (port 1433)
- **Try:** Test connection with SSMS or Azure Data Studio first

**Problem:** "Login failed for user"
- **Check:** User has appropriate permissions (`dbcreator` role for new databases)
- **Check:** Windows Authentication is enabled (if using `-E`)
- **Check:** Username/password are correct (if using `-U` and `-P`)
- **For Azure SQL:** Ensure database is pre-created and user has `db_owner` role

**Problem:** "Driver not found"
- **Solution:** Install ODBC Driver 18 for SQL Server
- **Verify:** Run `Get-OdbcDriver` in PowerShell and check for the driver
- **Download:** https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server

### Authentication Issues

**Problem:** "Microsoft Entra authentication failed"
- **Check:** You have permissions to access the Azure SQL Database
- **Check:** Your Azure account is signed in
- **Try:** Use `ActiveDirectoryInteractive` for browser-based login
- **For MSI:** Ensure managed identity is enabled and SQL user is created

**Problem:** "Access token invalid"
- **Check:** Token hasn't expired (1 hour lifetime)
- **Check:** Token was generated for the correct resource (https://database.windows.net/)
- **Check:** Token format is correct (no extra quotes or spaces)

### Build Issues

**Problem:** "Database already exists"
- **Solution:** Use `-drop` parameter to drop and recreate: `-drop`
- **Alternative:** Choose a different database name: `-d TPCE_New`

**Problem:** "Cannot create database on Azure SQL"
- **Solution:** Pre-create the database in Azure Portal
- **Then:** Use `-use-existing` parameter

**Problem:** "Cannot create database on Microsoft Fabric"
- **Solution:** Pre-create the database in Microsoft Fabric Portal (Create → SQL Database)
- **Then:** Use `-use-existing` parameter
- **Note:** Fabric SQL Database only supports Microsoft Entra authentication (`-A` or `-T`)

**Problem:** "Insufficient permissions"
- **For SQL Server:** Grant `dbcreator` server role or `CREATE DATABASE` permission
- **For Azure SQL:** Grant `db_owner` role on target database

**Problem:** Build is slow
- **Check:** Using SSD storage (HDD is much slower for bulk operations)
- **Check:** SQL Server has adequate resources (CPU, memory)
- **Try:** Smaller scale factor first to verify: `-s 500`
- **Note:** Parallel operations are automatic and optimized

### Performance Issues

**Problem:** High memory usage during build
- **Expected:** BCP operations buffer data in memory
- **Normal:** 1-2 GB for 500 customer build, more for larger scales
- **Solution:** Ensure adequate RAM (4GB+ recommended for 10K+ customers)

**Problem:** Disk space issues
- **Check:** Adequate free space (2x final database size recommended)
- **Estimate:** Use scale factor table to estimate size
- **Solution:** Use smaller scale factor or larger disk

### Data Validation Issues

**Problem:** Want to verify data is correct
- **Check row counts:** 
  ```sql
  SELECT 'CUSTOMER' AS TableName, COUNT(*) AS RowCount FROM CUSTOMER
  UNION ALL
  SELECT 'TRADE', COUNT(*) FROM TRADE
  UNION ALL
  SELECT 'HOLDING', COUNT(*) FROM HOLDING;
  ```
- **Expected for 500 customers:**
  - CUSTOMER: 500 rows
  - TRADE: 1,250,000 rows (2,500 per customer)
  - HOLDING: ~50,000 rows (10% of trades)
  - SECURITY: 6,850 rows (fixed)
  - COMPANY: 5,000 rows (fixed)

**Problem:** Dates seem unrealistic
- **Check:** Dates should vary (not all identical)
- **Verify date ranges:**
  ```sql
  -- Birth dates (should span 1935-2007)
  SELECT MIN(C_DOB) AS MinBirthDate, MAX(C_DOB) AS MaxBirthDate FROM CUSTOMER;
  
  -- Trade dates (should span ~365 days)
  SELECT MIN(T_DTS) AS MinTradeDate, MAX(T_DTS) AS MaxTradeDate FROM TRADE;
  ```

## Best Practices

### For Development/Testing

1. **Start Small:** Begin with 500 customers to verify setup
2. **Use `-drop`:** Recreate cleanly during development
3. **Test Authentication:** Verify each auth method works before large builds
4. **Use `-v`:** Enable verbose mode for troubleshooting

### For Performance Testing

1. **Scale Appropriately:** Match scale factor to test goals
   - 1,000-5,000: Basic performance testing
   - 10,000-50,000: Realistic workload simulation
   - 100,000: Enterprise-scale benchmarking
2. **Pre-size Database:** SQL Server creates with appropriate initial size
3. **Monitor Resources:** Watch CPU, memory, disk I/O during build
4. **Use SSD Storage:** Critical for good performance

### For Azure SQL Database

1. **Pre-create Database:** Azure SQL databases must exist before build
2. **Use `-use-existing`:** Always required for Azure SQL
3. **Choose Service Tier:** Higher tiers = faster builds
   - Basic/Standard: Small databases only (slow)
   - General Purpose: Good for development
   - Business Critical: Best for large databases
   - Hyperscale: Best for very large databases (50K+ customers)
4. **Consider DTU/vCore Limits:** Parallel operations may hit throttling
5. **Firewall Rules:** Ensure your IP is allowed

### For Microsoft Fabric SQL Database

1. **Pre-create Database:** Fabric databases must be created in Fabric Portal
2. **Use `-use-existing`:** Always required for Fabric
3. **Microsoft Entra Only:** SQL authentication not supported
4. **Database Naming:** Supports hyphens and UUIDs in names
5. **Automatic Throttling:** Fabric handles rate limiting automatically
6. **Snapshot Isolation:** Enabled by default (no configuration needed)

## Performance Benchmarks

This section provides real-world performance data to help you estimate build times and resource requirements.

### Build Time Benchmarks

Performance varies based on hardware, network, and database platform. These benchmarks use `-n 1` (sequential loading) unless noted.

#### SQL Server 2025 (Localhost)

**Hardware:** Modern workstation, SSD storage, 16GB RAM

| Scale Factor | Customers | Trades | Database Size | Build Time | Throughput |
|--------------|-----------|--------|---------------|------------|-----------|
| 500 | 500 | 1.25M | 251 MB | 16-23 sec | 54,000-78,000 trades/sec |
| 1,000 | 1,000 | 2.5M | ~500 MB | 30-45 sec | 55,000-83,000 trades/sec |
| 5,000 | 5,000 | 12.5M | ~2.5 GB | 3-4 min | 52,000-69,000 trades/sec |
| 10,000 | 10,000 | 25M | ~5 GB | 6-8 min | 52,000-69,000 trades/sec |

**Key Performance Indicators:**
- **Data generation:** 250,000 trades/second (in-memory generation)
- **BCP throughput:** 50,000-250,000 rows/second depending on table
- **Index creation:** 8 indexes in 1-2 seconds (500 customers)
- **Foreign keys:** 11 FKs in <1 second (500 customers)
- **Stored procedures:** 26 procedures (25 transaction frames + 1 helper) in 155-526 ms

#### Azure SQL Database

**Configuration:** Standard tier (S3, 100 DTUs)

| Scale Factor | Customers | Trades | Database Size | Build Time | Throughput |
|--------------|-----------|--------|---------------|------------|-----------|
| 500 | 500 | 1.25M | 245 MB | 56-70 sec | 17,000-22,000 trades/sec |
| 1,000 | 1,000 | 2.5M | ~490 MB | 2-3 min | 13,000-20,000 trades/sec |

**Performance Notes:**
- Network latency: 10-15 seconds for initial connection
- BCP throughput: 20,000-125,000 rows/second (throttled by DTUs)
- Index creation: 2-4x slower than localhost due to network
- Stored procedures: 9-10 seconds (vs <1 second localhost) due to network round-trips
- Higher service tiers (Business Critical, Hyperscale) significantly improve performance

#### Microsoft Fabric SQL Database

**Configuration:** Standard Fabric workspace

| Scale Factor | Customers | Trades | Database Size | Build Time | Notes |
|--------------|-----------|--------|---------------|------------|-----------|
| 500 | 500 | 1.25M | ~245 MB | 60-90 sec | Automatic throttling |

**Performance Notes:**
- Similar to Azure SQL Database Standard tier
- Automatic rate limiting and throttling
- Snapshot isolation enabled by default
- Network latency similar to Azure SQL

### Performance Optimization Tips

#### For Fastest Builds

1. **Use SQL Server locally** - Eliminates network latency
   ```powershell
   # Fastest: Local SQL Server
   .\tpcesimbuild.exe -S localhost -E -d TPCE -s 500
   ```

2. **Use SSD storage** - 3-5x faster than HDD for bulk operations

3. **Adequate RAM** - 4GB+ for tpcesimbuild, 8GB+ for SQL Server

4. **SIMPLE recovery model** - Automatically set during build, restored after

5. **Pre-size database** - Script generation allows custom initial sizes

#### For Azure SQL Database

1. **Higher service tier during build** - Scale up temporarily
   ```sql
   -- Before build: Scale up
   ALTER DATABASE tpce MODIFY (SERVICE_OBJECTIVE = 'P2');
   
   -- After build: Scale down
   ALTER DATABASE tpce MODIFY (SERVICE_OBJECTIVE = 'S3');
   ```

2. **Use Business Critical or Hyperscale** - 2-3x faster than Standard tier

3. **Run from Azure VM in same region** - Reduces network latency by 90%

4. **Use managed identity** - Slightly faster than interactive authentication

5. **Build during off-peak** - Avoids throttling from concurrent workloads

### Bottleneck Analysis

#### What Takes the Longest?

For 500 customer build (localhost):

| Operation | Time | % of Total | Notes |
|-----------|------|------------|-------|
| Trade generation & load | 5-6 sec | 30-40% | 1.25M rows via BCP |
| Company generation | 2-3 sec | 15-20% | 5,000 rows generated |
| Security generation | 2-3 sec | 15-20% | 6,850 rows generated |
| Holding generation | 2-3 sec | 15-20% | 50,000 rows generated |
| Index creation | 1-2 sec | 5-10% | 8 indexes |
| Table creation | 1 sec | 5-10% | 34 tables |
| Stored procedures | <1 sec | 2-5% | 26 procedures (25 frames + 1 helper) |
| Other operations | 1-2 sec | 5-10% | PKs, FKs, sequences |

#### Azure SQL Bottlenecks

| Operation | Localhost | Azure SQL | Difference |
|-----------|-----------|-----------|------------|
| Initial connection | <1 sec | 10-15 sec | Network + auth |
| Trade load (1.25M) | 5 sec | 21 sec | Network + DTU throttling |
| Stored procedures | 0.3 sec | 9.8 sec | 30x slower (network round-trips) |
| Index creation | 1 sec | 3-4 sec | Network latency |

**Key insight:** Stored procedure creation is the biggest relative slowdown on Azure SQL due to 25 separate `CREATE PROCEDURE` statements, each requiring a network round-trip.

### Resource Usage

#### Memory

- **tpcesimbuild.exe:** 500 MB - 2 GB (scales with data size)
- **SQL Server:** 2 GB - 8 GB (depends on scale factor and cache)
- **Total recommended:** 8 GB+ for comfortable builds

#### Disk Space

| Scale Factor | Data Size | Log Size | Temp Space | Total Required |
|--------------|-----------|----------|------------|----------------|
| 500 | 250 MB | 128 MB | 100 MB | 500 MB |
| 1,000 | 500 MB | 128 MB | 200 MB | 900 MB |
| 5,000 | 2.5 GB | 256 MB | 1 GB | 4 GB |
| 10,000 | 5 GB | 512 MB | 2 GB | 8 GB |
| 50,000 | 25 GB | 2 GB | 10 GB | 40 GB |
| 100,000 | 50 GB | 4 GB | 20 GB | 80 GB |

**Recommendation:** Allocate 2x the final database size for comfortable margin.

#### CPU Usage

- **Sequential loading (`-n 1`):** 1-2 CPU cores utilized
- **Data generation:** CPU-bound (single-threaded per table)
- **BCP loading:** I/O-bound (minimal CPU)
- **SQL Server:** 2-4 cores active during load

### Comparing Your Results

Use these commands to benchmark your environment:

```powershell
# Time a 500 customer build
Measure-Command { .\tpcesimbuild.exe -S localhost -E -d TPCE_BENCH -s 500 -drop }

# Clean up
sqlcmd -S localhost -E -Q "DROP DATABASE TPCE_BENCH"
```

**Expected results:**
- **Fast:** 15-20 seconds (high-end workstation, NVMe SSD)
- **Normal:** 20-30 seconds (modern desktop, SATA SSD)
- **Slow:** 30-60 seconds (laptop, older hardware)
- **Very slow:** >60 seconds (HDD, low resources, network issues)

If your build is significantly slower than expected:
1. Check disk type (HDD vs SSD)
2. Check available RAM
3. Check SQL Server configuration (memory limits, etc.)
4. Check for antivirus interference with BCP operations
5. Run with `-v` to identify bottlenecks

### For Microsoft Fabric SQL Database

1. **Pre-create Database:** Create database in Fabric Portal (Create → SQL Database)
2. **Use `-use-existing`:** Always required for Fabric
3. **Microsoft Entra Only:** Fabric SQL Database requires Entra authentication (`-A` or `-T`)
4. **Automatic Throttling:** Fabric automatically manages parallel operations (6 threads used)
5. **Workspace Access:** Ensure you have appropriate permissions in the Fabric workspace
6. **Recommended Scale:** Start with 500-5,000 customers for testing
7. **Networking:** Fabric uses public endpoints - no firewall configuration needed

## Running Queries and Workload Simulation

### About the Database

The `tpcesimbuild` tool creates the TPC-E database schema and loads it with realistic data, but **it does not execute queries or simulate workload**. The generated database is ready for:

- **Ad-hoc queries:** You can query the tables directly using SSMS, Azure Data Studio, or sqlcmd
- **Application testing:** Connect your applications to test against realistic data
- **Performance testing:** Use as a baseline for query optimization and index tuning
- **Development:** Build and test features against production-like data

### Example Queries

Once the database is built, you can run queries like:

```sql
-- Get customer account summary
SELECT c.C_F_NAME, c.C_L_NAME, ca.CA_ID, ca.CA_BAL
FROM CUSTOMER c
JOIN CUSTOMER_ACCOUNT ca ON ca.CA_C_ID = c.C_ID
WHERE c.C_ID = 1;

-- Get holdings for an account
SELECT h.H_S_SYMB, h.H_QTY, h.H_PRICE, s.S_NAME
FROM HOLDING h
JOIN SECURITY s ON s.S_SYMB = h.H_S_SYMB
WHERE h.H_CA_ID = 1;

-- Get recent trades for a security
SELECT t.T_ID, t.T_DTS, t.T_QTY, t.T_BID_PRICE, t.T_TRADE_PRICE
FROM TRADE t
WHERE t.T_S_SYMB = 'AAPL'
ORDER BY t.T_DTS DESC;
```

### TPC-E Workload Simulation

To simulate the **actual TPC-E benchmark workload** (transactions, concurrent users, response times, etc.), you need a **workload simulator** that implements the TPC-E specification's 10 transactions:

1. Broker-Volume
2. Customer-Position
3. Market-Feed
4. Market-Watch
5. Security-Detail
6. Trade-Lookup
7. Trade-Order
8. Trade-Result
9. Trade-Status
10. Trade-Update

**Important:** The TPC-E specification defines:
- Transaction mix (percentages)
- Think times between transactions
- Data access patterns
- Response time requirements
- Concurrent user simulation

### Workload Simulation Tool

For TPC-E-inspired workload simulation, use the **`tpcesim.exe`** tool, which:
- Implements all 10 TPC-E transactions as stored procedures (25 frames total)
- Includes the `Get_Next_T_ID` helper procedure for trade ID generation
- Simulates concurrent users with proper think times
- Measures response times and throughput (tpsE)
- Validates data consistency
- Generates nonofficial workload reports, not TPC-E benchmark results

> **Note:** `tpcesimbuild.exe` creates the database structure, data, and 26 stored procedures (25 transaction frames + 1 helper). `tpcesim.exe` runs the benchmark workload against it.

### Stored Procedures Created

tpcesimbuild creates **26 stored procedures**:

**Transaction Frames (25 procedures):**
1. Broker-Volume (1 frame)
2. Customer-Position (2 frames)
3. Market-Feed (1 frame)
4. Market-Watch (1 frame)
5. Security-Detail (1 frame)
6. Trade-Lookup (4 frames)
7. Trade-Order (4 frames)
8. Trade-Result (6 frames)
9. Trade-Status (1 frame)
10. Trade-Update (3 frames)
11. Data-Maintenance (1 frame)

**Helper Procedures (1 procedure):**
- `Get_Next_T_ID` - Wraps the `TRADE_ID_SEQ` sequence to generate unique trade IDs (called by Trade-Order)

> **Implementation Note:** The Microsoft TPC-E reference implementation requires `Get_Next_T_ID` as a wrapper around sequence generation. Modern SQL Server supports `NEXT VALUE FOR TRADE_ID_SEQ` directly, but tpcesimbuild creates the helper procedure for compatibility with the reference stored procedures.

### Stored Procedure Optimizations

tpcesimbuild includes the following optimizations to the Microsoft TPC-E reference implementation:

**Customer-Position Transaction (CustomerPositionFrame1):**

The Microsoft TPC-E Kit v1.14.0-1040 uses `READ COMMITTED` isolation with `UPDLOCK` hints on CUSTOMER and CUSTOMER_ACCOUNT tables. This causes lock contention in high-throughput scenarios:

| Issue | Impact |
|-------|--------|
| `UPDLOCK` on CUSTOMER | Multiple threads serialize on same customer |
| `UPDLOCK` on CUSTOMER_ACCOUNT | Multiple threads serialize on same accounts |
| Locks held across Frame1→Frame2 | Network latency extends lock duration |

**tpcesimbuild Optimization:**
- Changed isolation level from `READ COMMITTED` to `SNAPSHOT`
- Removed `UPDLOCK` hints (no longer needed with SNAPSHOT)
- Kept `LOOP JOIN` and `FORCE ORDER` hints for query plan stability

**Isolation choice, not a compliance claim:**
SNAPSHOT changes concurrency semantics and provides a point-in-time read view.
This optimization has not established TPC-E conformance or transaction correctness.

**Performance Impact (using `02-performance-benchmark.ps1 -TestSize Large -AdminTxns`):**

Tested with: 20 threads, 1000 iterations, 5000 customers, no think times, admin transactions enabled.

| Metric | Original (UPDLOCK) | Optimized (SNAPSHOT) |
|--------|-------------------|---------------------|
| Customer-Position Avg | 283ms | 4.1ms |
| Customer-Position P95 | 450ms+ | 10.9ms |
| LCK_M_U lock waits | 50+ per run | 0 |
| Overall tpsE | 906 | 2851 |

**Full Benchmark Results (localhost, SQL Server 2025 Developer Edition):**

| Test Size | Command | Threads | Iterations | Old tpsE | New tpsE | Improvement |
|-----------|---------|---------|------------|----------|----------|-------------|
| Small | `-TestSize Small -AdminTxns` | 4 | 100 | 198 | 199 | Same |
| Medium | `-TestSize Medium -AdminTxns` | 10 | 500 | 713 | 2484 | **3.5x** |
| Large | `-TestSize Large -AdminTxns` | 20 | 1000 | 906 | 2851 | **3.1x** |

**Reproduce these results:**
```powershell
# 1. Build databases (from tpcesimbuild folder)
.\examples\13-setup-performance-benchmark.ps1 -TestSize All

# 2. Run benchmarks (from tpcesim folder)
cd ..\tpcesim
.\examples\02-performance-benchmark.ps1 -TestSize Small -AdminTxns
.\examples\02-performance-benchmark.ps1 -TestSize Medium -AdminTxns
.\examples\02-performance-benchmark.ps1 -TestSize Large -AdminTxns
```

**Version Store Overhead:**

SNAPSHOT isolation uses the version store (tempdb or PVS with ADR) to maintain row versions. Testing measured the actual overhead during high-throughput benchmarks:

| Configuration | Transactions | Max Version Store |
|---------------|--------------|-------------------|
| 8 threads, scale 5000 | 4,000 | 128 KB |
| 16 threads, scale 5000 | 32,000 | 256 KB |
| 16 threads, scale 1000 | 32,000 | 320 KB |

The version store overhead is negligible (~64-320 KB) because:
- Customer-Position is **read-only** (reads through versions, doesn't create them)
- Write transactions commit quickly, versions are garbage collected immediately
- Azure SQL uses **Persistent Version Store (PVS)** which is more efficient than tempdb

> **Comparison with Microsoft TPC-E Reference Implementation:**
> 
> The Microsoft TPC-E Kit v1.14.0-1040 (used by Lenovo for their 13,000 tpsE benchmark) uses `READ COMMITTED` + `UPDLOCK` instead of `SNAPSHOT`. This works well with approximate workload think times because requests are naturally spread out, minimizing lock contention. Microsoft allocated a 5.8 TB tempdb volume but did not document version store overhead—likely because their UPDLOCK approach doesn't use SNAPSHOT isolation for Customer-Position.
>
> **tpcesimbuild uses SNAPSHOT isolation** for this workload's stress-testing design. The historical latency comparison above is not fresh validation. Neither the isolation choice nor that comparison establishes TPC-E compliance.

### For Production Benchmarking

1. **Use Realistic Scale:** Match production workload size
2. **Dedicated Environment:** Build on dedicated test server
3. **Consistent Hardware:** Use same storage type as production
4. **Document Configuration:** Record all parameters and timings
5. **Validate Data:** Verify row counts and date distributions

## Security Considerations

### SQL Injection Protection

tpcesimbuild uses proper security measures:
- **Parameterized queries:** All SELECT statements use SQLPrepare + SQLBindParameter
- **Input validation:** Database names, scale factors validated
- **Whitelisting:** DDL parameters validated against allowed values
- **Quote escaping:** Generated data properly escaped

### Connection String Injection Prevention

All input parameters are validated to prevent connection string injection attacks:
- **Server names:** Validated for length (max 253 chars), checked for connection string metacharacters (`;`, `{`, `}`)
- **Database names:** Validated for length (max 128 chars), checked for invalid SQL Server characters
- **Usernames:** Validated for length, checked for connection string metacharacters
- **Numeric values:** Validated with bounds checking (scale factor 500-50000, threads 1-1024)

### Password Visibility

**Warning:** When using `-P` for SQL authentication, passwords are visible:
- Command-line history (PowerShell, cmd)
- Process lists (Task Manager, `ps`)
- Log files (if redirected)

**Recommendations:**
- Use Windows Authentication (`-E`) when possible
- Use Microsoft Entra Authentication (`-A`) for Azure SQL
- Use managed identity (`-A ActiveDirectoryMsi`) for automation
- Never use `-P` in production scripts

### Access Token Security

When using `-T` for access token authentication:
- Tokens are valid for 1 hour
- Tokens grant same permissions as the identity that acquired them
- Store tokens securely (avoid logging or displaying)
- Use short-lived tokens in scripts
- **Command line redaction:** In verbose mode (`-v`), the `-T` and `-P` values are displayed as `***REDACTED***`

## Getting Help

Run tpcesimbuild without arguments or with `-h` or `-?` to see usage information:
```powershell
.\tpcesimbuild.exe
.\tpcesimbuild.exe -h
.\tpcesimbuild.exe -?
```

### Additional Resources

- **TPC-E Specification:** http://www.tpc.org/tpce/
- **SQL Server Documentation:** https://learn.microsoft.com/en-us/sql/
- **Azure SQL Documentation:** https://learn.microsoft.com/en-us/azure/azure-sql/
- **ODBC Driver 18:** https://learn.microsoft.com/en-us/sql/connect/odbc/

## Appendix: Technical Details

### Bulk Copy (BCP) Operations

tpcesimbuild uses the ODBC BCP API for high-performance data loading:
- **Batch size:** 50,000 rows for large tables (TRADE, HOLDING, SECURITY)
- **TABLOCK hint:** Minimizes logging and locking
- **SIMPLE recovery:** Used during load, restored to FULL afterward
- **Direct binding:** Column data bound directly without intermediate buffers

### Parallel Architecture

**Data Loading (5 Groups):**
1. Group 1 (parallel): ZIP_CODE, BROKER, COMPANY
2. Group 2 (parallel): ADDRESS, SECURITY
3. Group 3 (sequential): CUSTOMER
4. Group 4 (parallel): CUSTOMER_ACCOUNT, TRADE
5. Group 5 (sequential): HOLDING

**Index Creation:**
- Configurable: 1-1024 threads via `-n` parameter (default: 1)
- Recommended: 8 threads for SQL Server, 4-8 for Azure SQL/Fabric

**Foreign Key Creation:**
- Configurable: 1-1024 threads via `-n` parameter (default: 1)
- Recommended: 8 threads for SQL Server, 4-8 for Azure SQL/Fabric

### Performance Optimizations Implemented

1. **BCP batch size:** 50,000 rows (5x increase)
2. **Vector pre-allocation:** `reserve()` for string operations
3. **Thread-local RNG:** Eliminates contention in parallel code
4. **Configurable thread pool:** 1-1024 threads via `-n` parameter (default: 1 sequential, recommend 8-16 for parallel)
5. **Static runtime linking:** No VC++ redistributable needed

### Build Statistics

Typical performance on modern hardware (SSD, 8-core CPU) with `-n 8`:
- **500 customers:** ~10 seconds, 250 MB
- **1,000 customers:** ~20 seconds, 500 MB
- **5,000 customers:** ~2 minutes, 2.5 GB
- **10,000 customers:** ~4 minutes, 5 GB

Throughput (with parallel loading `-n 8`):
- **BCP loading:** 200,000-300,000 rows/second
- **Index creation:** 8-12 indexes in 1-2 seconds
- **FK creation:** 11 foreign keys in <1 second

**Note:** Sequential mode (default `-n 1`) is 2-3x slower but uses minimal resources.

### Microsoft TPC-E Official Benchmark Configuration

The official Microsoft TPC-E benchmark implementation uses specific server and database configurations optimized for their benchmark environment. **These settings are not configured by tpcesimbuild** - they are documented here for reference if you are conducting official TPC-E benchmark runs or want to replicate Microsoft's environment.

#### Database Configuration

**Default Configuration (tpcesimbuild):**
- **Collation:** Uses SQL Server default collation (typically `SQL_Latin1_General_CP1_CI_AS`)
- **Compatibility Level:** Uses SQL Server default (e.g., 160 for SQL Server 2022, 170 for SQL Server 2025)
- **Recovery Model:** FULL (after build completes - SIMPLE used during build for performance)

To customize collation or compatibility level, use `-generate-script` to create a script, then modify before execution.

**Microsoft Official Benchmark Collation:**
```sql
CREATE DATABASE tpce
...
COLLATE Latin1_General_100_BIN2
```
- Uses binary collation for case-sensitive, accent-sensitive comparisons
- Provides consistent sorting and comparison behavior
- May improve performance for string operations

**Filegroups:**
- Microsoft uses 60 data files per filegroup distributed across 6 storage volumes
- Files are pre-sized with `FILEGROWTH = 0` to avoid growth during benchmark
- Example file sizes for 6,500 customers scale:
  - fixed_fg: 60 files × 23,900 MB = ~1.4 TB
  - growing_fg: 60 files × 1,137,600 MB = ~68 TB
  - scaling_fg: 60 files (sizes vary by table)
- Use `-generate-script` to create base filegroup structure, then customize with multiple files

**Transaction Log:**
- Multiple log files for write parallelism
- Example for 6,500 customers: 2 log files × 1-2 TB each
- Pre-sized with `MAXSIZE` and `FILEGROWTH = 0`

**TempDB Configuration:**
```sql
-- Microsoft uses 12+ tempdb data files for large-scale benchmarks
ALTER DATABASE tempdb ADD FILE 
    (NAME = 'tempdb1', FILENAME = 'c:\path\tempdb1.mdf', 
     SIZE = 333000MB, FILEGROWTH = 10%),
    (NAME = 'tempdb2', FILENAME = 'c:\path\tempdb2.mdf', 
     SIZE = 333000MB, FILEGROWTH = 10%)
    -- ... up to 12 or more files
```

#### Server Configuration (sp_configure)

**Critical Settings:**
```sql
-- Memory configuration (adjust for your system)
sp_configure 'max server memory', 1499136  -- ~1.5 TB for large benchmarks
sp_configure 'max worker threads', 3000

-- Performance settings for benchmark runs
sp_configure 'max degree of parallelism', 1  -- Disable intra-query parallelism
sp_configure 'priority boost', 1             -- Requires restart, use with caution
sp_configure 'lightweight pooling', 1        -- Fiber mode, use with caution

-- I/O and checkpoint settings
sp_configure 'recovery interval', 32767      -- Max checkpoint interval
sp_configure 'network packet size', 8060     -- Larger packets for bulk operations

-- Disable features not needed during benchmark
sp_configure 'default trace enabled', 0
sp_configure 'Agent XPs', 0

-- Other settings
sp_configure 'backup compression default', 1
sp_configure 'automatic soft-NUMA disabled', 1
sp_configure 'remote login timeout', 0
sp_configure 'remote query timeout', 0

RECONFIGURE WITH OVERRIDE
```

**NUMA Configuration:**
```sql
-- Bind SQL Server to specific NUMA nodes
ALTER SERVER CONFIGURATION SET PROCESS AFFINITY NUMANODE = 0 TO 11
```

#### Important Notes

⚠️ **WARNING:** Many of these settings are **advanced configurations** that:
- Require SQL Server restart
- Can negatively impact other workloads
- Are optimized for dedicated benchmark systems
- May cause stability issues if misconfigured

🎯 **Recommendations:**
- **For testing/development:** Use default SQL Server settings
- **For performance testing:** Consider max memory, MAXDOP, and tempdb files only
- **For official TPC-E runs:** Follow TPC-E specification and work with benchmark experts
- **For Azure SQL Database:** Most sp_configure options are not available; Azure automatically tunes

📖 **Additional Resources:**
- [TPC-E Specification](http://www.tpc.org/tpce/)
- [SQL Server Configuration Best Practices](https://learn.microsoft.com/sql/database-engine/configure-windows/server-configuration-options-sql-server)
- [TempDB Best Practices](https://learn.microsoft.com/sql/relational-databases/databases/tempdb-database)

## License

Licensed under the MIT License. See [LICENSE](LICENSE) for the full license text.

```
Copyright (c) Microsoft Corporation.

Licensed under the MIT License. See the LICENSE file in this project for full terms.
```

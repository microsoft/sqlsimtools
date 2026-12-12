# TPC-E Database Builder (tpcesimbuild)

**Source-only checkout:** transaction procedures are intentionally not included.
See [FRESH-START.md](../FRESH-START.md) for original SQL authoring. Compilation and
offline checks work without them; database builds fail before connecting when
required scripts are missing.

A C++ setup tool for a TPC-E-derived workload on SQL Server. Loads 33 EGen-generated workload tables and records dataset compatibility metadata.

**Evaluation only, Windows x64.** This is a TPC-E-inspired database builder,
not a compliant TPC-E implementation. Historical behavior and measurements are
not fresh validation. [Redistribution review](../README.md#redistribution-status)
is unresolved and packaging is blocked.

**Data safety:** Use only a disposable fixture. The default refuses an existing
database; destruction requires `-drop -d <name>`. `-use-existing` requires an empty
database and never deletes existing objects. A partial failed build requires
explicit fixture cleanup before retrying.

## Features

- **TPC-E-Derived Schema**: 33 workload tables, indexes, foreign keys, and dataset metadata; no conformance claim
- **EGen Data Generation**: Uses the separately licensed TPC-E EGen 1.14.0 generators and input files
- **Bulk Loading**: Uses BCP (Bulk Copy Program) for fast data insertion
- **Filegroup Support**: Organizes data across PRIMARY, fixed_fg, scaling_fg, and growing_fg filegroups
- **Script Generation**: Can generate database creation scripts for manual execution
- **Setup Concurrency**: Thread setting controls schema finalization; EGen data loading preserves generator order
- **Azure SQL Compatible**: Works with SQL Server, Azure SQL Database, and Microsoft Fabric
- **Flexible Authentication**: Windows (Integrated), Microsoft Entra, SQL Authentication, or connection strings

## Documentation

- **[setup.md](setup.md)** - Development environment setup for VS Code
  - Installing Visual Studio Code and extensions
  - Configuring C++ development environment
  - Setting up Visual Studio Build Tools
  - VS Code workspace configuration
  
- **[build.md](build.md)** - Building the executable from source
  - Prerequisites and installation
  - Quick build using `build.ps1`
  - Manual CMake build process
  - Build script options and troubleshooting
  - Advanced build configurations
  
- **[tpcesimbuild.md](tpcesimbuild.md)** - Complete user manual
  - Command-line reference
  - Usage examples and authentication methods
  - TPC-E schema details
  - Best practices and troubleshooting

## Quick Build

If you already have the prerequisites installed:

```powershell
# Build and run offline regression tests (no SQL connections)
.\build.ps1 -EGenRoot 'C:\TPC-E' -Test
```

**Prerequisites:**
1. Visual Studio 2022 or Visual Studio Build Tools 2022 (with "Desktop development with C++" workload)
2. CMake 3.15 or higher
3. ODBC Driver 18 for SQL Server
4. ODBC Driver 18 x64 SDK and PowerShell 7 (`pwsh`) for offline tests
5. Separately downloaded/licensed EGen 1.14.0 kit; see [EGen architecture](../README.md#egen-architecture)

Set `TPC_EGEN_INPUT` to the kit's `flat_in` directory, or pass `-egen-input`.
`-s` is a customer count in multiples of 1,000 (minimum/default 1,000).
`-egen-scale` is EGen's separate customers-per-tpsE parameter (default 500);
`-egen-days` controls initial trade-history workdays (default 300). The runner
must use the same settings. EGen datasets replace, not supplement, the old
synthetic/reference-data loader. Existing synthetic databases must not be reused.

**For detailed build instructions and troubleshooting, see [build.md](build.md).**  
**For VS Code setup, see [setup.md](setup.md).**

## Usage

For complete usage documentation, examples, and command reference, see **[tpcesimbuild.md](tpcesimbuild.md)**.

**Important:** The executable requires the `sql/` folder (containing stored procedure scripts) to be in the same directory. You can use the `-buildscripts <path>` parameter to specify a different location. See [tpcesimbuild.md](tpcesimbuild.md#required-file-structure) for details.

### Quick Examples

```powershell
# Create a new disposable EGen database (1,000 customers)
$env:TPC_EGEN_INPUT = 'C:\TPC-E\flat_in'
.\tpcesimbuild.exe -S localhost -d TPCE_EGEN -E -s 1000

# Generate database creation script for manual execution
.\tpcesimbuild.exe -S localhost -d TPCE -E -s 5000 -generate-script create_tpce.sql

# Use an existing EMPTY disposable database (create schema and populate data)
.\tpcesimbuild.exe -S localhost -d TPCE_EGEN -E -s 1000 -use-existing

# Azure SQL Database with Microsoft Entra Authentication
.\tpcesimbuild.exe -c "Driver={ODBC Driver 18 for SQL Server};Server=myserver.database.windows.net;Database=TPCE;Authentication=ActiveDirectoryInteractive" -s 1000 -use-existing

# SQL Authentication with custom scale
.\tpcesimbuild.exe -S localhost -d MyTPCE -U sa -P YourPassword -s 5000
```

See [tpcesimbuild.md](tpcesimbuild.md) for:
- Comprehensive usage examples
- Complete command-line reference
- Authentication methods
- Filegroup configuration
- Azure SQL Database setup
- Troubleshooting guide

## Testing

### Quick Validation (Smoke Test)

For quick validation (~20 tests, 10-30 seconds):

```powershell
# Test local SQL Server
.\smoke-test.ps1

# Skip build step (use existing executable)
.\smoke-test.ps1 -SkipBuild

# Test Azure SQL Database
.\smoke-test.ps1 -Server "server.database.windows.net" -Database "tpce"

# Test with access token (automated CI/CD)
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
.\smoke-test.ps1 -Server "server.database.windows.net" -Database "tpce" -UseToken $token -SkipBuild
```

The smoke test validates essential core functionality:
- Help display (-h, -?)
- Script generation (-generate-script)
- Scale factor validation (minimum, valid, invalid)
- Thread configuration validation
- Input validation (security - injection prevention)

### Comprehensive Validation (Full Test Suite)

For comprehensive testing (~40 tests, 30-120 seconds):

```powershell
# Full test suite
.\full-test-suite.ps1

# Skip stress tests (faster)
.\full-test-suite.ps1 -SkipStress

# Quick mode with reduced coverage
.\full-test-suite.ps1 -QuickMode

# Skip database operations (for Azure SQL)
.\full-test-suite.ps1 -SkipDbOperations

# Full test with all options
.\full-test-suite.ps1 -SkipBuild -Verbose 2 -OutputFile results.txt
```

The full test suite includes:
- All smoke tests
- Extended scale factor validation (500-10000)
- Extended thread configuration (1-16 threads)
- Security input validation (server, database, username injection prevention)
- Custom SQL scripts path validation
- Stress tests (large scale factors, high thread counts)
- Azure-specific tests (when applicable)
- Verbose and timestamp output validation

### Performance Comparison

Compare load performance between local SQL Server and Azure/Fabric:

```powershell
# Compare localhost vs Azure SQL Database
.\compare_performance.ps1 -ServerName "server.database.windows.net" -DatabaseName "tpc"

# Compare localhost vs Fabric SQL with access token
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
.\compare_performance.ps1 -ServerName "endpoint.msit-database.fabric.microsoft.com,1433" -DatabaseName "tpce-guid" -UseToken $token -SkipBuild

# Use custom local database name
.\compare_performance.ps1 -ServerName "server.database.windows.net" -DatabaseName "tpc" -LocalDatabase "MyTPCE"
```

The performance comparison runs identical workloads (scale 500, 8 threads) on both environments and reports:
- Execution time (seconds)
- Performance difference (percentage and multiplier)
- Throughput comparison (rows/sec)
- Row count verification

**Note:** Cloud databases (Azure SQL, Fabric SQL) typically show 3-5x slower performance than localhost due to:
- Network latency and round-trip overhead
- Full transaction logging (SIMPLE recovery model not supported)
- Different storage architecture compared to on-premises SQL Server

## Project Structure

```
tpcesimbuild/
├── README.md                   # This file - project overview
├── setup.md                    # VS Code development environment setup
├── build.md                    # Building from source (prerequisites, build.ps1, CMake)
├── tpcesimbuild.md             # Complete user manual and usage guide
├── CMakeLists.txt              # CMake build configuration
├── build.ps1                   # Automated build script
├── check-prerequisites.ps1     # Build environment checker
├── smoke_test.ps1              # Comprehensive test suite
├── include/
│   ├── odbc_helper.h           # ODBC wrapper
│   ├── tpce_tables.h           # Table definitions
│   ├── schema_builder.h        # Build orchestration
│   └── data_generator.h        # TPC-E data generation
└── src/
    ├── main.cpp                # Entry point
    ├── odbc_helper.cpp         # ODBC implementation
    ├── tpce_tables.cpp         # All 33 table DDL + indexes + constraints
    ├── schema_builder.cpp      # Database creation + filegroup management
    └── data_generator.cpp      # Data generation per TPC-E spec
``` build.ps1                   # Automated build script
├── check-prerequisites.ps1     # Build environment checker
├── smoke_test.ps1              # Comprehensive test suite
├── include/
│   ├── odbc_helper.h           # ODBC wrapper
│   ├── tpce_tables.h           # Table definitions
│   ├── schema_builder.h        # Build orchestration
│   └── data_generator.h        # TPC-E data generation
└── src/
    ├── main.cpp                # Entry point
    ├── odbc_helper.cpp         # ODBC implementation
    ├── tpce_tables.cpp         # All 33 table DDL + indexes + constraints
    ├── schema_builder.cpp      # Database creation + filegroup management
    └── data_generator.cpp      # Data generation per TPC-E spec
```

## TPC-E Scale Factor

The scale factor determines database size (number of customers):

| Scale Factor | Customers | Approx. Database Size | Use Case |
|--------------|-----------|----------------------|----------|
| 500 | 500 | ~500 MB | Testing, development |
| 1,000 | 1,000 | ~1 GB | Small benchmarks |
| 5,000 | 5,000 | ~5 GB | Medium benchmarks |
| 10,000 | 10,000 | ~10 GB | Large benchmarks |
| 50,000 | 50,000 | ~50 GB | Official TPC-E runs |

**Note**: The tool supports scale factors from 500 to 50,000 customers (configurable limit for safety).

## References

- [TPC-E Specification](https://www.tpc.org/tpce/)
- [TPC-E Documentation](https://www.tpc.org/tpc_documents_current_versions/current_specifications5.asp)
- [SQL Server ODBC Driver](https://learn.microsoft.com/en-us/sql/connect/odbc/)

## License

Licensed under the MIT License. See [LICENSE](LICENSE) for details.

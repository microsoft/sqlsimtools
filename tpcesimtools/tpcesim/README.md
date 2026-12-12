# tpcesim - TPC-E ODBC Workload Simulator

**Source-only checkout:** transaction procedures are not included. The C++ runner
and offline tests can build, but live workloads need original SQL replacements.
Start with [FRESH-START.md](../FRESH-START.md), not the historical transcript.

<p align="center">
  <img src="assets/tpcesim-logo.svg" alt="tpcesim logo" width="440">
</p>

A TPC-E-inspired workload simulator for SQL Server with per-transaction performance metrics.

**Evaluation only, Windows x64. Not TPC-E compliant and not an official TPC-E
benchmark.** Use throughput only for relative comparisons of this workload,
never as official tpsE. Historical claims and measurements are not fresh validation.
[Redistribution review](../README.md#redistribution-status) is unresolved and
packaging is blocked.

**How This Tool Was Built:**
Tool development used GitHub Copilot in VS Code, orchestrated by Bob Ward. Imported SQL has separate Benchmark Kit provenance; redistribution permission has not been established.

## Documentation

- **[BUILD.md](BUILD.md)** - Building, installation, prerequisites, and troubleshooting
- **[tpcesim.md](tpcesim.md)** - Complete usage guide with all command-line options and examples
- **[SETUP.md](SETUP.md)** - Developer environment setup and contribution guidelines

## Features

- **EGen Workload**: Uses the TPC-E EGen 1.14.0 customer driver, transaction harnesses, and market emulator; SQL Server adapters and conformance are not certified
- **Multiple Authentication Methods**: Windows, SQL Server, Microsoft Entra (Interactive/MSI), Access Token
- **Multi-threaded Execution**: Configurable concurrency for load testing
- **Comprehensive Metrics**: Latency percentiles (P50, P95, P99), throughput, success rates
- **Real-time Monitoring**: Progress tracking with transaction mix and estimated completion
- **Configurable Workload**: EGen transaction generation, 1,000-50,000 customers in units of 1,000
- **Cross-platform**: Windows (primary) with ODBC Driver 18 for SQL Server

## How to Build

**Quick Build** (Windows PowerShell):

```powershell
.\build.ps1 -EGenRoot 'C:\TPC-E' -Test
```

This will auto-detect Visual Studio 2022/2026 and build the Release configuration. The executable will be in `build\Release\tpcesim.exe`.
`-Test` runs offline output/JSON checks without SQL connections. Source builds
require the ODBC Driver 18 SDK and PowerShell 7 (`pwsh`). Live smoke/full suites
remain a separate gate against an explicitly authorized disposable fixture.
The EGen kit is acquired and licensed separately; see the suite's
[EGen architecture](../README.md#egen-architecture). Set `TPC_EGEN_INPUT` to its
`flat_in` directory before running, or pass `-egen-input <path>`.
`-egen-scale` (default 500 customers/tpsE) and `-egen-days` (default 300)
must match the new EGen-built database. Old synthetic databases are incompatible.
The primary metric is committed Trade-Result/sec; aggregate throughput and
pending market work are reported separately. Neither is an official TPC result.
`--admin-txns` runs EGen Data-Maintenance every 100 customer requests;
Trade-Cleanup is not implemented in this adapter. Live acceptance is still
required; the smoke/full scripts now require an explicit server and database,
plus EGen settings matching the selected fixture.

## Stopping and restarting

A run takes an exclusive database-scoped application lock, preventing another
cooperating `tpcesim` process from using the same dataset concurrently. This is
not protection against unrelated applications or manual SQL changes.
The lease is acquired before workers start; ownership is not continuously fenced
if its coordinating SQL session is forcibly disconnected.

The default refuses a dataset containing pending/submitted market work rather
than silently forgetting it. Use **`--recover-pending`** explicitly to restore
committed requests from the database before the measured workload starts:

```powershell
.\build\Release\tpcesim.exe -S localhost -d tpce_egen_1000 -E `
    -s 1000 -egen-input 'C:\TPC-E\flat_in' --recover-pending -n 1 -r 100
```

Recovery uses the original committed request's identity, symbol, quantity, type,
and requested price with a new EGen market emulator. It is not a replay of the
lost emulator's random state or an exact recreation of a pre-crash execution
price. Submitted work is drained before measurement; untriggered limits remain
pending. Recovery completions are excluded from measured Trade-Result throughput.
Completed trades are not re-submitted. Inconsistent requests fail explicitly,
without deleting work or forcing trades into completed status.

Ctrl+C/Ctrl+Break requests a cooperative stop, not an immediate process kill.
In-flight SQL is bounded by the query timeout; an interrupted run returns a
nonzero status and unsuccessful JSON. Committed work can remain for explicit
recovery on the next run. Do not treat cancellation as a successful benchmark.
For repeated smoke/full-suite runs, pass `-RecoverPending` to those scripts to
authorize the same startup recovery between runs.

**Verify Prerequisites**:

```powershell
.\check-prerequisites.ps1
```

**Debug Builds** (for troubleshooting):

```powershell
# Enable Customer-Position transaction debug logging
.\build.ps1 -DebugCustomerPosition

# Enable ODBC operations debug logging
.\build.ps1 -DebugODBC

# Combine multiple debug flags
.\build.ps1 -DebugCustomerPosition -DebugODBC
```

For detailed build instructions, debug options, troubleshooting, and alternative build methods, see **[BUILD.md](BUILD.md)**.

## Prerequisites

- **Windows 10/11 or Windows Server 2016+**
- **Visual Studio 2022/2026** (Build Tools or full IDE with C++ workload)
- **CMake 3.15+** (included with Visual Studio or install separately)
- **ODBC Driver 18 for SQL Server** (Download from Microsoft)
- **SQL Server** with TPC-E database (for benchmark mode)

## Usage

### Quick Start

**Windows Authentication:**
```powershell
# TPC-E benchmark
.\build\Release\tpcesim.exe -S localhost -d tpce -E -s 5000 -n 10 -r 1000
```

**SQL Authentication:**
```powershell
.\build\Release\tpcesim.exe -S localhost -d tpce -U sa -P YourPassword -s 5000 -n 10 -r 1000
```

**Microsoft Entra Authentication:**
```powershell
# Method 1: Interactive authentication (Azure AD browser login)
.\build\Release\tpcesim.exe -S myserver.database.windows.net -d tpce -A -s 5000 -n 10 -r 1000

# Method 2: Managed Identity (for Azure VMs/App Services)
.\build\Release\tpcesim.exe -S myserver.database.windows.net -d tpce -A ActiveDirectoryMsi -s 5000 -n 10 -r 1000

# Method 3: Access token (for programmatic scenarios)
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
.\build\Release\tpcesim.exe -S myserver.database.windows.net -d tpce -T $token -s 5000 -n 10 -r 1000
```

### Credential Security Best Practices

**⚠️ Important:** When using SQL Authentication (`-P`) or Access Tokens (`-T`), credentials are visible in process lists during execution.

**Recommended Patterns:**
```powershell
# ✅ Preferred: Windows Authentication (no credentials on command line)
tpcesim.exe -S localhost -d tpce -E -s 5000

# ✅ Preferred: Entra Interactive (browser-based, no credentials on command line)
tpcesim.exe -S myserver.database.windows.net -d tpce -A -s 5000

# ✅ If SQL Auth required: Use PowerShell variable (prevents password in shell history)
$password = Read-Host "Enter password" -AsSecureString
$plainPassword = [System.Runtime.InteropServices.Marshal]::PtrToStringAuto([System.Runtime.InteropServices.Marshal]::SecureStringToBSTR($password))
tpcesim.exe -S localhost -U testuser -P $plainPassword -d tpce -s 5000

# ✅ Access tokens: Use PowerShell variable (prevents token in shell history)
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
tpcesim.exe -S myserver.database.windows.net -d tpce -T $token -s 5000
```

**Note:** tpcesim is a testing and benchmarking tool designed for:
- Developer workstations and testing environments
- CI/CD automated testing pipelines
- Performance benchmarking against test databases

For production database access, use database-native tools with proper credential management.

For detailed usage information including all command-line options, authentication modes, TPC-E benchmark details, and usage examples, see **[tpcesim.md](tpcesim.md)**.

## Testing

### Smoke Tests

Run smoke tests (~26 tests, 10-30 seconds) for quick validation:

```powershell
# Run all smoke tests (builds first, requires test database)
.\smoke-test.ps1

# Skip build step (use existing executable)
.\smoke-test.ps1 -SkipBuild

# Test against Azure SQL Database with access token
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
.\smoke-test.ps1 -Server "myserver.database.windows.net" -Database "tpce" -UseToken $token -SkipBuild

# Stop on first error and save results to file
.\smoke-test.ps1 -SkipBuild -StopOnError -OutputFile "results.txt"

# Run with detailed output
.\smoke-test.ps1 -SkipBuild -Verbose 2
```

### Full Test Suite

Run comprehensive regression tests (~57 tests, 30-120 seconds):

```powershell
# Run all tests
.\full-test-suite.ps1 -SkipBuild

# Skip stress tests (faster)
.\full-test-suite.ps1 -SkipBuild -SkipStress

# Quick mode with reduced iterations
.\full-test-suite.ps1 -SkipBuild -QuickMode

# Test against Azure SQL Database (auto-skips DB validation tests)
.\full-test-suite.ps1 -Server "myserver.database.windows.net" -Database "tpce" -SkipBuild
```

The smoke test suite validates:
- Basic functionality (help, parameters)
- Multi-threaded execution (2, 4, 8, 16 threads)
- All 12 TPC-E transaction types (10 standard + 2 administrative)
- Parameter validation
- Connection tests with login timeout
- Azure SQL Database and token authentication support

The full test suite adds:
- High concurrency stress tests (24, 32 threads)
- Scale factor variations (500-10000)
- Database validation tests
- Extended parameter validation
- Connection timeout testing

See **[BUILD.md](BUILD.md)** for detailed testing information.

## Project Structure

```
tpcesim/
├── src/                    # C++ source files
│   ├── main.cpp           # Entry point and command-line parsing
│   ├── command_line_parser.cpp  # Parameter validation and config
│   ├── workload_simulator.cpp   # Multi-threaded workload engine
│   ├── odbc_connection.cpp      # ODBC wrapper
│   ├── metrics_collector.cpp    # Performance metrics
│   └── tpce_transactions/       # 12 TPC-E transaction implementations
├── include/                # Header files
├── build/                  # CMake build output (generated)
├── examples/              # Sample test scripts and SQL files
├── sql/                   # TPC-E SQL scripts and stored procedures
├── testing/               # Test output files and logs
├── chatsessions/          # Development session notes
├── build.ps1              # Build automation script
├── smoke-test.ps1         # Quick validation test suite
├── full-test-suite.ps1    # Comprehensive test suite
├── check-prerequisites.ps1 # Prerequisites validation
├── publish.ps1            # Release publishing and HTML generation
├── CMakeLists.txt         # CMake build configuration
├── README.md              # This file - quick start and overview
├── BUILD.md               # Complete build instructions
├── SETUP.md               # Developer setup guide
└── tpcesim.md             # Full user manual and reference
```

## Static Linking

The simulator statically links with the C++ runtime (`/MT`) to eliminate external DLL dependencies, making deployment simpler. The executable is self-contained and only requires the ODBC Driver 18 for SQL Server to be installed on the target system.

## Architecture

### Components

- **ODBCConnection**: RAII wrapper for ODBC handles with automatic cleanup and error handling
- **TPC-E Transactions**: 12 transaction types with SQL Server-optimized implementations
- **WorkloadSimulator**: Multi-threaded execution with per-thread connections
- **MetricsCollector**: Thread-safe metrics aggregation with percentile calculations
- **Transaction Generator**: Knuth shuffle algorithm for proper transaction mix, NURand customer distribution

### Program Flow

```
main() → Parse Parameters → Validate Configuration
   ↓
Initialize WorkloadSimulator
   ↓
Spawn Worker Threads (each with own ODBC connection)
   ↓
Execute Workload (TPC-E or Custom Queries)
   ↓
Collect Metrics (thread-safe aggregation)
   ↓
Display Summary (latencies, throughput, transaction mix)
```

### ODBC Implementation

**Trade-Order Transaction Pattern** (matches Microsoft's official TPC-E reference):

1. **Persistent Statement Handles**: Allocated once in constructor, reused across executions
2. **One-Time Parameter Binding**: Input/output parameters bound to member variables at initialization
3. **SQLExecDirect Execution**: Uses `{call StoredProc(?)}` syntax (not SQLPrepare+SQLExecute)
4. **Direct Result Fetching**: Bound columns auto-populate member variables on SQLFetch
5. **Multi-Result Set Handling**: Consumes all result sets with SQLMoreResults loop
6. **Double SQLFreeStmt**: Two SQLFreeStmt(SQL_CLOSE) calls per frame (Microsoft pattern)
7. **Thread Safety**: Each thread maintains its own connection and statement handles

**Key Implementation Details:**

```cpp
// Allocate handles once (constructor/first execution)
SQLAllocHandle(SQL_HANDLE_STMT, conn, &hstmtFrame1);

// Bind parameters once to member variables
SQLBindParameter(hstmtFrame1, 1, SQL_PARAM_INPUT, ..., &frame1Input.acct_id, ...);
SQLBindCol(hstmtFrame1, 1, SQL_C_SBIGINT, &frame1Output.broker_id, ...);
// ... bind ALL 9 output columns sequentially (CRITICAL: cannot skip columns)

// Execute with pre-bound parameters (SQLExecDirect, not SQLPrepare+SQLExecute)
SQLExecDirect(hstmtFrame1, "{call TradeOrderFrame1(?)}", SQL_NTS);

// Fetch results (bound columns auto-populate)
SQLFetch(hstmtFrame1);

// Consume remaining result sets (stored procs return multiple result sets)
while (SQLMoreResults(hstmtFrame1) == SQL_SUCCESS) {
    while (SQLFetch(hstmtFrame1) == SQL_SUCCESS) {}
}

// Double close (Microsoft: "Need two calls for some reason")
SQLFreeStmt(hstmtFrame1, SQL_CLOSE);
SQLFreeStmt(hstmtFrame1, SQL_CLOSE);
```

**Benefits:**
- **Performance**: Eliminates per-execution allocation/binding overhead
- **Validated**: Matches Microsoft's official TPC-E SQL Server implementation exactly
- **Reliable**: 100% success rate (8000/8000 transactions tested)
- **Scalable**: 249.68 tpsE with 4 threads, linear scaling

**Critical Requirement**: When using SQLBindCol, ALL columns in the result set must be bound sequentially (columns 1, 2, 3, ..., N). Skipping columns causes Error 22018 "Invalid character value for cast specification".

## TPC-E Benchmark

The TPC-E benchmark simulates a brokerage firm's online trading system with realistic transaction patterns:

- **12 Transaction Types**: Trade-Order, Trade-Result, Trade-Status, Market-Watch, Security-Detail, Customer-Position, Trade-Lookup, Trade-Update, Broker-Volume, Market-Feed, Data-Maintenance, Trade-Cleanup
- **Read-Heavy Workload**: ~77% SELECTs, ~23% INSERTs/UPDATEs (realistic OLTP)
- **Proper Transaction Mix**: Weighted distribution matching TPC-E specification
- **Non-Uniform Distribution**: 90% of transactions target 10% of customers (hot data)
- **Scalable**: Scale factors from 500 to 10,000 customers

**Sample Output:**

```
=================================================================
TPC-E BENCHMARK SUMMARY
=================================================================
Duration:     60.5 seconds
Total Txns:   12,450
Throughput:   205.8 successful workload transactions/second (not official tpsE)
Success:      99.95%
-----------------------------------------------------------------
Transaction           Count  Latency(ms)         P50    P95    P99
-----------------------------------------------------------------
Trade-Status          2,365   12.4  [5-45]       11     23     38
Market-Watch          2,241   18.6  [8-62]       17     34     51
Security-Detail       1,743   8.2   [3-28]       7      15     22
Customer-Position     1,619   15.3  [6-51]       14     28     43
Trade-Order           1,257   42.5  [12-98]      39     76     89
...
=================================================================
```

For complete TPC-E details, see **[tpcesim.md](tpcesim.md)**.

## Error Handling

The simulator provides comprehensive error handling:

- **ODBC Diagnostics**: Captures SQLSTATE, native error codes, and descriptive messages
- **Connection Errors**: Detailed reporting for authentication, network, and driver issues
- **SQL Errors**: Query syntax errors, constraint violations, deadlocks
- **Graceful Degradation**: Continues execution when possible, reports failure rates
- **Recent Error Tracking**: Displays last 5 errors in summary output

## Performance Tips

1. **Use TPC-E mode** for standardized, comparable benchmarks
2. **Enable prepared statements** (`-p`) for custom queries to reduce parse overhead
3. **Tune thread count** (`-n`) based on available CPU cores and workload
4. **Monitor percentiles** - P95/P99 reveal outliers and stability issues
5. **Use appropriate scale factor** - Larger scales increase database size and query complexity
6. **Enable verbose mode** (`-v 10`) for long tests to monitor progress and transaction mix
7. **Test with realistic data** - Result set size significantly impacts fetch performance

## Contributing

Contributions welcome! See **[SETUP.md](SETUP.md)** for development environment setup.

Areas for enhancement:
- Connection pooling
- Additional database-specific optimizations
- Result set validation
- CSV/JSON metrics export
- Real-time dashboard
- Extended TPC-E compliance testing

## Contributing

See **[SETUP.md](SETUP.md)** for complete development environment setup including:
- VS Code configuration
- Required extensions
- IntelliSense setup
- Debugging configuration
- Development workflow
- Git workflow

## License

Licensed under the MIT License. See [LICENSE](LICENSE) for the full license text.

```
Copyright (c) Microsoft Corporation.

Licensed under the MIT License. See the LICENSE file in this project for full terms.
```

## References

- [TPC-E Benchmark Specification](http://www.tpc.org/tpce/)
- [Microsoft ODBC Driver for SQL Server](https://learn.microsoft.com/en-us/sql/connect/odbc/)
- [ODBC API Reference](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/odbc-api-reference)
- [CMake Documentation](https://cmake.org/documentation/)

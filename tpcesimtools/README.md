# TPC-E Simulation Tools (tpcesimtools)

**Source-only checkout:** the imported transaction procedure folders are
intentionally excluded. Start with [FRESH-START.md](FRESH-START.md) to implement
original replacements from the official specification and EGen contracts.
Both tools can compile and run offline tests; live database setup/workloads
require the missing SQL implementation. Historical live results below describe
the original computer's local deployment, not runnable procedures in this repo.

A suite of tools for TPC-E benchmark database building and workload simulation on SQL Server, Azure SQL Database, and Microsoft Fabric.

**Evaluation copy, not a released preview.** Candidate scope is invitation-only
Windows x64, separate from sqlsimtools public packages and Studio. Historical
versions, platform claims, and performance measurements below are not evidence
of fresh validation. No preview version has been assigned.

**⚠️ Important:** These tools create a **TPC-E-inspired workload** for testing and benchmarking purposes. They are **NOT TPC-E compliant implementations** and cannot be used for official TPC-E benchmark submissions.

**How These Tools Were Built:**
Tool development used GitHub Copilot in VS Code, orchestrated by Bob Ward.
The imported stored procedures have separate Microsoft Benchmark Kit provenance;
see [Redistribution status](#redistribution-status).

## Database safety

Use only a dedicated disposable database on an authorized test server.
The default build creates a new database and refuses an existing name.
`-drop -d <name>` explicitly destroys and recreates that named database.
`-use-existing` requires an empty database with metadata visibility and never
deletes existing objects. A failed build can leave partial objects; inspect and
remove the disposable fixture explicitly before retrying. System databases are
not valid targets. Run live tests only after choosing an explicit disposable fixture.

## Redistribution status

**Unresolved: packaging is disabled in all three publish scripts.** This includes
invitation-only distribution; a private preview does not establish permission.
The SQL in `tpcesimbuild\sql` and `tpcesimbuild\sql-readcommitted` contains
Microsoft TPC-E Benchmark Kit 1.14.0-1040 copyright notices (2008-2015).
Their README identifies Lenovo's published TPC-E supporting files as the source,
but the import contains no accompanying redistribution grant for those files.
The suite's MIT license must not be assumed to relicense them.

Retain the original notices. Before enabling packaging, obtain the applicable
license or written authorization, confirm coverage of modifications and binary
and SQL distribution, and include required notices in every affected package.
The copied legacy `include\odbcss.h` has been removed; source builds now use
the separately installed ODBC Driver 18 SDK header and import library, without
copying SDK files into the suite or packages. No permission review is implied.

## Tools Overview

| Tool | Description | Location |
|------|-------------|----------|
| **tpcesimbuild** | TPC-E database builder (schema, data, stored procedures) | `tpcesimbuild/` |
| **tpcesim** | TPC-E inspired benchmark workload simulator | `tpcesim/` |

## EGen architecture

The source migration uses the separately downloaded **TPC-E EGen 1.14.0** kit
for data generation, customer transaction inputs, transaction-harness business
logic, and market emulation. The SQL Server schema, loading, ODBC frame adapters,
and measurements remain our responsibility. `tpcesimbuild` remains useful as the
one-time setup/loader; it is not part of the measured workload.

Obtain the kit from [TPC's current specifications and tools](https://www.tpc.org/tpc_documents_current_versions/current_specifications5.asp)
and accept its license separately. **THE TPC SOFTWARE IS AVAILABLE WITHOUT CHARGE FROM TPC.**
The kit is an external source dependency, not vendored or relicensed under this
suite's MIT license. The TPC license includes a conditional redistribution grant;
whether it covers the separately imported Microsoft SQL remains unresolved.
Existing packaging stops remain in place.

`-s` is the customer count, now a multiple of 1,000 (minimum/default 1,000).
It is **not** EGen's scale factor. Both tools must use the same `-egen-input`
directory, `-egen-scale` customers-per-tpsE setting (default 500), and
`-egen-days` initial-history workdays (default 300). Synthetic pre-migration
databases are not interchangeable with EGen databases; create a fresh disposable
fixture rather than overlaying or reusing populated databases.

The primary nonofficial metric is **committed Trade-Result transactions/sec**.
JSON exposes `trade_results_per_second`, `completed_trade_results`, and
`workload_transactions_per_second` separately. The legacy `tpsE` key aliases the
corrected Trade-Result rate, not aggregate transaction throughput. This is an
intentional semantic correction; old and new scores must not be compared.
Worker connection/setup and reporting/shutdown waits are outside measurement.
Finite runs can leave legitimate untriggered limit orders pending: those are
reported separately, never counted as completed or replaced with fabricated
market activity. Accepted submitted work must complete or report an error.
Using EGen does not establish official benchmark conformance or live correctness.

`--admin-txns` currently runs EGen Data-Maintenance every 100 customer requests,
not official wall-clock scheduling. **Trade-Cleanup is not implemented** in the
new adapter and is not included by that flag. This is another explicit boundary
of the derived workload, not full TPC-E transaction coverage.

### Restart and cancellation policy

Only one cooperating runner may hold the database-scoped run lease at a time.
The default startup rejects pending/submitted market work rather than silently
discarding it. **`--recover-pending`** explicitly authorizes recovery from committed
database rows before measurement. Submitted trades are sent through a fresh EGen
market emulator; pending limits are restored as limit orders, not force-completed.
This recreates requests, not the lost emulator's random state or exact prices.
Recovery completions are excluded from measured throughput. Completed trades are
never replayed, and inconsistent request state is an error.

Ctrl+C/Ctrl+Break requests a cooperative stop with a nonzero result and unsuccessful
JSON; in-flight operations are bounded by SQL query timeouts. Any committed market
work left by cancellation or failure requires explicit recovery on restart.
Do not terminate the process merely to obtain a successful-looking report.
The lease coordinates `tpcesim` instances, not arbitrary external SQL writers.
See [Stopping and restarting](tpcesim/README.md#stopping-and-restarting).

Expected Trade-Order rollbacks appear in the legacy failed-transaction counters,
not the committed-success numerator or SQL error count. Additional market
callbacks mean total transaction counts need not equal threads times iterations.

The runner owns each complete business transaction and checks its commit.
During procedure deployment, the builder removes only standalone transaction
boundary statements from imported procedure batches so individual frames cannot
commit early or leave a different SQL Server transaction count on return.
The imported SQL files and their notices are retained unchanged. Dataset metadata
identifies the adapter contract as well as EGen settings; databases built under
an older transaction contract must be rebuilt, not silently reused.

The imported Trade-Result procedure also names 64 duplicate `TRADE_TYPE` indexes
and a primary-key index name absent from this schema. Deployment removes only
those specific physical-index hints, letting SQL Server use the existing primary
key. Other hints and the original source files are preserved. The ODBC adapter
maps nullable customer strings to EGen's empty-string representation and maps an
absent Trade-Order symbol to SQL NULL for company-name/issue lookup.

### Initial live validation

The Windows x64 evaluation has now run against a local SQL Server 2025 instance
using Windows authentication, 1,000 customers, EGen scale 500, and 300 initial
trade-history days. A 100-request single-worker run committed 16 Trade-Results;
a subsequent two-worker run of 100 requests each committed 13. Both successful
runs reported zero SQL errors. Completion counts were checked against durable
trade rows, settlements, and completed-history entries, with trusted foreign keys.
The single-worker run also exercised an expected Trade-Order rollback; mismatched
dataset settings were rejected before customer workload execution.

These are small functional checks, not performance or conformance measurements.
They do not replace full live acceptance or other platform/authentication
coverage. Pending limit orders remain normal finite-run backlog. Earlier failed
diagnostic runs also left submitted trades, motivating the explicit restart
policy above.

Restart/failure checks on that same owned fixture confirmed default dirty-state
rejection, exclusive-lease contention, and rollback of an injected SQL error:
the affected trade, account/broker balances, holdings, settlement, and history
were unchanged. Explicit recovery then completed the old submitted trade once,
outside the measured numerator; repeated recovery did not duplicate its
settlement or completion history.

Real Ctrl+Break checks covered startup, active measurement, and a request blocked
by an owned table lock. All returned nonzero with unsuccessful cancellation JSON;
the blocked request hit its 30-second query timeout. A subsequent two-worker run
completed 16 measured Trade-Results, matching the durable completion delta, with
zero SQL errors. Final checks found trusted foreign keys, no open fixture
transactions or leaked injection trigger, zero submitted trades, and 27
legitimate pending limits. These are focused functional checks, not crash/power-loss,
all-failure-mode, performance, or compliance certification.

Use the standard 300-day history for this acceptance path. A one-day diagnostic
dataset loaded, but the official Trade-Status harness rejected its insufficient
per-account history (50 trades required). Lower `-egen-days` values are not a
validated shortcut for a complete mixed-workload run.

## Platform Support

- SQL Server 2019, 2022, 2025
- Azure SQL Database
- Azure SQL Managed Instance
- SQL database in Microsoft Fabric

## Prerequisites

- **Windows** (primary platform)
- **ODBC Driver 18 for SQL Server** - [Download](https://learn.microsoft.com/sql/connect/odbc/download-odbc-driver-for-sql-server)

## Quick Start

### Step 1: Build the TPC-E Database

```powershell
# Explicitly select the separately downloaded kit's input files
$env:TPC_EGEN_INPUT = 'C:\TPC-E\flat_in'

# Create a NEW disposable EGen fixture (size depends on history settings)
.\tpcesimbuild\build\Release\tpcesimbuild.exe -S localhost -E -d tpce_egen_1000 -s 1000

# Azure SQL: the explicitly selected disposable database must be EMPTY
.\tpcesimbuild\build\Release\tpcesimbuild.exe -S myserver.database.windows.net -A -d tpce_egen_1000 -s 1000 -use-existing
```

### Step 2: Run the TPC-E Workload

```powershell
# Run TPC-E workload (4 threads, 100 iterations)
.\tpcesim\build\Release\tpcesim.exe -S localhost -d tpce_egen_1000 -E -n 4 -r 100 -s 1000
```

## Documentation

| Tool | User Manual | Build Guide |
|------|-------------|-------------|
| tpcesimbuild | [tpcesimbuild.md](tpcesimbuild/tpcesimbuild.md) | [build.md](tpcesimbuild/build.md) |
| tpcesim | [tpcesim.md](tpcesim/tpcesim.md) | [BUILD.md](tpcesim/BUILD.md) |

## Building from Source

```powershell
# Build tpcesimbuild
cd tpcesimbuild
.\build.ps1 -EGenRoot 'C:\TPC-E' -Test

# Build tpcesim
cd ..\tpcesim
.\build.ps1 -EGenRoot 'C:\TPC-E' -Test
```

**Build Prerequisites:** Visual Studio 2022/2026 (or Build Tools) with C++ workload,
CMake 3.15+, PowerShell 7 (`pwsh`), and the x64 ODBC Driver 18 SDK.
The separately licensed EGen 1.14.0 source kit is also required; `TPC_EGEN_ROOT`
can replace `-EGenRoot`. CMake retains the selected kit directory for subsequent
builds. Missing or unsupported kits fail configuration instead of falling back
to synthetic data. Modern MSVC compatibility is isolated to compiler options
and a build-local whitespace fix in `EGenVersion.cpp`; the downloaded kit is
not edited.
`-Test` runs offline regression tests without connecting to SQL Server.
The updated smoke/full suites remain **unexecuted live acceptance tests**.
Runner suites require explicit `-Server`, `-Database`, and matching
`-Customers` (default 1000), `-EGenScaleFactor` (500), and
`-DaysInitialTrades` (300); `-EGenInput` defaults to `TPC_EGEN_INPUT`.
Builder suites use `-EGenInput`, `-EGenScale` (500), and `-EGenDays` (300);
live fixture operations require an explicit server and create unique disposable
databases using Windows authentication and `sqlcmd`. Their full suite supports
`-SkipDbOperations` for non-live checks. Do not run live suites on a shared or
production server without authorization; passing offline checks is not live
acceptance.

## Publishing

Packaging is currently blocked by the redistribution review above. These commands
are retained as a reference for after that gate is resolved:

```powershell
# Build both tools and create release package
.\publish.ps1

# Create release package without rebuilding
.\publish.ps1 -SkipBuild

# Publish only tpcesim
.\publish.ps1 -TpceSim

# Publish only tpcesimbuild
.\publish.ps1 -TpceSimBuild
```

Future isolated staging output: `<suite>/artifacts/win-x64-private-preview/`.
No public release scripts or asset lists include this suite.

## Directory Structure

```
tpcesimtools/
├── README.md                  # This file
├── publish.ps1                # Master publish script
├── tpcesimtools.md            # Combined documentation
├── tpcesim/                   # TPC-E workload simulator
│   ├── src/                   # C++ source code
│   ├── include/               # Header files
│   ├── examples/              # Example scripts
│   ├── build.ps1              # Build script
│   ├── publish.ps1            # Publish script
│   ├── tpcesim.md             # User manual
│   └── BUILD.md               # Build guide
└── tpcesimbuild/              # TPC-E database builder
    ├── src/                   # C++ source code
    ├── include/               # Header files
    ├── sql/                   # Stored procedure SQL files (12)
    ├── examples/              # Example scripts
    ├── build.ps1              # Build script
    ├── publish.ps1            # Publish script
    ├── tpcesimbuild.md        # User manual
    └── build.md               # Build guide
```

## Benchmark Presets

| Size | Scale | Database | Threads | Iterations | Approx DB Size |
|------|-------|----------|---------|------------|----------------|
| Small | 500 | tpce_500 | 4 | 100 | ~500 MB |
| Medium | 1000 | tpce_1000 | 10 | 500 | ~1 GB |
| Large | 5000 | tpce_5000 | 20 | 1000 | ~5 GB |

## License

The suite includes an MIT [LICENSE](LICENSE). Imported Benchmark Kit files retain
their own notices and unresolved distribution status described above; the MIT
text is not evidence that these files can be redistributed.

```
Copyright (c) Microsoft Corporation.

Licensed under the MIT License. See the LICENSE file in this project for full terms.
```
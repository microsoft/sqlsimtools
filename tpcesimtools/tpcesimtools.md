# TPC-E Simulation Tools

A suite of tools for TPC-E benchmark database building and workload simulation on SQL Server, Azure SQL Database, and Microsoft Fabric.

**⚠️ Important:** These tools create a **TPC-E-inspired workload** for testing and benchmarking purposes. They are **NOT TPC-E compliant implementations** and cannot be used for official TPC-E benchmark submissions.

**Evaluation only:** Windows x64 private-preview candidate, not a released package.
Redistribution permission for imported Benchmark Kit SQL is unresolved; all
publish scripts are blocked. See [README](README.md#redistribution-status).
Use only disposable test databases. Builds refuse existing database names unless
`-drop -d <name>` explicitly authorizes destruction. `-use-existing` requires an
empty database and never removes objects. Historical measurements have not been
revalidated in this checkout.

## EGen migration

The tools now require the separately acquired/licensed **TPC-E EGen 1.14.0**
kit. **THE TPC SOFTWARE IS AVAILABLE WITHOUT CHARGE FROM TPC.**
Build each tool from its own directory with
`.\build.ps1 -EGenRoot 'C:\TPC-E' -Test`. The kit is not vendored, modified
in place, or relicensed under the suite's MIT license.

`tpcesimbuild` loads EGen-generated data; `tpcesim` uses EGen customer inputs,
transaction harnesses, and market emulation. Both must use matching customer
count (`-s`, minimum/default 1,000 in multiples of 1,000), customers-per-tpsE
(`-egen-scale`, default 500), and initial history (`-egen-days`, default 300).
Old synthetic databases are incompatible. Create a fresh disposable fixture.

The primary nonofficial metric is **committed Trade-Result/sec**, exposed as
`trade_results_per_second` with numerator `completed_trade_results`.
`tpsE` is a legacy alias of that corrected rate; aggregate successful throughput
is `workload_transactions_per_second`. Do not compare pre-migration scores.
Finite runs can leave legitimate untriggered limit orders pending; these are
reported separately, not counted or artificially completed.
EGen integration does not establish official conformance or live SQL correctness.
Administrative mode provides Data-Maintenance every 100 customer requests;
Trade-Cleanup is not implemented in this adapter.
See [EGen architecture](README.md#egen-architecture).

## Stopping and restarting

A database-scoped application lock serializes cooperating runners. Startup
rejects committed pending/submitted market work unless **`--recover-pending`**
explicitly authorizes restoration before measurement. Recovery replays requests
through a fresh EGen market emulator, not the lost random state or exact prices;
its completions are excluded from measured throughput. Untriggered limits remain
pending, completed trades are not re-submitted, and invalid state is an error.

Ctrl+C/Ctrl+Break requests a cooperative stop. In-flight SQL is bounded by query
timeouts; cancellation returns a nonzero exit status and unsuccessful JSON.
Committed market work can require explicit recovery on the next run. The lease
does not fence external SQL writers and is not continuously revalidated.
See [Stopping and restarting](tpcesim/README.md#stopping-and-restarting).

## Tools

| Tool | Purpose | Documentation |
|------|---------|---------------|
| **tpcesimbuild** | Build TPC-E database schema and load data | [tpcesimbuild.md](tpcesimbuild/tpcesimbuild.md) |
| **tpcesim** | Run TPC-E workload simulation | [tpcesim.md](tpcesim/tpcesim.md) |

## Quick Start

```powershell
# Select the separately downloaded kit's input files
$env:TPC_EGEN_INPUT = 'C:\TPC-E\flat_in'

# Create a NEW authorized disposable fixture (history settings affect its size)
.\tpcesimbuild\build\Release\tpcesimbuild.exe -S localhost -d tpce_egen_1000 -E -s 1000

# Run the workload with matching dataset settings
.\tpcesim\build\Release\tpcesim.exe -S localhost -d tpce_egen_1000 -E -n 1 -r 100 -s 1000
```

Read the user manuals for a complete command reference and how to run this on Azure.

## Prerequisites

- **ODBC Driver 18 for SQL Server** - [Download](https://learn.microsoft.com/sql/connect/odbc/download-odbc-driver-for-sql-server)
- Database permissions: db_owner (for tpcesimbuild) or EXECUTE on stored procedures (for tpcesim)

## Platform Support

SQL Server 2019, 2022, and 2025. Azure SQL Database, Azure SQL Managed Instance, and SQL database in Fabric.

> **Note:** Older versions of SQL Server may work but have not been tested.

## License

The suite includes an MIT license, but imported SQL retains its original notices.
Do not assume the suite license grants redistribution rights to those files.

```
Copyright (c) Microsoft Corporation.

Licensed under the MIT License. See the LICENSE file in this project for full terms.
```

# TPC-E Workload Simulator (tpcesim) v1.0

**Source-only checkout:** the runner and offline tests are included, but SQL
transaction procedures are not. Implement original replacements before using
live examples. See [FRESH-START.md](../FRESH-START.md).

User Manual for TPC-E Workload Simulator (tpcesim).

**⚠️ Important:** tpcesim is a **TPC-E-inspired workload simulator** for testing and benchmarking purposes. It is **NOT a TPC-E compliant implementation** and cannot be used for official TPC-E benchmark submissions. See [TPC-E Compliance](#tpc-e-compliance) for details.

**Evaluation only:** Candidate platform is Windows x64. Historical functionality
claims and measurements below have not been revalidated. Packaging is blocked
pending [redistribution review](../README.md#redistribution-status).
The EGen migration changes the primary metric to committed Trade-Result/sec.
`trade_results_per_second` is that rate; `completed_trade_results` is its
numerator. The legacy `tpsE` key aliases the corrected primary rate; it no longer
means aggregate successful transactions/sec. Aggregate throughput remains
`workload_transactions_per_second`. `official_tpce_result` is `false`, and
`throughput_metric` is `committed_trade_results_per_second`.

**EGen settings:** Supply `-egen-input <kit-flat_in>` or `TPC_EGEN_INPUT`.
`-s` now means customers in multiples of 1,000 (minimum/default 1,000).
`-egen-scale` (customers/tpsE, default 500) and `-egen-days` (initial-history
workdays, default 300) must match the EGen-built database. Worker setup is outside
the fixed measurement interval; committed market work is counted before stopping
it. Untriggered limit orders are pending, not completed or artificially executed.
See the suite's [EGen architecture](../README.md#egen-architecture).

`--admin-txns` enables EGen Data-Maintenance every 100 customer requests, not
official wall-clock scheduling. Trade-Cleanup is currently unsupported and is
not invoked by this flag. Historical claims of full administrative coverage
below do not apply to this adapter.

Expected EGen Trade-Order rollbacks increment per-type `failed` and
`failed_transactions`, but not committed successes or SQL errors. Consequently,
`success=true` can coexist with planned rollbacks. Market callbacks add business
transactions, so totals need not equal threads multiplied by customer iterations.

**Historical reference:** Detailed examples, sample scores, mix percentages, and
platform claims below originate from the pre-EGen implementation and are not
EGen acceptance evidence. The migration settings and metric definitions above,
and current `-h` output, supersede conflicting historical examples. Do not compare
pre-migration scores with corrected EGen metrics.

**Restart safety:** A database-scoped exclusive application lock serializes
cooperating runners. By default, pending/submitted prior-run work blocks startup.
`--recover-pending` explicitly restores database-backed requests to a fresh EGen
market emulator before measurement; it does not reproduce the lost emulator's
random execution prices. Recovery completions are not measured throughput,
completed trades are not re-submitted, and untriggered limits remain pending.
Invalid request state fails without silently deleting work. See
[Stopping and restarting](README.md#stopping-and-restarting).

**Cancellation:** Ctrl+C/Ctrl+Break requests a cooperative stop. SQL operations
have a bounded query timeout, so shutdown is not necessarily immediate.
Cancelled runs return failure, preserve committed work for explicit recovery,
and must not be used as successful benchmark results.

**How This Tool Was Built:**
Tool development used GitHub Copilot in VS Code, orchestrated by Bob Ward. Imported SQL has separate Benchmark Kit provenance; redistribution permission has not been established.

## Table of Contents
- [Overview](#overview)
- [Installation](#installation)
- [Getting Started](#getting-started)
- [Command Reference](#command-reference)
- [TPC-E Workload Simulation](#tpc-e-workload-simulation)
- [Example Scripts](#example-scripts)
- [Usage Examples](#usage-examples)
- [JSON Output Format](#json-output-format)
- [Using Microsoft Entra Authentication](#using-microsoft-entra-authentication)
- [Understanding Performance Metrics](#understanding-performance-metrics)
- [Demonstrating Index Impact on Performance](#demonstrating-index-impact-on-performance)
- [Example Output](#example-output)
- [Troubleshooting](#troubleshooting)
- [Security and Best Practices](#security-and-best-practices)
- [Getting Help](#getting-help)

## Overview

TPC-E ODBC Workload Simulator (tpcesim) is a high-performance command-line tool for testing SQL Server performance using a **TPC-E-inspired workload**. It simulates the transaction patterns and mix ratios from the TPC-E (Transaction Processing Performance Council - E-commerce) specification using multi-frame stored procedure transactions. tpcesim is ideal for database administrators, performance engineers, and developers who need to evaluate SQL Server performance under realistic OLTP-style workloads.

**How This Tool Was Built:**
Tool development used GitHub Copilot in VS Code, orchestrated by Bob Ward. Imported SQL has separate Benchmark Kit provenance; redistribution permission has not been established.

**Key Capabilities:**
- **EGen Workload**: EGen customer transactions, market callbacks, and optional maintenance; no certified mix or conformance claim
- **Multiple Authentication Methods**: Windows, SQL Server, Microsoft Entra (Interactive/MSI), Access Token
- **Multi-threaded Execution**: Configurable concurrency for realistic load testing
- **Comprehensive Metrics**: Latency percentiles (P50, P95, P99), throughput, success rates
- **Real-time Monitoring**: Progress tracking with transaction mix and estimated completion
- **Multi-frame Transactions**: Uses stored procedures matching Microsoft's TPC-E reference implementation
- **Cross-platform Support**: Windows (primary) with ODBC Driver 18 for SQL Server

**Top 11 Cool Things You Can Do with tpcesim:**

| # | Cool Thing | Why It's Unique |
|---|------------|------------------|
| **1** | **Run a realistic TPC-E workload with 100+ concurrent users** | More realistic OLTP than TPC-C and TPROC-C - models modern brokerage systems with complex mixed read/write transactions |
| **2** | **Compare SQL deployments and configurations** | Use it to compare different SQL deployments or with different database or server configuration options |
| **3** | **Zero installation - xcopy deploy anywhere** | Single .exe, no installer, no dependencies beyond ODBC driver |
| **4** | **Test Azure SQL with modern Entra authentication** | Full Entra support (interactive, MSI, tokens) for cloud databases |
| **5** | **Get per-transaction type performance breakdown** | See exactly which TPC-E transactions are slow (Trade-Order vs Market-Watch, etc.) |
| **6** | **Measure detailed latency percentiles (p50, p95, p99)** | Know your real latency distribution, not just averages - critical for SLAs |
| **7** | **Include administrative transactions** | Use `--admin-txns` to test Data-Maintenance and Trade-Cleanup operations - good for testing concurrent locking scenarios |
| **8** | **Export results as JSON for monitoring/automation pipelines** | Machine-readable output for Grafana, Prometheus, CI/CD integration |
| **9** | **Scale from 1,000 to 50,000 customers** | Match the EGen-built database's customer count with `-s`, in units of 1,000 |
| **10** | **Demonstrate index impact with `-noindex` databases** | Build TPC-E with heap tables using `tpcesimbuild -noindex` and show 11x performance difference - great for DBA training |
| **11** | **Validate TPC-E database setup automatically** | Built-in database validation checks tables, stored procedures, and isolation levels |

**TPC-E vs Other Benchmarks:**
- **TPC-E**: Simulates realistic e-commerce brokerage workload (mixed read/write with complex transactions)
- **TPC-C**: Warehouse management (write-heavy, simpler transactions)
- **TPC-H**: Decision support (analytical queries, read-only)

tpcesim focuses on TPC-E-inspired patterns because they represent modern OLTP applications with a realistic mix of read/write operations, complex business logic, and varying transaction patterns.

### TPC-E Compliance

**⚠️ Important Limitations:**

tpcesim is **not TPC-E compliant**, not merely an unaudited official implementation.
It uses the separately licensed EGen 1.14.0 generators and harnesses with our
SQL Server adapters. The following is an architectural comparison, not a correctness,
isolation, timing, data-generation, or specification-conformance certification:

| Aspect | Official TPC-E | tpcesim Implementation |
|--------|---------------|------------------------|
| **Transaction Structure** | Multi-frame with stored procedures (4-6 frames per transaction) | ✅ Multi-frame stored procedures (same structure) |
| **Database Round Trips** | Multiple frames per transaction (e.g., Trade-Order has 4 frames) | ✅ Multiple frames per transaction (TradeOrderFrame1-4, etc.) |
| **Stored Procedures** | Required for all transactions | ✅ Uses stored procedures for all 12 transaction types |
| **Parameter Binding** | Pre-bound parameters with SQLBindParameter | ✅ Uses SQLBindParameter for all stored procedure calls |
| **Transaction Logic** | Specification-defined business logic | Imported and modified stored procedures; correctness/conformance not established |
| **Result Set Handling** | Fetches all rows from stored procedure result sets | ✅ Fetches all rows and drains all result sets (matches official harness behavior) |
| **EGen Driver** | Required TPC-E driver component | EGen 1.14.0 customer driver, transaction harnesses, and market emulator; integration not certified |
| **Audit Requirements** | Strict audit trail and validation | ❌ No audit compliance |
| **Official Submission** | Can be submitted for TPC-E results | ❌ Cannot be submitted (not audited) |

**Result Set Handling:**

tpcesim fetches all rows from all result sets returned by stored procedures, matching the behavior of the official TPC-E reference harness (Lenovo/Microsoft implementation by Sergey Vasilevskiy). Every frame that executes a stored procedure consumes all result rows via `SQLFetch` and drains all result sets via `SQLMoreResults`. This ensures that tpcesim accurately measures the full cost of TPC-E transactions including result transfer overhead, providing a realistic workload simulation.

**What tpcesim IS good for:**
- ✅ Realistic TPC-E workload simulation with proper stored procedures
- ✅ Testing ODBC connection performance and scalability
- ✅ Simulating multi-threaded OLTP workload patterns
- ✅ Testing transaction mix distribution (matches TPC-E percentages)
- ✅ Comparing SQL Server configurations (before/after changes)
- ✅ Development and testing with TPC-E schemas
- ✅ Load testing with realistic transaction variety and complexity

**What tpcesim is NOT:**
- ❌ Official TPC-E benchmark implementation (not audited)
- ❌ Suitable for TPC-E result submissions to TPC
- ❌ TPC-E audit compliant

**For Official TPC-E Benchmarking:**
Use the official TPC-E tools and specification from https://www.tpc.org/tpce/. For an example of an official published result with full supporting files (schema, stored procedures, configuration), see the [Lenovo ThinkSystem SR655 V3 TPC-E Result](https://www.tpc.org/tpce/results/tpce_result_detail5.asp?id=123052301).

## Installation

### Prerequisites

tpcesim.exe is a *standalone executable with no installation required* (xcopy deployable). The only software dependency is the ODBC Driver 18 for SQL Server.

**Supported Client Platforms:**
- Windows 10/11, Windows Server 2016+

Before using tpcesim, you must install:

#### 1. ODBC Driver 18 for SQL Server (Required)

**Download:** https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server

This driver is required for tpcesim to connect to SQL Server or Azure SQL Database.

**Installation Steps:**
1. Download the installer for your platform (Windows x64)
2. Run the installer
3. Accept the license agreement and complete installation
4. No configuration needed - tpcesim will automatically use the driver

**Verify Installation:**
```powershell
# Check if ODBC Driver 18 is installed
Get-OdbcDriver | Where-Object {$_.Name -like "*SQL Server*"}
```

You should see "ODBC Driver 18 for SQL Server" in the list.

#### 2. SQL Server Access (Required)

You need access to one of the following SQL Server platforms. Choose the option that best fits your testing needs:

**Option A: Local SQL Server**

tpcesim supports SQL Server 2016 and later through ODBC Driver 18, including bare metal servers, virtual machines (Hyper-V, VMware), SQL Server on Linux, and SQL Server in containers:

**Supported Versions:**
- **SQL Server 2025** (all editions)
- **SQL Server 2022** (all editions)
- **SQL Server 2019** (all editions)
- **SQL Server 2017** (all editions)
- **SQL Server 2016** (all editions)

> **Note:** Earlier versions (SQL Server 2014, 2012) may work but are not officially supported or tested.

**Supported Editions:**
- **Developer Edition** (free, full-featured, for non-production use only)
  - Download: https://www.microsoft.com/en-us/sql-server/sql-server-downloads
  - Best for: Development, testing, learning, TPC-E benchmarking
  - Features: All Enterprise features, cannot be used in production
  
- **Express Edition** (free, feature-limited)
  - Download: https://www.microsoft.com/en-us/sql-server/sql-server-downloads
  - Best for: Small applications, learning
  - Limitations: 10 GB database size limit, 1 GB memory limit, 4 cores max
  - **Note**: TPC-E databases typically exceed Express Edition limits
  
- **Standard Edition** (paid, mid-tier features)
  - Best for: Small to medium businesses, departmental applications
  - TPC-E scale factors: 500-5000 customers recommended
  
- **Enterprise Edition** (paid, full features)
  - Best for: Mission-critical applications, large-scale systems
  - TPC-E scale factors: 5000-50000 customers supported

**Option B: Azure SQL**
- **Azure SQL Database** (PaaS database service)
  - Create: Azure Portal → SQL databases → Create SQL Database
  - Guide: https://learn.microsoft.com/en-us/azure/azure-sql/database/single-database-create-quickstart
  - Authentication: Microsoft Entra (`-A`), SQL Authentication (`-U`/`-P`), Access Token (`-T`)
  - Server format: `yourserver.database.windows.net`
  - **Recommended tier for TPC-E**: Business Critical (vCore-based)

- **Azure SQL Managed Instance** (Fully managed SQL Server instance)
  - Create: Azure Portal → Azure SQL → Create SQL Managed Instance
  - Guide: https://learn.microsoft.com/en-us/azure/azure-sql/managed-instance/instance-create-quickstart
  - Authentication: Microsoft Entra (`-A`), SQL Authentication (`-U`/`-P`), Access Token (`-T`)
  - Public endpoint format: `yourinstance.public.xxx.database.windows.net,3342`
  - Private endpoint format: `yourinstance.xxx.database.windows.net`

- **SQL Server in Azure Virtual Machines** (IaaS SQL Server)
  - Create: Azure Portal → Virtual machines → Create → SQL Server image
  - Guide: https://learn.microsoft.com/en-us/azure/azure-sql/virtual-machines/windows/sql-vm-create-portal-quickstart
  - Authentication: Windows (`-E`), Microsoft Entra (`-A`), SQL Authentication (`-U`/`-P`)
  - Best for: Lift-and-shift migrations, full SQL Server feature compatibility

**Option C: Microsoft Fabric**
- **SQL Database in Fabric** (Autonomous database in Microsoft Fabric)
  - Create: Microsoft Fabric Portal → Create → SQL Database
  - Guide: https://learn.microsoft.com/en-us/fabric/database/sql/create
  - Authentication: Microsoft Entra (`-A`), Access Token (`-T`)
  - Server format: `yourserver.database.fabric.microsoft.com`

> **Not Supported:** tpcesim is designed for OLTP workloads and is **not compatible** with Fabric Warehouse, SQL Analytics Endpoint (Lakehouse), or Azure Synapse Analytics. These platforms are optimized for analytical workloads and do not support the TPC-E stored procedures and transaction patterns.

**Required Permissions:**

Regardless of which option you choose, your account needs:

*To run tpcesim:*
- `db_datareader`, `db_datawriter` on TPC-E database
- `EXECUTE` permission on TPC-E stored procedures

*To create a TPC-E database with tpcesimbuild:*
- `dbcreator` server role (for database creation)

> **Note:** If your account is `dbo` (database owner) of the TPC-E database, you already have all required permissions and no additional setup is needed.

**Setting Up Permissions for Non-dbo Users:**

See `examples/setup-tpcesim-permissions.sql` for a script that grants all required permissions to a user. The script includes grants for all TPC-E stored procedures and the necessary database roles.

#### 3. TPC-E Database (Required)

tpcesim requires a TPC-E database with the proper schema, data, and stored procedures. Use **tpcesimbuild** to create this database.

**Using tpcesimbuild (Recommended):**

tpcesimbuild is a companion tool that creates a complete TPC-E database compatible with tpcesim.

```powershell
# Build TPC-E database on localhost with Windows Authentication
tpcesimbuild.exe -S localhost -d TPCE -E -s 500

# Build with scale factor 5000 (larger database)
tpcesimbuild.exe -S localhost -d TPCE -E -s 5000 -drop

# Build on Azure SQL Database (requires existing empty database)
tpcesimbuild.exe -S myserver.database.windows.net -d TPCE -A -use-existing -s 1000

# Build on SQL database in Fabric
tpcesimbuild.exe -S myserver.database.fabric.microsoft.com -d TPCE -A -use-existing -s 1000
```

**What tpcesimbuild creates:**
- All 33 TPC-E tables with proper schema and constraints
- Reference data (STATUS_TYPE, TRADE_TYPE, TAXRATE, etc.)
- Generated data (customers, accounts, trades, securities, etc.)
- All required indexes and foreign keys
- TRADE_ID_SEQ sequence for trade ID generation
- All 12 TPC-E transaction stored procedures (25 frames total)
- Database options: READ_COMMITTED_SNAPSHOT, SNAPSHOT isolation

**TPC-E Database Requirements:**
- **Tables**: 33 TPC-E tables (CUSTOMER, CUSTOMER_ACCOUNT, TRADE, SECURITY, BROKER, etc.)
- **Stored Procedures**: All transaction frames (TradeOrderFrame1-4, CustomerPositionFrame1-2, etc.)
- **Sequence**: TRADE_ID_SEQ (auto-incrementing trade ID)
- **Scale factor**: 500-50,000 customers (configurable)
- **Database options**: READ_COMMITTED_SNAPSHOT and SNAPSHOT isolation enabled

### Downloading tpcesim

**Current Release:**
- Version: 1.0
- Platform: Windows x64
- Distribution: Single executable (tpcesim.exe)

**Installation:**
1. Download `tpcesim.exe` from the release package
2. Copy to a directory in your PATH (e.g., `C:\Tools\`)
3. Or run directly from the current directory

**No Installation Required:**
- tpcesim is xcopy deployable
- No registry entries
- No configuration files
- Just copy and run

## Getting Started

### Test Sizing Quick Reference

Choose a test size based on your goals and available resources:

| Test Size | Command | Transactions | Duration | Database Size | Recommended Resources |
|-----------|---------|--------------|----------|---------------|----------------------|
| **Small** | `-s 500 -n 4 -r 100` | 400 | ~2 sec | ~250 MB | 2 vCPU, 4 GB RAM, basic SSD |
| **Medium** | `-s 1000 -n 10 -r 500` | 5,000 | ~7 sec | ~500 MB | 4 vCPU, 8 GB RAM, standard SSD |
| **Large** | `-s 5000 -n 20 -r 1000` | 20,000 | ~22 sec | ~2.2 GB | 8+ vCPU, 16+ GB RAM, premium SSD |

**Sample Benchmark Results (SQL Server localhost with Admin Transactions):**

The following results were collected on a typical developer workstation with administrative transactions enabled (`--admin-txns`):

| Test Size | Database | Threads | Iterations | tpsE | Runtime | Success Rate |
|-----------|----------|---------|------------|------|---------|--------------|
| **Small** | tpce_500 | 4 | 100 | 199 | 2.01s | 100% |
| **Medium** | tpce_1000 | 10 | 500 | 2481 | 2.01s | 100% |
| **Large** | tpce_5000 | 20 | 1000 | 2851 | 7.01s | 100% |

*Test Configuration: Intel Core i9-14900HX (24 cores / 32 threads), 32 GB RAM, SQL Server 2025 Developer Edition, NVMe SSD. tpcesim and SQL Server running on the same machine (localhost). Tests include Data-Maintenance and Trade-Cleanup transactions (`--admin-txns`). Tested January 2026. Uses optimized SNAPSHOT isolation for Customer-Position transaction (see tpcesimbuild documentation).*

**Reproduce these results:**
```powershell
# Step 1: Build the TPC-E databases (from tpcesimbuild folder)
cd <path-to>\tpcesimbuild
.\examples\13-setup-performance-benchmark.ps1 -TestSize All

# Step 2: Run the benchmarks (from tpcesim folder)
cd <path-to>\tpcesim
.\examples\02-performance-benchmark.ps1 -TestSize Small -AdminTxns
.\examples\02-performance-benchmark.ps1 -TestSize Medium -AdminTxns
.\examples\02-performance-benchmark.ps1 -TestSize Large -AdminTxns
```

> **Important:** The scale factor (`-s`) must match how the database was built with tpcesimbuild. For example, if you built the database with `tpcesimbuild -s 1000`, use `tpcesim -s 1000`. tpcesim validates this automatically and will display a warning if there's a mismatch.

> **Note:** These tests run at maximum throughput with administrative transactions (`--admin-txns`) but without think times. For a more comparable test to the official TPC-E benchmark, add `--tpce-think-times` (0-10 second delays between transactions).

**Sample Benchmark Results (Azure SQL Database Hyperscale with Admin Transactions):**

The following results were collected from a 16 vCPU Azure VM connected to Azure SQL Hyperscale databases in the same region, using token authentication (`-T`) with administrative transactions enabled (`--admin-txns`):

| Test Size | Database | vCores | Threads | Iterations | tpsE | Runtime | Success Rate |
|-----------|----------|--------|---------|------------|------|---------|--------------|
| **Small** | tpce_500 | 8 | 4 | 100 | 199 | 2.01s | 100% |
| **Medium** | tpce_1000 | 16 | 10 | 500 | 712 | 7.02s | 100% |
| **Large** | tpce_5000 | 32 | 20 | 1000 | 1662 | 12.03s | 100% |

*Test Configuration: 16 vCPU Azure VM, Azure SQL Hyperscale (8/16/32 vCores), same region. Tests include Data-Maintenance and Trade-Cleanup transactions (`--admin-txns`). Tested January 2026. Uses optimized SNAPSHOT isolation for Customer-Position transaction.*

**Reproduce these results:**
```powershell
# Step 1: Build the TPC-E databases on Azure SQL (from tpcesimbuild folder)
cd <path-to>\tpcesimbuild
.\examples\13-setup-performance-benchmark.ps1 -Server <yourserver>.database.windows.net -AuthType Token -TestSize All

# Step 2: Run the benchmarks from Azure VM (from tpcesim folder)
cd <path-to>\tpcesim
.\examples\02-performance-benchmark.ps1 -Server <yourserver>.database.windows.net -AuthType Token -TestSize Small -AdminTxns
.\examples\02-performance-benchmark.ps1 -Server <yourserver>.database.windows.net -AuthType Token -TestSize Medium -AdminTxns
.\examples\02-performance-benchmark.ps1 -Server <yourserver>.database.windows.net -AuthType Token -TestSize Large -AdminTxns
```

**Azure SQL Database Hyperscale Guidance:**
- **Small test**: 8 vCores, 0 HA replicas
- **Medium test**: 16 vCores, 0 HA replicas
- **Large test**: 32 vCores, 0 HA replicas

> **Tip:** Use 0 HA replicas for benchmark testing to reduce cost and eliminate replication overhead.

**Azure Network Optimization for Maximum Performance:**

When benchmarking Azure SQL from an Azure VM, network latency can significantly impact results. Follow this checklist for optimal performance:

| Configuration | Impact | Target |
|--------------|--------|--------|
| ☐ **Same Region** | Required | VM and Azure SQL in identical region (e.g., both East US 2) |
| ☐ **Private Endpoint** | High | Keeps traffic on Azure backbone (<1ms vs 2-5ms public) |
| ☐ **Accelerated Networking** | Medium | Enable on VM for lower latency (most modern VMs support this) |
| ☐ **Firewall Rules** | Required | Allow VM's private IP or configure VNet service endpoint |

**Verify Network Latency:**
```powershell
# Test TCP connectivity
Test-NetConnection -ComputerName myserver.database.windows.net -Port 1433

# Quick latency test with tpcesim (check connection times in output)
tpcesim.exe -S myserver.database.windows.net -d tpce_500 -A -n 1 -r 10 -s 500
```

**Expected Results:**
- **Optimal setup (Private Endpoint)**: <2ms connection times
- **Public endpoint same region**: 2-5ms connection times
- **Cross-region or internet**: >10ms (not recommended for benchmarking)

> **Tip:** If connection times exceed 5ms, verify Private Endpoint configuration or check for network throttling.

> **Tip:** Start with a Quick test to validate connectivity and database setup, then scale up for meaningful performance comparisons.

### Your First TPC-E Benchmark Run

**Step 1: Verify ODBC Driver**

Ensure ODBC Driver 18 for SQL Server is installed:

```powershell
# Check if ODBC Driver 18 is installed
Get-OdbcDriver | Where-Object {$_.Name -like "*SQL Server*"}
```

You should see "ODBC Driver 18 for SQL Server" in the output.

**Step 2: Connect to Database**

> **Note:** The workload database must already exist with the required schema, data, and stored procedures. Use **tpcesimbuild** to create a TPC-E-inspired disposable fixture, not a compliant TPC-E database.

Test basic connectivity first:

```powershell
# Windows Authentication (local SQL Server) - explicit server
tpcesim.exe -S localhost -d tpce -E -s 500 -n 1 -r 5

# Windows Authentication (local SQL Server) - defaults to localhost
tpcesim.exe -d tpce -E -s 500 -n 1 -r 5

# Azure SQL Database with Entra Interactive
tpcesim.exe -S myserver.database.windows.net -d tpce -A -s 500 -n 1 -r 5
```

**Step 3: Run TPC-E Benchmark**

Choose a test size from the [Test Sizing Quick Reference](#test-sizing-quick-reference) above:

```powershell
# Quick test (validation) - ~30 seconds
tpcesim.exe -S localhost -d tpce -E -s 500 -n 4 -r 100

# Medium test (baseline comparison) - 2-5 minutes
tpcesim.exe -S localhost -d tpce -E -s 1000 -n 10 -r 500

# Large test (stress/capacity) - 10-20 minutes
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 20 -r 1000
```

**What Happens:**
1. **Validation Phase**: Checks database configuration, tables, and stored procedures
2. **Connection Phase**: 10 threads connect to database
3. **Benchmark Phase**: 1000 rounds × 10 threads = 10,000 transactions
4. **Results**: tpsE, per-transaction breakdown with latency percentiles

**Expected Output:**
```
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | TPC-E SQL Workload Simulator v1.0
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 1] Configuration
YYYY-MM-DD HH:MM:SS.mmm | Threads: 10
YYYY-MM-DD HH:MM:SS.mmm | Iterations per thread: 1000
YYYY-MM-DD HH:MM:SS.mmm | Mode: TPC-E Benchmark
YYYY-MM-DD HH:MM:SS.mmm | Scale Factor: 5000 customers
YYYY-MM-DD HH:MM:SS.mmm | ...
YYYY-MM-DD HH:MM:SS.mmm | Checking database configuration
YYYY-MM-DD HH:MM:SS.mmm | [OK] READ_COMMITTED_SNAPSHOT enabled
YYYY-MM-DD HH:MM:SS.mmm | [OK] SNAPSHOT isolation enabled
YYYY-MM-DD HH:MM:SS.mmm | [OK] All required tables found
YYYY-MM-DD HH:MM:SS.mmm | [OK] All required stored procedures found
YYYY-MM-DD HH:MM:SS.mmm | [OK] TRADE_ID_SEQ sequence found
YYYY-MM-DD HH:MM:SS.mmm | [OK] Database validation passed
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 2] Initializing worker threads
YYYY-MM-DD HH:MM:SS.mmm | Launched 10 worker thread(s)
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 3] Connecting to database
YYYY-MM-DD HH:MM:SS.mmm | Thread 0: Connected successfully (15 ms)
YYYY-MM-DD HH:MM:SS.mmm | ...
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 4] Executing workload
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 5] Workload execution completed
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | TPC-E-inspired Workload Results (not an official TPC-E benchmark)
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | Total Runtime: 45.23 seconds
YYYY-MM-DD HH:MM:SS.mmm | Overall Metrics:
YYYY-MM-DD HH:MM:SS.mmm | Total Transactions: 10000
YYYY-MM-DD HH:MM:SS.mmm | Successful: 10000
YYYY-MM-DD HH:MM:SS.mmm | Failed: 0
YYYY-MM-DD HH:MM:SS.mmm | Throughput (transactions/sec): 2483.83
YYYY-MM-DD HH:MM:SS.mmm |
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Per-Transaction Type Breakdown:
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Transaction Type              Count   Success   Avg(ms)   P50(ms)   P95(ms)   P99(ms)
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Broker-Volume                   263       263      1.45      0.75      2.04     22.59
YYYY-MM-DD HH:MM:SS.mmm | Customer-Position               721       721      1.65      1.22      3.05      9.25
YYYY-MM-DD HH:MM:SS.mmm | Market-Watch                    989       989      0.63      0.34      1.01      8.15
YYYY-MM-DD HH:MM:SS.mmm | ...
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
```

## Command Reference

### Syntax

```
tpcesim [CONNECTION] [AUTHENTICATION] [WORKLOAD] [OPTIONS]
```

### Connection Parameters

| Parameter | Description | Example |
|-----------|-------------|---------|
| `-S <server>` | SQL Server instance name or hostname<br>**Default**: `localhost` (when `-E`, `-A`, `-U`, or `-d` is used without `-S`) | `-S localhost` `-S myserver.database.windows.net`<br>*Can be omitted for localhost* |
| `-d <database>` | Database name (required for TPC-E) | `-d tpce` `-d testdb` |
| `-c <connection_string>` | Full ODBC connection string (alternative to -S/-d/-E/-U/-P) | `-c "Driver={...};Server=...;"` |

**Connection String Examples:**
```powershell
# Using individual parameters (recommended)
-S localhost -d tpce -E

# Omitting -S defaults to localhost
-d tpce -E

# Using full connection string
-c "Driver={ODBC Driver 18 for SQL Server};Server=localhost;Database=tpce;Trusted_Connection=Yes;TrustServerCertificate=Yes;"
```

### Authentication Parameters

| Parameter | Description | Example |
|-----------|-------------|---------|
| `-E` | Windows Authentication | `-E` |
| `-A [mode]` | Microsoft Entra Authentication<br>Modes: `ActiveDirectoryInteractive` (default), `ActiveDirectoryMsi`<br>For user-assigned MI: `-A ActiveDirectoryMsi -U <client_id>` | `-A`<br>`-A ActiveDirectoryInteractive`<br>`-A ActiveDirectoryMsi` |
| `-T <access_token>` | Access token authentication | `-T $token` |
| `-U <username>` | SQL Server username (use with `-P` for SQL auth)<br>Or client ID (use with `-A ActiveDirectoryMsi` for user-assigned MI) | `-U myuser`<br>`-U <client_id>` |
| `-P <password>` | SQL Server password | `-P mypass` |

**Authentication Priority (when multiple specified):**
1. Access Token (`-T`) - highest priority
2. Windows Authentication (`-E`)
3. Microsoft Entra (`-A`)
4. SQL Authentication (`-U`/`-P`)

**⚠️ Security Note:** See [Security and Best Practices](#security-and-best-practices) for credential handling recommendations.

### Connection Settings

| Parameter | Description | Default |
|-----------|-------------|---------|
| `-l <seconds>` | Login timeout | Driver default (0-86400) |

### Workload Options

| Parameter | Description | Default | Valid Range |
|-----------|-------------|---------|-------------|
| `-n <threads>` | Number of concurrent threads | 1 | 1 - INT_MAX |
| `-r <iterations>` | Number of iterations per thread | 100 | 1 - INT_MAX |

**Thread Count Guidelines:**
- Start with 1 thread to verify connectivity
- Use 10-20 threads for typical benchmarks
- Use 50-100 threads for high-load testing
- Monitor CPU and wait stats to determine optimal thread count

### TPC-E Options

| Parameter | Description | Default | Valid Range |
|-----------|-------------|---------|-------------|
| `-s <customers>` | EGen customer count; must match database | 1000 | 1000 - 50000, multiples of 1000 |
| `-egen-input <path>` | Licensed kit's `flat_in` directory | `TPC_EGEN_INPUT` | Required directory |
| `-egen-scale <number>` | Customers per tpsE; must match database | 500 | 1 - 1000000 |
| `-egen-days <number>` | Initial trade-history workdays; must match database | 300 | 1 - 3650 |
| `--recover-pending` | Restore committed prior-run market requests before measurement; see restart safety above | Off | N/A |
| `-w <milliseconds>` | Uniform think time between ALL transactions | 0 | 0 - INT_MAX |
| `--tpce-think-times` | Use approximate per-transaction think times (0-10 seconds, randomized) | Off | N/A |
| `--admin-txns` | Include Data-Maintenance every 100 customer requests; Trade-Cleanup is unsupported | Off | N/A |

**Scale Factor Guidelines:**
- **500-1000**: Small development/testing databases (~500 MB)
- **5000**: Standard TPC-E benchmark size (~2-3 GB)
- **10000**: Large-scale testing (~5-7 GB)
- **50000**: Maximum supported scale (~25-30 GB)

**Think Time Guidelines:**
- **0ms (default)**: Maximum throughput testing, stress testing
- **10-50ms (`-w`)**: Moderate load, simulating fast user interaction
- **100-1000ms (`-w`)**: Light load, simulating typical user behavior
- **`--tpce-think-times`**: Realistic TPC-E simulation with per-transaction think times (3-10 seconds for interactive transactions, 0 for automated)
  - Overrides `-w` if both specified
  - Adds ±20% randomization to simulate realistic user variability
  - Significantly reduces TPS (~0.3-0.5 TPS per thread vs 20+ TPS without think times)
  - Use for realistic load testing and capacity planning

**Administrative Transactions (`--admin-txns`):**

By default, tpcesim runs 10 customer-emulated transactions. The `--admin-txns` flag adds 2 administrative transactions (1% each):

- **Data-Maintenance**: Performs periodic maintenance on reference data tables
  - Updates 11 tables: ACCOUNT_PERMISSION, ADDRESS, COMPANY, CUSTOMER, CUSTOMER_TAXRATE, DAILY_MARKET, EXCHANGE, FINANCIAL, NEWS_ITEM, SECURITY, TAXRATE
  - Examples: Toggles access permissions, updates email domains, cycles tax rate codes, adjusts trading volumes
  - Simulates background database maintenance operations
  
- **Trade-Cleanup**: Removes old submitted trades
  - Deletes TRADE records in "SBMT" (submitted) status older than 60 days
  - Simulates batch cleanup of stale data
  
**When to use `--admin-txns`:**
- Full TPC-E transaction coverage testing (12 transactions instead of 10)
- Testing complete database workload including maintenance operations
- Validating that administrative operations don't interfere with customer transactions

**Note:** Both administrative transactions have 0ms think time (automated, no user interaction).

### Output Options

| Parameter | Description | Default |
|-----------|-------------|---------|
| `-o <file>` | Write all output to file including errors (like sqlcmd -o) | - |
| `-v [seconds]` | Verbose mode with optional progress interval | Off (30s default when enabled) |
| `-json` | JSON format output for automation | Off |
| `-h, -?, --help` | Show help message | - |

**Output File (`-o`):**

Redirects all console output (stdout and stderr) to specified file:
- Captures metrics, errors, and all other output
- Behavior matches sqlcmd `-o` parameter
- Useful for capturing results when running multiple instances or automation

Console shows only redirect confirmation:
```
2026-01-21 10:30:45.123 | === TPC-E SQL Workload Simulator v1.0 ===
2026-01-21 10:30:45.124 | Output redirected to: results.txt
2026-01-21 10:31:02.456 | Execution complete. See results.txt for results.
```

**Verbose Mode (`-v`):**
- **Command Line Echo**: Displays the exact command line used (useful for troubleshooting and logging)
- **Server Edition**: Shows SQL Server edition in results (e.g., "Enterprise Developer Edition (64-bit)")
- **Per-Thread Progress**: Shows completion percentage for each thread (20%, 40%, 60%, 80%, 100%)
- **Connection Details**: Shows connection success/failure per thread with timing
- **Custom Interval**: Optional seconds parameter controls progress update frequency (default: 30s)

**JSON Output (`-json`):**
- Machine-readable output for automation, monitoring, and CI/CD integration
- Combine with `-v` for enhanced diagnostics in JSON format
- See [JSON Output Format](#json-output-format) for detailed schema documentation

### Exit Codes

| Code | Meaning |
|------|---------|
| 0 | Success |
| 1 | Error (connection failed, invalid parameters, query execution error) |

### Examples

```powershell
# Basic TPC-E benchmark with Windows Authentication
tpcesim.exe -S localhost -d tpce -E -n 4 -r 1000

# TPC-E with scale factor and admin transactions
tpcesim.exe -S localhost -d tpce -E -n 4 -r 1000 -s 5000 --admin-txns

# Azure SQL with Entra Interactive
tpcesim.exe -S myserver.database.windows.net -d tpce -A -n 4 -r 1000

# Azure SQL with Access Token
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
tpcesim.exe -S myserver.database.windows.net -d tpce -T $token -n 4 -r 1000

# JSON output for automation
tpcesim.exe -S localhost -d tpce -E -n 4 -r 1000 -json

# Output to file
tpcesim.exe -S localhost -d tpce -E -n 4 -r 1000 -o results.txt
```

## TPC-E Workload Simulation

### Overview

TPC-E (Transaction Processing Performance Council - E-commerce) is an industry-standard OLTP benchmark that simulates a brokerage firm workload. tpcesim implements a TPC-E-inspired workload using multi-frame stored procedures matching Microsoft's reference implementation.

**⚠️ Implementation Note:** tpcesim uses multi-frame stored procedure transactions that closely approximate TPC-E workload patterns. While not officially TPC-E compliant for submission, it provides realistic performance testing using the same stored procedure architecture as Microsoft's TPC-E reference implementation.

The benchmark consists of 12 transaction types representing realistic e-commerce operations.

**TPC-E Transaction Types:**

| Transaction | Mix % | Description | Implementation |
|-------------|-------|-------------|----------------|
| **Broker-Volume** | 4.9% | Calculate broker trading volume | BrokerVolumeFrame1 stored procedure |
| **Customer-Position** | 13.0% | Retrieve customer account positions | CustomerPositionFrame1 stored procedure |
| **Market-Watch** | 18.0% | Monitor market activity for industry/sector | MarketWatchFrame1 stored procedure |
| **Security-Detail** | 14.0% | Retrieve detailed security information | SecurityDetailFrame1 stored procedure |
| **Trade-Lookup** | 8.0% | Look up trade details by various criteria | TradeLookupFrame1-4 stored procedures |
| **Trade-Order** | 10.1% | Submit new trade order | TradeOrderFrame1-4 stored procedures |
| **Trade-Result** | 10.0% | Process trade completion | TradeResultFrame1-6 stored procedures |
| **Trade-Status** | 19.0% | Query trade status | TradeStatusFrame1 stored procedure |
| **Trade-Update** | 2.0% | Update existing trade | TradeUpdateFrame1-3 stored procedures |
| **Data-Maintenance** | 0.5% | Maintain reference data (admin) | DataMaintenanceFrame1 stored procedure |
| **Trade-Cleanup** | 0.5% | Clean up old trades (admin) | TradeCleanupFrame1 stored procedure |
| **Market-Feed** | 0.0% | Process market data feed (external) | Not implemented (external system) |

**Transaction Mix:**
- tpcesim automatically selects transactions based on the official TPC-E mix percentages
- Each thread independently generates transactions according to the mix
- Administrative transactions (Data-Maintenance, Trade-Cleanup) are optional (`--admin-txns` flag)

**Read/Write Characteristics:**

The TPC-E workload is **read-heavy** with selective writes, representing realistic OLTP patterns:

| Transaction Type | Read/Write | Primary Operations | Lock Contention |
|------------------|------------|-------------------|-----------------|
| **Broker-Volume** | Read-only | SELECT aggregations | Minimal (shared locks) |
| **Customer-Position** | Read-only | SELECT trades and holdings | Minimal (shared locks) |
| **Market-Watch** | Read-only | SELECT securities and prices | Minimal (shared locks) |
| **Security-Detail** | Read-only | SELECT security details | Minimal (shared locks) |
| **Trade-Lookup** | Read-only | SELECT historical trades | Minimal (shared locks) |
| **Trade-Status** | Read-only | SELECT trade status | Minimal (shared locks) |
| **Trade-Order** | Read/Write | INSERT trade, UPDATE account | Moderate (row-level locks) |
| **Trade-Result** | Read/Write | UPDATE trade, holdings, broker | Moderate (row-level locks) |
| **Trade-Update** | Read/Write | UPDATE existing trade | Low (single trade update) |
| **Data-Maintenance** | Write-heavy | UPDATE 11 reference tables | Higher (table-level operations) |
| **Trade-Cleanup** | Write-heavy | DELETE old trades | Higher (bulk delete) |

**Overall Workload Mix (without `--admin-txns`):**
- **Read-only transactions**: ~76% (Broker-Volume, Customer-Position, Market-Watch, Security-Detail, Trade-Lookup, Trade-Status)
- **Read/write transactions**: ~24% (Trade-Order, Trade-Result, Trade-Update)

**With `--admin-txns` flag:**
- **Read-only transactions**: ~75%
- **Read/write transactions**: ~24%
- **Write-heavy transactions**: ~1% (Data-Maintenance, Trade-Cleanup)

**Note on Read/Write Ratio:** Even "read/write" transactions like Trade-Order perform mostly reads (SELECT statements to look up customer, account, security, and broker information) with only a few writes (INSERT trade, UPDATE account). The actual database I/O is approximately 85-90% reads across the full workload.

**Lock Contention Characteristics:**
- **Low contention**: Most transactions operate on different customer data (partitioned by customer ID)
- **Snapshot isolation**: SQL Server 2025's READ_COMMITTED_SNAPSHOT reduces blocking on reads
- **Optimized locking**: SQL Server 2025's optimized locking further reduces write contention
- **Admin transactions**: Introduce higher contention due to reference table updates and bulk deletes

**Performance Impact:**
- Read-heavy workload benefits from buffer pool caching and columnstore indexes
- Write operations generate transaction log activity and require checkpoint management
- Administrative transactions can cause blocking under heavy concurrent load
- SQL Server 2025 optimized locking significantly reduces write latency in mixed workloads

### Running TPC-E Benchmarks

**Basic Syntax:**
```powershell
tpcesim.exe -S <server> -d <database> <auth> -s <scale> -n <threads> -r <rounds>
```

**Step-by-Step:**

1. **Choose Scale Factor** (`-s`):
   - Determines number of customers in database
   - Must match your TPC-E database size
   - Typical values: 500, 5000, 10000, 50000

2. **Set Thread Count** (`-n`):
   - Simulates concurrent users
   - Start with 10 for baseline
   - Increase to test scalability (e.g., 50, 100)

3. **Set Rounds per Thread** (`-r`):
   - Total transactions = threads × rounds
   - Typical values: 100-1000 rounds

**Example Scenarios:**

**Baseline Performance Test:**
```powershell
# 10 threads, 1000 rounds = 10,000 transactions
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 10 -r 1000
```

**Scalability Test:**
```powershell
# Test with increasing thread counts
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 1 -r 10000   # 10k txn, 1 thread
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 10 -r 1000   # 10k txn, 10 threads
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 50 -r 200    # 10k txn, 50 threads
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 100 -r 100   # 10k txn, 100 threads
```

**Endurance Test:**
```powershell
# Long-running test (100k transactions)
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 20 -r 5000
```

**Administrative Transactions Enabled:**
```powershell
# Include Data-Maintenance and Trade-Cleanup
tpcesim.exe -S localhost -d tpce -E  -s 5000 -n 10 -r 1000 --admin
```

### Understanding TPC-E Results

**Sample Output:**
```
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | TPC-E-inspired Workload Results (not an official TPC-E benchmark)
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | Total Runtime: 45.23 seconds
YYYY-MM-DD HH:MM:SS.mmm | Overall Metrics:
YYYY-MM-DD HH:MM:SS.mmm | Total Transactions: 10000
YYYY-MM-DD HH:MM:SS.mmm | Successful: 10000
YYYY-MM-DD HH:MM:SS.mmm | Failed: 0
YYYY-MM-DD HH:MM:SS.mmm | Throughput (transactions/sec): 221.09
YYYY-MM-DD HH:MM:SS.mmm |
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Per-Transaction Type Breakdown:
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Transaction Type              Count   Success   Avg(ms)   P50(ms)   P95(ms)   P99(ms)
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Broker-Volume                   490       490      8.23      6.12     18.45     32.10
YYYY-MM-DD HH:MM:SS.mmm | Customer-Position              1305      1305     10.56      8.34     22.67     38.92
YYYY-MM-DD HH:MM:SS.mmm | Market-Watch                   1798      1798      5.89      4.23     14.56     25.78
YYYY-MM-DD HH:MM:SS.mmm | Security-Detail                1402      1402      7.45      5.67     16.89     29.34
YYYY-MM-DD HH:MM:SS.mmm | Trade-Lookup                    801       801      9.78      7.45     20.12     35.67
YYYY-MM-DD HH:MM:SS.mmm | Trade-Order                    1012      1012     12.34      9.56     26.78     45.23
YYYY-MM-DD HH:MM:SS.mmm | Trade-Status                   1892      1892      6.23      4.89     15.23     26.89
YYYY-MM-DD HH:MM:SS.mmm | Trade-Update                    300       300     11.45      8.90     24.56     41.23
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
```

**Key Metrics:**

1. **tpsE (Transactions per Second - E)**:
   - Primary TPC-E performance metric
   - Higher is better
   - See [Understanding tpsE](#understanding-tpse-transactions-per-second---e) for details

2. **Per-Transaction Breakdown**:
   - **Count**: Number of each transaction type executed
   - **Success**: Successfully completed transactions
   - **Avg(ms)**: Average latency in milliseconds
   - **P50(ms)**: Median latency (50th percentile)
   - **P95(ms)**: 95th percentile latency
   - **P99(ms)**: 99th percentile latency

3. **Latency Interpretation**:
   - Lower is better
   - P95/P99 close to average indicates consistent performance
   - Large gap between P50 and P99 suggests outliers/contention

4. **Success Rate**:
   - Should be 100% for valid benchmark
   - Lower rates indicate errors (check SQL Server logs)

**Interpreting Results:**

- **Good Baseline**: ~200-300 TPS with P95 < 50ms on modern hardware
- **Excellent Performance**: ~500+ TPS with P95 < 30ms
- **Bottlenecks**: Check per-transaction latencies to identify slow operations

**Comparison to Official TPC-E Results:**

tpcesim results **cannot be directly compared** to official TPC-E benchmark results. Here's why, using the [Lenovo ThinkSystem SR655 V3 TPC-E result](https://www.tpc.org/tpce/results/tpce_result_detail5.asp?id=123052301) as an example:

| Aspect | Official TPC-E (Lenovo SR655 V3) | tpcesim | Why Different |
|--------|----------------------------------------|---------|---------------|
| **Reported tpsE** | 13,000 tpsE | Varies widely | Different hardware, no audited compliance |
| **Transaction latency** | 0.01-0.04ms avg (sub-millisecond) | Typically 1-50ms | ODBC round-trip overhead, network latency |
| **Test infrastructure** | Dedicated tier-A load generators, tuned network | Single client machine | Official uses multiple dedicated driver machines |
| **Database** | 53 TB initial size, 6.5M customers | 500-50K customers | Scale affects contention and I/O patterns |
| **Measurement** | 2-hour steady state, audited | Minutes to hours | Different warm-up and measurement methodology |
| **Stored procedures** | Frame-based, heavily optimized | Same frame-based stored procedures | Both use multi-frame SPs; official has more tuning |

**Key Insight:** Official TPC-E results achieve sub-millisecond latencies because:
1. Stored procedures are pre-compiled and cached (tpcesim also uses stored procedures)
2. Data is memory-resident (1.5 TB RAM for hot data)
3. Dedicated load-generation tier with optimized network (minimal ODBC overhead)
4. Extensive performance tuning over weeks/months
5. Driver runs on same machine or ultra-low-latency network

**Use tpcesim for:**
- Relative comparisons (before/after configuration changes)
- Scalability testing (thread count vs throughput)
- Transaction mix validation
- Learning TPC-E transaction patterns
- **NOT** for claiming TPC-E performance numbers

### TPC-E Database Requirements

**Schema and Stored Procedure Requirements:**

tpcesim uses the TPC-E schema with multi-frame stored procedures matching the TPC-E specification. Each transaction type (e.g., Trade-Order, Customer-Position) executes multiple "frames" as separate stored procedure calls.

**Building a TPC-E Database:**

The easiest way to create a TPC-E database for use with tpcesim is to use **tpcesimbuild.exe**, the companion database builder tool:

```powershell
# Create TPC-E database with 500 customers (minimum scale factor)
tpcesimbuild.exe -S localhost -d tpce -E -s 500

# Create larger database with 5,000 customers
tpcesimbuild.exe -S localhost -d tpce -E -s 5000

# Azure SQL Database with Entra authentication
tpcesimbuild.exe -S myserver.database.windows.net -d tpce -A -s 500 -use-existing
```

**tpcesimbuild creates a TPC-E schema matching the official specification:**
- **All 33 TPC-E tables** organized into fixed, scaling, and growing filegroups
- **Microsoft TPC-E stored procedures** - identical to the [official Microsoft TPC-E Benchmark Kit](https://www.tpc.org/tpce/) used in published results (e.g., Lenovo SR655 V3)
- **Realistic data generation** following TPC-E data distributions (customers, brokers, securities, trades)
- **Proper filegroup organization** (PRIMARY, fixed_fg, scaling_fg, growing_fg)
- **Scale factors from 500 to 100,000 customers** (official benchmarks use 6.5M+ customers)

**Note:** While tpcesimbuild uses the official Microsoft TPC-E stored procedures and creates the complete 34-table schema, it generates data independently rather than using the official EGen tool. The database is suitable for workload simulation and performance testing, but not for official TPC-E benchmark submissions (which require audited compliance).

### Database Validation

**Automatic Validation:**

tpcesim automatically validates the database configuration and schema before starting the workload. This ensures your database is properly configured and prevents runtime errors.

**What Gets Validated:**

1. **Database Options** (Critical):
   - `READ_COMMITTED_SNAPSHOT` must be enabled
   - `ALLOW_SNAPSHOT_ISOLATION` must be enabled
   - These are required for TPC-E transaction isolation levels

2. **Required Tables** (Critical):
   - `SECURITY` - Required for Trade-Order (symbol lookup)
   - `TRADE` - Required for all trade transactions
   - `TRADE_TYPE` - Required for Trade-Order
   - `ACCOUNT` - Required for Trade-Order Frame1
   - `CUSTOMER` - Required for Trade-Order Frame1
   - `BROKER` - Required for Trade-Order/Broker-Volume
   - `CUSTOMER_ACCOUNT` - Required for Customer-Position
   - `HOLDING_SUMMARY` - Required for Customer-Position

3. **Required Stored Procedures** (Critical):
   - `TradeOrderFrame1` through `TradeOrderFrame4`
   - `BrokerVolumeFrame1`
   - `CustomerPositionFrame1`

4. **TRADE_ID_SEQ Sequence** (Warning):
   - Used for generating unique trade IDs
   - If missing, a warning is shown but execution continues
   - You can create it using: `sql\create_trade_sequence.sql`

**Sample Validation Output (all checks pass):**

```
YYYY-MM-DD HH:MM:SS.mmm | Checking database configuration
YYYY-MM-DD HH:MM:SS.mmm | [OK] READ_COMMITTED_SNAPSHOT enabled
YYYY-MM-DD HH:MM:SS.mmm | [OK] SNAPSHOT isolation enabled
YYYY-MM-DD HH:MM:SS.mmm | [OK] All required tables found
YYYY-MM-DD HH:MM:SS.mmm | [OK] All required stored procedures found
YYYY-MM-DD HH:MM:SS.mmm | [WARNING] TRADE_ID_SEQ sequence not found - run sql/create_trade_sequence.sql
YYYY-MM-DD HH:MM:SS.mmm | [OK] Database validation passed
```

**Validation Failures:**

If validation fails, tpcesim will stop and show specific error messages:

```
YYYY-MM-DD HH:MM:SS.mmm | Checking database configuration
YYYY-MM-DD HH:MM:SS.mmm | [OK] READ_COMMITTED_SNAPSHOT enabled
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] SNAPSHOT isolation is not enabled on database
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Run: ALTER DATABASE [tpce] SET ALLOW_SNAPSHOT_ISOLATION ON
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: TradeOrderFrame1
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: TradeOrderFrame2
YYYY-MM-DD HH:MM:SS.mmm | [VALIDATION FAILED]
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] SNAPSHOT isolation is not enabled on database
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Run: ALTER DATABASE [tpce] SET ALLOW_SNAPSHOT_ISOLATION ON
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: TradeOrderFrame1
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: TradeOrderFrame2
```

**Fixing Common Issues:**

**Missing Database Options:**
```sql
-- Enable READ_COMMITTED_SNAPSHOT
ALTER DATABASE [tpce] SET READ_COMMITTED_SNAPSHOT ON;

-- Enable SNAPSHOT isolation
ALTER DATABASE [tpce] SET ALLOW_SNAPSHOT_ISOLATION ON;
```

**Missing Tables:**
- Ensure you've loaded the TPC-E schema using the official EGen tools or reference scripts
- Check that you're connecting to the correct database

**Missing Stored Procedures:**
- Load the stored procedures from the TPC-E reference implementation
- See the `lenovo~tpce~*` directory for Microsoft's reference implementation
- Or refer to the TPC-E specification for procedure definitions

**Note:** Validation automatically runs before executing TPC-E workloads to ensure the database is properly configured.

## Example Scripts

The `examples/` directory contains ready-to-use PowerShell scripts demonstrating common tpcesim scenarios:

| Script | Purpose | Use Case |
|--------|---------|----------|
| **01-basic-test.ps1** | Simple connectivity test | Verify setup, quick functionality check |
| **02-performance-benchmark.ps1** | Standard benchmark with Quick/Medium/Large presets | Measure maximum throughput (tpsE) |
| **03-thread-scaling.ps1** | Thread optimization | Find optimal concurrency for your hardware |
| **04-realistic-simulation.ps1** | User behavior simulation | Capacity planning with think times |
| **05-admin-transactions.ps1** | Write workload testing | Test lock contention and mixed read/write |
| **06-azure-sql.ps1** | Azure SQL testing | Benchmark cloud databases |
| **07-stress-test.ps1** | Maximum load testing | Identify breaking points and bottlenecks |
| **08-compare-versions.ps1** | Version comparison | Compare SQL Server 2022 vs 2025 performance |
| **09-default-localhost.ps1** | Default server demo | Using tpcesim without -S parameter |

**SQL Scripts:**
- **setup-tpcesim-permissions.sql** - Grants all required permissions to a user for running tpcesim

**Quick Start:**
```powershell
# Navigate to examples directory
cd <path-to-tpcesim>\examples

# Run basic connectivity test
.\01-basic-test.ps1

# Run Small benchmark (~2 seconds, 400 transactions)
.\02-performance-benchmark.ps1 -TestSize Small

# Run Medium benchmark (~7 seconds, 5,000 transactions)
.\02-performance-benchmark.ps1 -TestSize Medium

# Run Large benchmark (~22 seconds, 20,000 transactions)
.\02-performance-benchmark.ps1 -TestSize Large
```

> **Note:** The `02-performance-benchmark.ps1` script automatically selects the appropriate database based on TestSize (tpce_500, tpce_1000, tpce_5000). Use `-Database` to override.

See `examples/README.md` for detailed documentation on all scripts.

## Usage Examples

### Quick Tests

**Verify Connectivity:**
```powershell
# Test connection (1 thread, 5 rounds)
tpcesim.exe -S localhost -d tpce -E -n 1 -r 5 -s 500
```

### TPC-E Benchmarks

**Development Testing:**
```powershell
# Quick test (500 customers, 5 threads, 100 rounds)
tpcesim.exe -S localhost -d tpce -E -s 500 -n 5 -r 100
```

**Standard Benchmark:**
```powershell
# TPC-E spec (5000 customers, 10 threads, 1000 rounds)
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 10 -r 1000
```

**High-Load Testing:**
```powershell
# Stress test (10000 customers, 50 threads, 500 rounds)
tpcesim.exe -S localhost -d tpce -E -s 10000 -n 50 -r 500
```

**Endurance Test:**
```powershell
# Long-running (5000 customers, 20 threads, 5000 rounds = 100k transactions)
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 20 -r 5000
```

### Azure SQL Database

**Entra Interactive:**
```powershell
# Browser-based authentication
tpcesim.exe -S myserver.database.windows.net -d tpce -A  -s 5000 -n 10 -r 1000
```

**Access Token (CI/CD):**
```powershell
# Acquire token
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)

# Run benchmark
tpcesim.exe -S myserver.database.windows.net -d tpce -T $token  -s 5000 -n 10 -r 1000
```

**Managed Identity (Azure VM):**
```powershell
# System-assigned managed identity
tpcesim.exe -S myserver.database.windows.net -d tpce -A ActiveDirectoryMsi  -s 5000 -n 10 -r 1000

# User-assigned managed identity (specify client ID)
tpcesim.exe -S myserver.database.windows.net -d tpce -A ActiveDirectoryMsi -U <client-id>  -s 5000 -n 10 -r 1000
```

### Comparing Configurations

**Before/After Comparison:**
```powershell
# Baseline (default settings)
tpcesim.exe -S localhost -d tpce -E  -s 5000 -n 10 -r 1000 > baseline.txt

# After index optimization
tpcesim.exe -S localhost -d tpce -E  -s 5000 -n 10 -r 1000 > after_indexes.txt

# Compare results
code -d baseline.txt after_indexes.txt
```

**Scalability Testing:**
```powershell
# Test thread scalability (1, 10, 20, 50 threads)
1,10,20,50 | ForEach-Object {
    Write-Host "Testing with $_ threads..."
    tpcesim.exe -S localhost -d tpce -E  -s 5000 -n $_ -r (10000 / $_) | Out-File "results_${_}threads.txt"
}
```

## JSON Output Format

### Overview

The `-json` option outputs benchmark results in structured JSON format for automated parsing, data analysis, and integration with monitoring systems.

**Two Output Modes:**
- **Compact Mode** (`-json`): Essential metrics only - ideal for automation and storage
- **Verbose Mode** (`-json -v`): Enhanced diagnostics including connection statistics, execution metrics, and per-transaction analytics

### Compact JSON Format (`-json`)

**Basic Usage:**
```powershell
# Save JSON results to file
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 10 -r 1000 -json > results.json

# Parse in PowerShell
$results = Get-Content results.json | ConvertFrom-Json
Write-Host "TPS-E: $($results.tpsE)"
```

**JSON Structure (Success):**
```json
{
  "version": "1.0",
  "official_tpce_result": false,
  "throughput_metric": "committed_trade_results_per_second",
  "start_time": "2026-01-21T14:30:15.123",
  "end_time": "2026-01-21T14:35:42.456",
  "elapsed_seconds": 327.33,
  "tpsE": 3.06,
  "trade_results_per_second": 3.06,
  "completed_trade_results": 1000,
  "workload_transactions_per_second": 30.55,
  "total_transactions": 10000,
  "successful_transactions": 10000,
  "failed_transactions": 0,
  "transactions": [
    {
      "type": "Broker-Volume",
      "count": 490,
      "successful": 490,
      "failed": 0,
      "avg_microseconds": 8234.50,
      "avg_milliseconds": 8.23,
      "min_microseconds": 560.00,
      "max_microseconds": 45200.00,
      "p50_microseconds": 6120.00,
      "p95_microseconds": 18450.00,
      "p99_microseconds": 32100.00
    },
    {
      "type": "Customer-Position",
      "count": 1305,
      "successful": 1305,
      "failed": 0,
      "avg_microseconds": 10560.00,
      "avg_milliseconds": 10.56,
      "min_microseconds": 3200.00,
      "max_microseconds": 52300.00,
      "p50_microseconds": 8340.00,
      "p95_microseconds": 22670.00,
      "p99_microseconds": 38920.00
    }
  ],
  "errors": {
    "total": 0,
    "list": []
  },
  "success": true
}
```

**JSON Structure (Error - Validation Failed):**
```json
{
  "version": "1.0",
  "start_time": "2026-01-21T14:30:15.123",
  "end_time": "2026-01-21T14:30:15.123",
  "errors": {
    "total": 3,
    "list": [
      {
        "type": "sql_error",
        "timestamp": "2026-01-21T14:30:15.123",
        "message": "READ_COMMITTED_SNAPSHOT is not enabled on database"
      },
      {
        "type": "sql_error",
        "timestamp": "2026-01-21T14:30:15.124",
        "message": "Run: ALTER DATABASE [dbname] SET READ_COMMITTED_SNAPSHOT ON"
      },
      {
        "type": "sql_error",
        "timestamp": "2026-01-21T14:30:15.125",
        "message": "Required stored procedure missing: TradeOrderFrame1"
      }
    ]
  },
  "success": false
}
```

**JSON Structure (Error - Connection Failed):**
```json
{
  "version": "1.0",
  "start_time": "2026-01-21T14:30:15.123",
  "end_time": "2026-01-21T14:30:15.123",
  "errors": {
    "total": 1,
    "list": [
      {
        "type": "sql_error",
        "timestamp": "2026-01-21T14:30:15.123",
        "message": "Failed to connect for validation: Login failed for user 'username'."
      }
    ]
  },
  "success": false
}
```

**Field Descriptions:**

| Field | Type | Description |
|-------|------|-------------|
| `version` | string | tpcesim version (e.g., "1.0") |
| `start_time` | string | Benchmark start time (ISO 8601 format) |
| `end_time` | string | Benchmark completion time (ISO 8601 format) |
| `elapsed_seconds` | number | Fixed workload measurement interval; excludes worker setup and report/shutdown waits |
| `tpsE` | number | Legacy alias of corrected `trade_results_per_second`; **not official TPC-E tpsE** |
| `trade_results_per_second` | number | Successfully committed Trade-Result count divided by measurement seconds |
| `completed_trade_results` | integer | Successfully committed Trade-Result count; failures and pending orders are excluded |
| `workload_transactions_per_second` | number | Aggregate successful transactions of all types per measurement second |
| `official_tpce_result` | boolean | Always `false`; these are nonofficial workload results |
| `throughput_metric` | string | `committed_trade_results_per_second` |
| `workload_generator` | object | When EGen is initialized: `name`, `version`, `customers`, `customers_per_tpse`, and `initial_trade_days` |
| `pending_limit_orders` | integer | Untriggered limit orders remaining at the end of a finite run; not completions |
| `submitted_market_executions` | integer | Executions accepted for market processing |
| `pending_market_executions` | integer | Submitted market executions not yet completed; nonzero after bounded drain is an error |
| `pending_submitted_trades` | integer | Legacy-compatible alias of `pending_market_executions`, excluding pending limit orders |
| `total_transactions` | integer | Total transaction attempts |
| `successful_transactions` | integer | Successfully completed transactions |
| `failed_transactions` | integer | Failed transaction attempts |
| `transactions` | array | Per-transaction type statistics |
| `warnings` | array | Warning messages (optional, only present if warnings exist) |
| `errors.total` | integer | Total error count |
| `errors.list` | array | Array of error objects with `type`, `timestamp`, and `message` fields |
| `success` | boolean | Overall benchmark success indicator |

**Error Object Fields (in `errors.list`):**

| Field | Type | Description |
|-------|------|-------------|
| `type` | string | Error type: `tool_error` (parameter/config) or `sql_error` (connection/database) |
| `timestamp` | string | When the error occurred (ISO 8601 format) |
| `message` | string | Error message text |

**Per-Transaction Fields:**

| Field | Type | Description |
|-------|------|-------------|
| `type` | string | Transaction type name |
| `count` | integer | Number of executions |
| `successful` | integer | Successfully completed count |
| `failed` | integer | Failed execution count |
| `avg_microseconds` | number | Average execution time (microseconds) |
| `avg_milliseconds` | number | Average execution time (milliseconds) |
| `min_microseconds` | number | Minimum execution time (microseconds) |
| `max_microseconds` | number | Maximum execution time (microseconds) |
| `p50_microseconds` | number | 50th percentile latency (microseconds) |
| `p95_microseconds` | number | 95th percentile latency (microseconds) |
| `p99_microseconds` | number | 99th percentile latency (microseconds) |

### Verbose JSON Format (`-json -v`)

**Enhanced Diagnostics:**
```powershell
# Save verbose JSON with enhanced metrics
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 10 -r 1000 -json -v > results-verbose.json
```

**Verbose JSON adds these fields:**
- `server_edition` - SQL Server edition information
- `connection_operations` - Detailed connection timing metrics
- `execution_operations` - Query execution statistics
- `success_rate` and `transactions_per_second` per transaction type

**Connection Operations:**
```json
"connection_operations": {
  "total": 10,
  "successful": 10,
  "failed": 0,
  "avg_latency_ms": 23.45,
  "min_latency_ms": 18.20,
  "max_latency_ms": 35.60,
  "p50_latency_ms": 22.10,
  "p95_latency_ms": 33.80,
  "p99_latency_ms": 35.60
}
```

**Execution Operations:**
```json
"execution_operations": {
  "total": 10000,
  "successful": 10000,
  "failed": 0,
  "avg_latency_ms": 12.34
}
```

**Enhanced Per-Transaction Fields (Verbose Mode):**
```json
"transactions": [
  {
    "type": "Trade-Order",
    "count": 1012,
    "successful": 1012,
    "failed": 0,
    "success_rate": 100.00,
    "transactions_per_second": 22.49,
    "avg_microseconds": 12340.00,
    "avg_milliseconds": 12.34,
    "min_microseconds": 2530.00,
    "max_microseconds": 76540.00,
    "p50_microseconds": 9560.00,
    "p95_microseconds": 26780.00,
    "p99_microseconds": 45230.00
  }
]
```

| Additional Verbose Field | Type | Description |
|-------------------------|------|-------------|
| `server_edition` | string | SQL Server edition (e.g., "Enterprise Developer Edition (64-bit)") |
| `connection_operations` | object | Connection timing with percentiles |
| `execution_operations` | object | Query execution summary |
| `success_rate` | number | Per-transaction success rate (0-100%) |
| `transactions_per_second` | number | Per-transaction TPS |

### PowerShell Data Extraction Examples

**Extract Key Metrics:**
```powershell
# Parse JSON and extract metrics
$results = Get-Content results.json | ConvertFrom-Json

# Display summary
Write-Host "=== Benchmark Summary ==="
Write-Host "TPS-E: $($results.tpsE)"
Write-Host "Duration: $($results.elapsed_seconds) seconds"
Write-Host "Success Rate: $(($results.successful_transactions / $results.total_transactions * 100).ToString('F2'))%"

# Find slowest transaction
$slowest = $results.transactions | Sort-Object max_microseconds -Descending | Select-Object -First 1
Write-Host "`nSlowest Transaction: $($slowest.type)"
Write-Host "  Max Duration: $($slowest.avg_milliseconds) ms (avg)"
Write-Host "  P99 Duration: $([math]::Round($slowest.p99_microseconds / 1000, 2)) ms"
```

**Compare Multiple Runs:**
```powershell
# Run baseline and optimized tests
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 10 -r 1000 -json > baseline.json
# ... apply optimizations ...
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 10 -r 1000 -json > optimized.json

# Compare results
$baseline = Get-Content baseline.json | ConvertFrom-Json
$optimized = Get-Content optimized.json | ConvertFrom-Json

$improvement = (($optimized.tpsE - $baseline.tpsE) / $baseline.tpsE * 100)
Write-Host "TPS-E Improvement: $($improvement.ToString('F2'))%"
Write-Host "Baseline: $($baseline.tpsE) | Optimized: $($optimized.tpsE)"
```

**Extract Transaction Details to CSV:**
```powershell
# Parse JSON and export transaction data
$results = Get-Content results.json | ConvertFrom-Json

# Create CSV for Excel analysis
$results.transactions | Select-Object type, count, successful, failed, avg_milliseconds, 
    @{N='p50_ms';E={[math]::Round($_.p50_microseconds/1000,2)}},
    @{N='p95_ms';E={[math]::Round($_.p95_microseconds/1000,2)}},
    @{N='p99_ms';E={[math]::Round($_.p99_microseconds/1000,2)}} |
    Export-Csv -Path transaction-analysis.csv -NoTypeInformation

Write-Host "Transaction data exported to transaction-analysis.csv"
```

**Monitor Trends Over Time:**
```powershell
# Collect daily benchmarks
$date = Get-Date -Format "yyyy-MM-dd"
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 10 -r 1000 -json > "benchmark-$date.json"

# Aggregate weekly results
$weekFiles = Get-ChildItem "benchmark-*.json" | Select-Object -Last 7
$trends = $weekFiles | ForEach-Object {
    $data = Get-Content $_.FullName | ConvertFrom-Json
    [PSCustomObject]@{
        Date = $_.BaseName -replace 'benchmark-', ''
        TpsE = $data.tpsE
        SuccessRate = ($data.successful_transactions / $data.total_transactions * 100)
        AvgLatencyMs = ($data.transactions | Measure-Object avg_milliseconds -Average).Average
    }
}

$trends | Format-Table -AutoSize
```

### SQL Server Integration Examples

**Import JSON into SQL Server:**
```sql
-- Create results table
CREATE TABLE BenchmarkResults (
    ResultID INT IDENTITY(1,1) PRIMARY KEY,
    TestDate DATETIME2 DEFAULT GETUTCDATE(),
    StartTime DATETIME2,
    EndTime DATETIME2,
    ElapsedSeconds DECIMAL(10,3),
    TpsE DECIMAL(10,2),
    TotalTransactions INT,
    SuccessfulTransactions INT,
    FailedTransactions INT,
    TotalErrors INT,
    JsonData NVARCHAR(MAX)
);

-- Import JSON file
DECLARE @json NVARCHAR(MAX) = (
    SELECT BulkColumn
    FROM OPENROWSET(BULK 'C:\benchmarks\results.json', SINGLE_CLOB) AS j
);

INSERT INTO BenchmarkResults (StartTime, EndTime, ElapsedSeconds, TpsE, 
    TotalTransactions, SuccessfulTransactions, FailedTransactions, TotalErrors, JsonData)
SELECT 
    CAST(JSON_VALUE(@json, '$.start_time') AS DATETIME2),
    CAST(JSON_VALUE(@json, '$.end_time') AS DATETIME2),
    CAST(JSON_VALUE(@json, '$.elapsed_seconds') AS DECIMAL(10,3)),
    CAST(JSON_VALUE(@json, '$.tpsE') AS DECIMAL(10,2)),
    CAST(JSON_VALUE(@json, '$.total_transactions') AS INT),
    CAST(JSON_VALUE(@json, '$.successful_transactions') AS INT),
    CAST(JSON_VALUE(@json, '$.failed_transactions') AS INT),
    CAST(JSON_VALUE(@json, '$.errors.total') AS INT),
    @json;
```

**Query Transaction Details:**
```sql
-- Extract per-transaction metrics from JSON
SELECT 
    br.ResultID,
    br.TestDate,
    br.TpsE,
    t.type AS TransactionType,
    t.[count] AS ExecutionCount,
    t.successful AS SuccessfulCount,
    t.avg_milliseconds AS AvgDurationMs,
    t.p95_microseconds / 1000.0 AS P95DurationMs,
    t.p99_microseconds / 1000.0 AS P99DurationMs
FROM BenchmarkResults br
CROSS APPLY OPENJSON(br.JsonData, '$.transactions')
WITH (
    type NVARCHAR(50) '$.type',
    [count] INT '$.count',
    successful INT '$.successful',
    failed INT '$.failed',
    avg_milliseconds DECIMAL(10,2) '$.avg_milliseconds',
    min_microseconds DECIMAL(12,2) '$.min_microseconds',
    max_microseconds DECIMAL(12,2) '$.max_microseconds',
    p50_microseconds DECIMAL(12,2) '$.p50_microseconds',
    p95_microseconds DECIMAL(12,2) '$.p95_microseconds',
    p99_microseconds DECIMAL(12,2) '$.p99_microseconds'
) AS t
ORDER BY br.TestDate DESC, t.avg_milliseconds DESC;
```

**Compare Performance Over Time:**
```sql
-- Analyze TPS-E trends
SELECT 
    CAST(TestDate AS DATE) AS TestDay,
    COUNT(*) AS TestCount,
    AVG(TpsE) AS AvgTpsE,
    MIN(TpsE) AS MinTpsE,
    MAX(TpsE) AS MaxTpsE,
    STDEV(TpsE) AS StdDevTpsE
FROM BenchmarkResults
WHERE TestDate >= DATEADD(DAY, -30, GETUTCDATE())
GROUP BY CAST(TestDate AS DATE)
ORDER BY TestDay DESC;
```

**Identify Performance Regressions:**
```sql
-- Find transactions with degrading performance
WITH TransactionTrends AS (
    SELECT 
        t.name AS TransactionType,
        br.TestDate,
        t.avg_duration_ms,
        LAG(t.avg_duration_ms) OVER (PARTITION BY t.name ORDER BY br.TestDate) AS PrevAvgDuration
    FROM BenchmarkResults br
    CROSS APPLY OPENJSON(br.JsonData, '$.transactions')
    WITH (
        name NVARCHAR(50) '$.name',
        avg_duration_ms DECIMAL(10,2) '$.avg_duration_ms'
    ) AS t
    WHERE br.TestDate >= DATEADD(DAY, -7, GETUTCDATE())
)
SELECT 
    TransactionType,
    TestDate,
    avg_duration_ms AS CurrentAvgMs,
    PrevAvgDuration AS PreviousAvgMs,
    ((avg_duration_ms - PrevAvgDuration) / PrevAvgDuration * 100) AS PercentChange
FROM TransactionTrends
WHERE PrevAvgDuration IS NOT NULL
    AND ((avg_duration_ms - PrevAvgDuration) / PrevAvgDuration) > 0.1  -- 10% degradation
ORDER BY PercentChange DESC;
```

### Azure Monitor / Application Insights Integration

**Send Results to Log Analytics:**
```powershell
# Parse JSON results
$results = Get-Content results.json | ConvertFrom-Json

# Send to Log Analytics workspace
$workspaceId = "<your-workspace-id>"
$sharedKey = "<your-shared-key>"
$logType = "TPCEBenchmark"

$body = @{
    timestamp = $results.start_time
    tpsE = $results.tpsE
    duration_seconds = $results.elapsed_seconds
    success_rate = ($results.successful_transactions / $results.total_transactions)
    threads = $results.threads
} | ConvertTo-Json

# Post to Log Analytics (using REST API helper function)
Send-AzMonitorCustomLogs -WorkspaceId $workspaceId -SharedKey $sharedKey -Body $body -LogType $logType
```

**Query in Log Analytics:**
```kusto
TPCEBenchmark_CL
| where TimeGenerated > ago(7d)
| summarize avg(tpsE_d), min(tpsE_d), max(tpsE_d) by bin(TimeGenerated, 1h)
| render timechart
```

### Best Practices

**✅ DO:**
- Save JSON output to files for historical comparison
- Use `-json -v` for diagnostic investigations
- Validate JSON with `Get-Content results.json | ConvertFrom-Json` before parsing
- Store results in databases for trend analysis
- Automate result collection in CI/CD pipelines

**❌ DON'T:**
- Mix JSON output with other stdout text (use `-json` alone)
- Rely on field order (parse by field names)
- Skip error handling when parsing JSON
- Store sensitive connection strings in JSON files

## Using Microsoft Entra Authentication

### Overview

Microsoft Entra (formerly Azure Active Directory) authentication provides secure, password-less access to Azure SQL Database and SQL Server with Azure AD integration.

**Benefits:**
- ✅ No passwords stored or transmitted
- ✅ Centralized identity management
- ✅ Multi-factor authentication support
- ✅ Managed identities for Azure resources

tpcesim supports three Entra authentication methods:

### Method 1: Interactive Authentication (-A)

Uses browser-based authentication with device code flow. Best for development and testing.

**Usage:**
```powershell
# Basic interactive authentication
tpcesim.exe -S myserver.database.windows.net -d tpce -A  -s 5000 -n 10 -r 1000

# Explicit ActiveDirectoryInteractive
tpcesim.exe -S myserver.database.windows.net -d tpce -A ActiveDirectoryInteractive  -s 5000 -n 10 -r 1000
```

**How It Works:**
1. tpcesim requests authentication
2. Browser opens (or device code displayed)
3. You sign in with your Azure AD credentials
4. tpcesim receives authentication token
5. Benchmark runs

**When to Use:**
- ✅ Development and testing
- ✅ Manual benchmark runs
- ✅ When multi-factor authentication is required
- ❌ Automated/unattended scenarios (use MSI or tokens instead)

### Method 2: Managed Identity (-A ActiveDirectoryMsi)

Uses Azure managed identities for password-less authentication from Azure resources.

**System-Assigned Managed Identity:**
```powershell
# Azure VM or App Service with system-assigned MI
tpcesim.exe -S myserver.database.windows.net -d tpce -A ActiveDirectoryMsi  -s 5000 -n 10 -r 1000
```

**User-Assigned Managed Identity:**
```powershell
# Specify client ID for user-assigned MI
tpcesim.exe -S myserver.database.windows.net -d tpce -A ActiveDirectoryMsi -U <client-id>  -s 5000 -n 10 -r 1000
```

**Setup Requirements:**

1. **Enable Managed Identity** on Azure resource (VM, App Service, etc.)
2. **Grant Database Access**:
   ```sql
   -- Connect to Azure SQL Database as admin
   CREATE USER [my-vm-name] FROM EXTERNAL PROVIDER;
   ALTER ROLE db_datareader ADD MEMBER [my-vm-name];
   ALTER ROLE db_datawriter ADD MEMBER [my-vm-name];
   ```

**When to Use:**
- ✅ Automated benchmarks on Azure VMs
- ✅ CI/CD pipelines in Azure DevOps with Azure-hosted agents
- ✅ App Services running benchmarks
- ✅ Production-like testing with secure identity

**Troubleshooting:**
- **"Managed Identity not found"**: Wait 5-10 minutes after enabling MSI (propagation delay)
- **"Login failed"**: Verify database permissions were granted
- **403 Forbidden**: Check firewall rules allow Azure services

### Method 3: Access Token (-T)

Uses a pre-acquired Microsoft Entra access token. Best for automation and CI/CD.

**Acquire Token with Azure CLI:**
```powershell
# Login to Azure (one-time setup)
az login

# Get access token for Azure SQL Database
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)

# Run benchmark with token
tpcesim.exe -S myserver.database.windows.net -d tpce -T $token  -s 5000 -n 10 -r 1000
```

**Token Lifetime:**
- Access tokens are typically valid for **1 hour**
- Azure CLI session stays valid for days (until you need to re-run `az login`)
- Each call to `az account get-access-token` generates a fresh token from cached credentials
- You can run multiple benchmarks with the same token (as long as it hasn't expired)

**When to Use:**
- ✅ CI/CD pipelines (GitHub Actions, Azure DevOps)
- ✅ Automated testing with Azure CLI available
- ✅ Custom token acquisition logic
- ✅ Token refresh/rotation scenarios

**PowerShell Example:**
```powershell
# CI/CD pipeline script
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)

# Run multiple benchmarks with same token
tpcesim.exe -S myserver.database.windows.net -d tpce -T $token  -s 5000 -n 10 -r 100
tpcesim.exe -S myserver.database.windows.net -d tpce -T $token  -s 5000 -n 20 -r 100
tpcesim.exe -S myserver.database.windows.net -d tpce -T $token  -s 5000 -n 50 -r 100
```

### Choosing the Right Method

| Scenario | Recommended Method | Why |
|----------|-------------------|-----|
| Local development | Interactive (`-A`) | Easy to use, no setup |
| Azure VM benchmarks | Managed Identity (`-A ActiveDirectoryMsi`) | Secure, no credentials |
| CI/CD pipeline | Access Token (`-T`) | Automated, works anywhere |
| Laptop testing Azure SQL | Interactive (`-A`) or Token (`-T`) | Browser login or CLI token |
| Production monitoring | Managed Identity | Most secure, no credential management |

## Understanding Performance Metrics

### Output Format

tpcesim provides comprehensive performance metrics in a structured, phased output format.

**TPC-E Mode Output:**
```
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | TPC-E SQL Workload Simulator v1.0
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 1] Configuration
YYYY-MM-DD HH:MM:SS.mmm | Threads: 4
YYYY-MM-DD HH:MM:SS.mmm | Iterations per thread: 50
YYYY-MM-DD HH:MM:SS.mmm | Mode: TPC-E Benchmark
YYYY-MM-DD HH:MM:SS.mmm | Scale Factor: 500 customers
YYYY-MM-DD HH:MM:SS.mmm | Administrative Transactions: Disabled
YYYY-MM-DD HH:MM:SS.mmm | Total operations: 200 transactions
YYYY-MM-DD HH:MM:SS.mmm | Prepared Statements: No
YYYY-MM-DD HH:MM:SS.mmm | Think times: None (maximum throughput)
YYYY-MM-DD HH:MM:SS.mmm | Checking database configuration
YYYY-MM-DD HH:MM:SS.mmm | [OK] READ_COMMITTED_SNAPSHOT enabled
YYYY-MM-DD HH:MM:SS.mmm | [OK] SNAPSHOT isolation enabled
YYYY-MM-DD HH:MM:SS.mmm | [OK] All required tables found
YYYY-MM-DD HH:MM:SS.mmm | [OK] All required stored procedures found
YYYY-MM-DD HH:MM:SS.mmm | [OK] TRADE_ID_SEQ sequence found
YYYY-MM-DD HH:MM:SS.mmm | [OK] Database validation passed
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 2] Initializing worker threads
YYYY-MM-DD HH:MM:SS.mmm | Launched 4 worker thread(s)
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 3] Connecting to database
YYYY-MM-DD HH:MM:SS.mmm | Thread 0: Connected successfully (16 ms)
YYYY-MM-DD HH:MM:SS.mmm | Thread 1: Connected successfully (16 ms)
YYYY-MM-DD HH:MM:SS.mmm | Thread 2: Connected successfully (17 ms)
YYYY-MM-DD HH:MM:SS.mmm | Thread 3: Connected successfully (16 ms)
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 4] Executing workload
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 5] Workload execution completed
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | TPC-E-inspired Workload Results (not an official TPC-E benchmark)
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | Total Runtime: 2.00 seconds
YYYY-MM-DD HH:MM:SS.mmm | Overall Metrics:
YYYY-MM-DD HH:MM:SS.mmm | Total Transactions: 200
YYYY-MM-DD HH:MM:SS.mmm | Successful: 200
YYYY-MM-DD HH:MM:SS.mmm | Failed: 0
YYYY-MM-DD HH:MM:SS.mmm | Throughput (transactions/sec): 99.78
YYYY-MM-DD HH:MM:SS.mmm |
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Per-Transaction Type Breakdown:
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Transaction Type              Count   Success   Avg(ms)   P50(ms)   P95(ms)   P99(ms)
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Broker-Volume                    12        12      1.57      0.59     10.71     10.71
YYYY-MM-DD HH:MM:SS.mmm | Customer-Position                26        26      4.07      1.51     30.17     30.48
YYYY-MM-DD HH:MM:SS.mmm | Market-Watch                     45        45      0.69      0.17      0.50     20.62
YYYY-MM-DD HH:MM:SS.mmm | Security-Detail                  29        29      2.56      0.33     21.31     21.32
YYYY-MM-DD HH:MM:SS.mmm | Trade-Lookup                     19        19      3.18      0.79     26.66     26.66
YYYY-MM-DD HH:MM:SS.mmm | Trade-Order                      25        25      5.31      2.64     28.81     42.86
YYYY-MM-DD HH:MM:SS.mmm | Trade-Status                     39        39      1.44      0.45      5.92     12.17
YYYY-MM-DD HH:MM:SS.mmm | Trade-Update                      5         5      8.53      7.66     23.16     23.16
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
```

### Understanding tpsE (Transactions per Second - E)

**What is tpsE?**

Official TPC-E tpsE is a specification-defined benchmark metric. This tool does
not calculate or report that metric. The historical `tpsE` labels and retained
JSON key in this manual refer only to this simulator's successful workload
transactions per elapsed second, across its selected mix. They are not comparable
to published TPC-E results. Text output now calls this **Throughput (transactions/sec)**.

**How tpsE is Calculated:**
```
tpsE = Total Successful Transactions / Total Runtime (seconds)
```

**Example:**
- 200 transactions completed in 2.00 seconds
- tpsE = 200 / 2.00 = 100 transactions/second

**What tpsE Represents:**
- **Business throughput**: Each "transaction" is a complete TPC-E business operation (e.g., Trade-Order, Customer-Position)
- **Multi-frame operations**: A single TPC-E transaction involves multiple stored procedure calls (frames)
- **Real-world proxy**: Higher tpsE indicates better database/server capacity for OLTP workloads

#### tpsE vs SQL Server Performance Counters

**⚠️ Important:** tpsE is **NOT** the same as SQL Server performance counters like "Batch Requests/sec" or "Transactions/sec". These metrics measure fundamentally different things:

| Metric | What It Measures | Typical Relationship |
|--------|------------------|---------------------|
| **Trade-Result/sec** (`tpsE` legacy alias) | Successfully committed Trade-Result transactions | Not aggregate operations or an official TPC-E result |
| **Batch Requests/sec** (SQL Server) | Individual T-SQL batches sent to SQL Server | Many batches per 1 tpsE |
| **Transactions/sec** (SQL Server) | BEGIN TRAN/COMMIT pairs in SQL Server | Many SQL transactions per 1 tpsE |
| **SQL Compilations/sec** (SQL Server) | Query plan compilations | Unrelated to tpsE |

**Why the Numbers Don't Match:**

A single TPC-E business transaction (1 tpsE) involves multiple operations at the SQL Server level:

```
1 Trade-Order (tpsE) = 
    Frame 1: Get customer info     → 1 batch, 1+ SQL transactions
    Frame 2: Get account info      → 1 batch, 1+ SQL transactions  
    Frame 3: Get holding summary   → 1 batch, 1+ SQL transactions
    Frame 4: Submit trade          → 1 batch, 1+ SQL transactions
    Frame 5: Update broker stats   → 1 batch, 1+ SQL transactions
    Frame 6: Get tax info          → 1 batch, 1+ SQL transactions
    ─────────────────────────────────────────────────────────────
    Total: 6 batches, 6+ SQL transactions for 1 tpsE
```

**Example Relationship:**
- tpcesim reports: **100 tpsE**
- SQL Server Batch Requests/sec: **~600-1000** (6-10 batches per TPC-E transaction)
- SQL Server Transactions/sec: **~600-2000** (varies by transaction type and frames)

**Which Metric to Use:**

| Goal | Use This Metric |
|------|-----------------|
| Measure business throughput | **tpsE** (tpcesim) |
| Monitor SQL Server engine activity | **Batch Requests/sec** (Perfmon) |
| Debug transaction contention | **Transactions/sec** (Perfmon) |
| Compare before/after changes | **tpsE** (apples-to-apples comparison) |
| Capacity planning | **tpsE** with hardware specs |

**Interpreting tpsE Values:**

| tpsE Range | Typical Configuration | Use Case |
|------------|----------------------|----------|
| 10-50 | Single thread, small scale | Development testing |
| 50-200 | 4-8 threads, small database | Basic benchmarking |
| 200-1000 | 16-32 threads, medium database | Performance testing |
| 1000-5000 | 50+ threads, large database | Production capacity testing |
| 5000+ | High-end hardware, optimized config | Enterprise workloads |

**Important Notes:**
- tpsE from tpcesim is **NOT comparable** to official TPC-E benchmark results
- Official TPC-E requires specific audit procedures, hardware disclosure, and compliance validation
- Use tpsE for **relative comparisons** (before/after optimizations, comparing configurations)
- Higher thread counts don't always mean higher tpsE (watch for contention)

### Key Metrics Explained

**Throughput (Transactions/Queries per Second)**
- Number of operations completed per second
- Higher is better
- Formula: Total operations ÷ Total duration
- Compare across different thread counts to assess scalability

**Success Rate**
- Percentage of operations that completed successfully
- Should be 100% for valid benchmarks
- Lower rates indicate:
  - Transient errors (connection timeouts, deadlocks)
  - Query errors (syntax, permissions)
  - Resource exhaustion (out of memory, disk space)

**Latency Percentiles**
- **Average**: Mean operation time (can be skewed by outliers)
- **P50 (Median)**: 50% of operations completed in this time or less
- **P95**: 95% of operations completed in this time or less (common SLA metric)
- **P99**: 99% of operations completed in this time or less (tail latency)

**Why Percentiles Matter:**
- Average can be misleading (a few slow queries increase average significantly)
- P95/P99 show "typical worst case" performance
- SLAs often target P95 or P99 (e.g., "95% of requests under 100ms")

**Example Interpretation:**
```
Average: 10ms  P50: 8ms  P95: 25ms  P99: 50ms
```
- Typical query: 8ms (median)
- 95% of queries: under 25ms
- 99% of queries: under 50ms
- A few outliers (1%) taking 50ms+ are increasing average to 10ms

### Transaction Mix

**Per-Transaction Breakdown:**

The output shows each TPC-E transaction type with its execution count and latency metrics:

```
Transaction Type              Count   Success   Avg(ms)   P50(ms)   P95(ms)   P99(ms)
---------------------------------------------------------------------
Trade-Order                    1012      1012     12.34      9.56     26.78     45.23
```

**Reading the Output:**
- **Trade-Order**: Transaction type name
- **Count (1012)**: Number of times this transaction executed
- **Success (1012)**: Successfully completed (should match Count)
- **Avg(ms) (12.34)**: Average execution time in milliseconds
- **P50(ms) (9.56)**: 50% of executions completed in 9.56ms or less
- **P95(ms) (26.78)**: 95% completed in 26.78ms or less
- **P99(ms) (45.23)**: 99% completed in 45.23ms or less

**Transaction Distribution:**
The transaction counts follow TPC-E specification mix percentages (approximately):
- Trade-Status: ~19%
- Market-Watch: ~18%
- Security-Detail: ~14%
- Customer-Position: ~13%
- Trade-Order: ~10%
- Trade-Lookup: ~8%
- Broker-Volume: ~5%
- Trade-Update: ~2%

### Interpreting Results

**Good Performance Indicators:**
- ✅ Success rate: 100% (Failed = 0)
- ✅ P95/P99 latencies close to P50 (consistent performance)
- ✅ tpsE scales with thread count (up to CPU/IO limit)
- ✅ All transaction types have similar success rates

**Performance Issues:**
- ⚠️ Failed > 0: Check SQL Server error log for deadlocks or timeouts
- ⚠️ P99 >> P50: High tail latency, investigate outliers or contention
- ⚠️ tpsE plateaus or decreases with more threads: CPU/IO bottleneck or lock contention
- ⚠️ One transaction type much slower: May indicate missing index or blocking

### Measured Performance Results

These are actual performance numbers measured on a development workstation with thread scaling enabled (threads scale with database size for optimal concurrency).

## Configuration Detected

**Hardware:**
- Model: OMEN by HP Gaming Laptop 16t-wf100
- CPU: Intel(R) Core(TM) i9-14900HX (24 cores, 32 logical processors)
- Memory: 31.71 GB

**SQL Server:**
- Edition: Enterprise Developer Edition (64-bit)
- Version: Microsoft SQL Server 2025 (RTM) - 17.0.1000.7 (X64)
- Max Server Memory: 2147483647 MB
- Max Degree of Parallelism: 0

## Performance Results

These are actual performance numbers measured using the standard test presets (Quick, Medium, Large) from `02-performance-benchmark.ps1`.

### Test Configurations

| Test Size | Database | Scale Factor | Threads | Iterations |
|-----------|----------|--------------|---------|------------|
| Quick | tpce_500 | 500 | 4 | 100 |
| Medium | tpce_1000 | 1,000 | 10 | 500 |
| Large | tpce_5000 | 5,000 | 20 | 1,000 |

### SQL Server (Local Laptop)

**Hardware:**
- Model: OMEN by HP Gaming Laptop 16t-wf100
- CPU: Intel Core i9-14900HX (24 cores, 32 threads)
- Memory: 32 GB
- Storage: NVMe SSD

**SQL Server:**
- Edition: Enterprise Developer Edition (64-bit)
- Version: Microsoft SQL Server 2025 (RTM) - 17.0.1000.7 (X64)

| Test Size | tpsE | Runtime | Success Rate |
|-----------|------|---------|--------------|
| Quick | ~200 | ~2 sec | 100% |
| Medium | ~712 | ~7 sec | 100% |
| Large | ~907 | ~22 sec | 100% |

*Results are approximate baseline values; actual performance varies with system load.*

### Azure SQL Database Hyperscale

**Configuration:**
- Service Tier: Hyperscale
- vCores: 4 (Quick), 8 (Medium), 16 (Large)
- Client: Azure VM in same region (direct VNET connection, no VPN)

| Test Size | vCores | tpsE | Runtime | Success Rate |
|-----------|--------|------|---------|--------------|
| Quick | 4 | 198 | 2.02 sec | 100% |
| Medium | 8 | 415 | 12.04 sec | 100% |
| Large | 16 | 475 | 42.11 sec | 100% |

*Tested January 2026 from Azure VM with direct VNET connectivity.*

**Per-Transaction Latencies (Large Test - 16 vCores):**

| Transaction Type | Count | Avg(ms) | P50(ms) | P95(ms) | P99(ms) |
|-----------------|-------|---------|---------|---------|---------|
| Broker-Volume | 1,097 | 4.72 | 4.04 | 6.73 | 11.06 |
| Customer-Position | 2,926 | 234.65 | 238.80 | 293.88 | 329.52 |
| Market-Watch | 4,042 | 2.33 | 1.99 | 3.38 | 5.47 |
| Security-Detail | 3,156 | 2.35 | 2.04 | 3.46 | 5.14 |
| Trade-Lookup | 1,790 | 3.14 | 2.99 | 4.87 | 6.59 |
| Trade-Order | 2,260 | 11.90 | 10.26 | 16.89 | 20.46 |
| Trade-Status | 4,283 | 6.98 | 5.56 | 8.40 | 11.45 |
| Trade-Update | 446 | 5.30 | 4.85 | 7.87 | 10.19 |

**Key Observations:**
- ✅ **100% Success Rate**: All transactions completed successfully
- 📊 **Scaling**: 4→8 vCores doubled throughput (198→415 tpsE), but 8→16 showed diminishing returns (415→475)
- ⚠️ **Customer-Position Bottleneck**: At 16 vCores, Customer-Position averages 235ms (vs 2-12ms for other transactions)
- 🔄 **Network Impact**: VPN routing added ~70ms latency; direct VNET connectivity is essential for performance

**Performance Notes:**
- Customer-Position involves complex joins across customer accounts and holdings - scales poorly with concurrent threads
- Most other TPC-E transactions (Market-Watch, Security-Detail, Trade-Lookup) maintain sub-10ms latency even at high concurrency
- For maximum Azure SQL performance: use Private Endpoint, same-region VM, and Accelerated Networking

**Comparison to Official TPC-E:**
These numbers are for the TPC-E-inspired stored procedure implementation and cannot be compared to official TPC-E benchmark results, which require specific hardware configurations, full specification compliance, and audited testing procedures.

---

## Demonstrating Index Impact on Performance

You can use tpcesim to dramatically demonstrate how indexes affect OLTP performance. This is valuable for DBA training, index strategy validation, and understanding transactional query optimization.

### Building Test Databases

Use `tpcesimbuild` to create databases with and without indexes:

```powershell
# Normal TPC-E database with indexes (8 non-clustered indexes, 11 FKs)
tpcesimbuild.exe -S localhost -d TPCE_Indexed -E -s 500 -drop -n 8

# No indexes (all 34 tables as heaps - for demonstration)
tpcesimbuild.exe -S localhost -d TPCE_NoIndex -E -s 500 -drop -noindex -n 8
```

The `-noindex` option creates all TPC-E tables as heaps with no primary keys, no indexes, and no foreign key constraints.

### Running Comparison Tests

```powershell
# Test workload against each database
tpcesim.exe -S localhost -d TPCE_Indexed -E -n 4 -r 100 -json
tpcesim.exe -S localhost -d TPCE_NoIndex -E -n 4 -r 100 -json
```

### Measured Results (SF=500, ~1.25M trades, 4 threads, 100 iterations)

The following results were measured on a developer workstation:

#### Overall Performance

| Configuration | Database Size | Build Time | tpsE | Relative |
|---------------|---------------|------------|------|----------|
| **With Indexes** | 251 MB | 18 sec | **199** | Baseline |
| **No Indexes (Heaps)** | 160 MB | 12 sec | 18 | **11x slower** |

#### Per-Transaction Latency Comparison (avg ms)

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

### Key Insights

1. **Trade operations are catastrophic without indexes** - Trade-Lookup (205x), Trade-Update (230x), and Trade-Status (51x) rely on primary key lookups on the 1.25M row TRADE table
2. **Overall throughput drops 11x** - From 199 tpsE to 18 tpsE
3. **Database is 36% smaller without indexes** - 160 MB vs 251 MB (indexes add storage overhead)
4. **Build time is faster without indexes** - 12 sec vs 18 sec (no index creation phase)

### Why Indexes Matter for OLTP

TPC-E is an OLTP benchmark that relies heavily on:
- **Primary key lookups** (e.g., find trade by T_ID)
- **Index seeks** (e.g., find trades for account by T_CA_ID)
- **Foreign key navigation** (e.g., customer → accounts → trades)

Without indexes, all operations become **full table scans**, which is devastating for transactions that need to find specific rows quickly.

### Teaching Points

Use this comparison to demonstrate:
- Why primary keys matter for transactional workloads
- The difference between index seek (O(log n)) and table scan (O(n))
- The storage vs performance tradeoff of indexes
- Why proper indexing is critical for production OLTP systems

---

## Example Output

This section shows what successful tpcesim runs look like to help you understand the tool's output format.

### Successful TPC-E Workload Run

**Command:**
```powershell
tpcesim.exe -S localhost -d tpce -E -n 4 -r 50 -s 500
```

**Output:**
```
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | TPC-E SQL Workload Simulator v1.0
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 1] Configuration
YYYY-MM-DD HH:MM:SS.mmm | Threads: 4
YYYY-MM-DD HH:MM:SS.mmm | Iterations per thread: 50
YYYY-MM-DD HH:MM:SS.mmm | Mode: TPC-E Benchmark
YYYY-MM-DD HH:MM:SS.mmm | Scale Factor: 500 customers
YYYY-MM-DD HH:MM:SS.mmm | Administrative Transactions: Disabled
YYYY-MM-DD HH:MM:SS.mmm | Total operations: 200 transactions
YYYY-MM-DD HH:MM:SS.mmm | Prepared Statements: No
YYYY-MM-DD HH:MM:SS.mmm | Think times: None (maximum throughput)
YYYY-MM-DD HH:MM:SS.mmm | Checking database configuration
YYYY-MM-DD HH:MM:SS.mmm | [OK] READ_COMMITTED_SNAPSHOT enabled
YYYY-MM-DD HH:MM:SS.mmm | [OK] SNAPSHOT isolation enabled
YYYY-MM-DD HH:MM:SS.mmm | [OK] All required tables found
YYYY-MM-DD HH:MM:SS.mmm | [OK] All required stored procedures found
YYYY-MM-DD HH:MM:SS.mmm | [OK] TRADE_ID_SEQ sequence found
YYYY-MM-DD HH:MM:SS.mmm | [OK] Database validation passed
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 2] Initializing worker threads
YYYY-MM-DD HH:MM:SS.mmm | Launched 4 worker thread(s)
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 3] Connecting to database
YYYY-MM-DD HH:MM:SS.mmm | Thread 0: Connected successfully (16 ms)
YYYY-MM-DD HH:MM:SS.mmm | Thread 1: Connected successfully (16 ms)
YYYY-MM-DD HH:MM:SS.mmm | Thread 2: Connected successfully (17 ms)
YYYY-MM-DD HH:MM:SS.mmm | Thread 3: Connected successfully (16 ms)
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 4] Executing workload
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 5] Workload execution completed
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | TPC-E-inspired Workload Results (not an official TPC-E benchmark)
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | Total Runtime: 2.00 seconds
YYYY-MM-DD HH:MM:SS.mmm | Overall Metrics:
YYYY-MM-DD HH:MM:SS.mmm | Total Transactions: 200
YYYY-MM-DD HH:MM:SS.mmm | Successful: 200
YYYY-MM-DD HH:MM:SS.mmm | Failed: 0
YYYY-MM-DD HH:MM:SS.mmm | Throughput (transactions/sec): 99.78
YYYY-MM-DD HH:MM:SS.mmm |
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Per-Transaction Type Breakdown:
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Transaction Type              Count   Success   Avg(ms)   P50(ms)   P95(ms)   P99(ms)
YYYY-MM-DD HH:MM:SS.mmm | ---------------------------------------------------------------------
YYYY-MM-DD HH:MM:SS.mmm | Broker-Volume                    12        12      1.57      0.59     10.71     10.71
YYYY-MM-DD HH:MM:SS.mmm | Customer-Position                26        26      4.07      1.51     30.17     30.48
YYYY-MM-DD HH:MM:SS.mmm | Market-Watch                     45        45      0.69      0.17      0.50     20.62
YYYY-MM-DD HH:MM:SS.mmm | Security-Detail                  29        29      2.56      0.33     21.31     21.32
YYYY-MM-DD HH:MM:SS.mmm | Trade-Lookup                     19        19      3.18      0.79     26.66     26.66
YYYY-MM-DD HH:MM:SS.mmm | Trade-Order                      25        25      5.31      2.64     28.81     42.86
YYYY-MM-DD HH:MM:SS.mmm | Trade-Status                     39        39      1.44      0.45      5.92     12.17
YYYY-MM-DD HH:MM:SS.mmm | Trade-Update                      5         5      8.53      7.66     23.16     23.16
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
```

### Validation Failure Example

**Command:**
```powershell
tpcesim.exe -S localhost -d master -E -n 1 -r 10 -s 500
```

**Output:**
```
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | TPC-E SQL Workload Simulator v1.0
YYYY-MM-DD HH:MM:SS.mmm | =====================================================================
YYYY-MM-DD HH:MM:SS.mmm | [PHASE 1] Configuration
YYYY-MM-DD HH:MM:SS.mmm | Threads: 1
YYYY-MM-DD HH:MM:SS.mmm | Iterations per thread: 10
YYYY-MM-DD HH:MM:SS.mmm | Mode: TPC-E Benchmark
YYYY-MM-DD HH:MM:SS.mmm | Scale Factor: 500 customers
YYYY-MM-DD HH:MM:SS.mmm | Administrative Transactions: Disabled
YYYY-MM-DD HH:MM:SS.mmm | Total operations: 10 transactions
YYYY-MM-DD HH:MM:SS.mmm | Prepared Statements: No
YYYY-MM-DD HH:MM:SS.mmm | Think times: None (maximum throughput)
YYYY-MM-DD HH:MM:SS.mmm | Checking database configuration
YYYY-MM-DD HH:MM:SS.mmm | [OK] SNAPSHOT isolation enabled
YYYY-MM-DD HH:MM:SS.mmm | [OK] All required tables found
YYYY-MM-DD HH:MM:SS.mmm | [OK] TRADE_ID_SEQ sequence found
YYYY-MM-DD HH:MM:SS.mmm | [VALIDATION FAILED]
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] READ_COMMITTED_SNAPSHOT is not enabled on database
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Run: ALTER DATABASE [dbname] SET READ_COMMITTED_SNAPSHOT ON
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: TradeOrderFrame1
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: TradeOrderFrame2
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: TradeOrderFrame3
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: TradeOrderFrame4
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: BrokerVolumeFrame1
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: CustomerPositionFrame1
YYYY-MM-DD HH:MM:SS.mmm | To create a compatible TPC-E database, run: tpcesimbuild
```

---

**Comparing Benchmarks:**
```powershell
# Baseline
Throughput: 200 TPS | P95: 50ms

# After adding indexes
Throughput: 350 TPS | P95: 30ms

# Analysis
# - 75% throughput improvement
# - 40% latency reduction
# - Indexes significantly improved performance
```

## Troubleshooting

### Database Validation Failures

Database validation runs automatically before executing TPC-E workloads to ensure the database is properly configured. If validation fails, tpcesim will display detailed error messages and exit without running the workload.

#### Common Validation Errors and Solutions

**Problem:** `[ERROR] READ_COMMITTED_SNAPSHOT is not enabled on database`

**Cause:** The database does not have READ_COMMITTED_SNAPSHOT isolation level enabled, which is required for TPC-E workloads.

**Solution:**
```sql
ALTER DATABASE [your_database_name] SET READ_COMMITTED_SNAPSHOT ON;
```

**Azure SQL Note:** This setting is enabled by default on Azure SQL Database. If you see this error on Azure SQL, there may be a permissions issue.

---

**Problem:** `[ERROR] SNAPSHOT isolation is not enabled on database`

**Cause:** The database does not have ALLOW_SNAPSHOT_ISOLATION enabled.

**Solution:**
```sql
ALTER DATABASE [your_database_name] SET ALLOW_SNAPSHOT_ISOLATION ON;
```

**Note:** Both READ_COMMITTED_SNAPSHOT and ALLOW_SNAPSHOT_ISOLATION must be enabled for proper TPC-E transaction isolation.

---

**Problem:** `[ERROR] Required table missing: TRADE` (or other table names)

**Cause:** The database is missing one or more required TPC-E tables.

**Required Tables:**
- SECURITY
- TRADE
- TRADE_TYPE
- ACCOUNT
- CUSTOMER
- BROKER
- CUSTOMER_ACCOUNT
- HOLDING_SUMMARY

**Solution:**
Use the `tpcesimbuild` tool to create a properly configured TPC-E database with all required tables and data.

---

**Problem:** `[ERROR] Required stored procedure missing: TradeOrderFrame1` (or other procedure names)

**Cause:** The database is missing one or more required TPC-E stored procedures.

**Required Stored Procedures:**
- TradeOrderFrame1
- TradeOrderFrame2
- TradeOrderFrame3
- TradeOrderFrame4
- BrokerVolumeFrame1
- CustomerPositionFrame1

**Solution:**
Use the `tpcesimbuild` tool to create all required stored procedures. These procedures implement the multi-frame TPC-E transaction logic.

---

**Problem:** `[WARNING] TRADE_ID_SEQ sequence not found`

**Cause:** The TRADE_ID_SEQ sequence object is missing from the database.

**Impact:** This is a warning, not an error. The workload will still run, but some transactions may not behave exactly as specified in the TPC-E standard.

**Solution (optional):**
```sql
CREATE SEQUENCE dbo.TRADE_ID_SEQ
    START WITH 1
    INCREMENT BY 1;
```

---

**Problem:** Multiple validation errors at once

**Example Output:**
```
YYYY-MM-DD HH:MM:SS.mmm | [VALIDATION FAILED]
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] READ_COMMITTED_SNAPSHOT is not enabled on database
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Run: ALTER DATABASE [dbname] SET READ_COMMITTED_SNAPSHOT ON
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] SNAPSHOT isolation is not enabled on database
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Run: ALTER DATABASE [dbname] SET ALLOW_SNAPSHOT_ISOLATION ON
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required table missing: TRADE_TYPE
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required table missing: ACCOUNT
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: TradeOrderFrame1
YYYY-MM-DD HH:MM:SS.mmm | [ERROR] Required stored procedure missing: TradeOrderFrame2

YYYY-MM-DD HH:MM:SS.mmm | To create a compatible TPC-E database, run: tpcesimbuild
```

**Cause:** The database was not created using the TPC-E schema and procedures.

**Solution:**
Instead of fixing each error individually, use `tpcesimbuild` to create a complete TPC-E-compatible database from scratch:

```powershell
# Create new TPC-E database (see tpcesimbuild documentation)
tpcesimbuild -S localhost -E -d tpce_new --scale 5000
```

---

**Problem:** Validation passes but workload still fails

**Possible Causes:**
1. **Permissions:** User account lacks EXECUTE permissions on stored procedures
2. **Data Issues:** Tables exist but are empty or contain invalid data
3. **Constraints:** Foreign key or check constraints are misconfigured

**Diagnostic Steps:**
```sql
-- Check stored procedure permissions
SELECT p.name, dp.permission_name
FROM sys.database_permissions dp
JOIN sys.procedures p ON dp.major_id = p.object_id
WHERE p.name LIKE '%Frame%';

-- Check table row counts
SELECT 
    OBJECT_NAME(object_id) AS TableName,
    SUM(row_count) AS RowCount
FROM sys.dm_db_partition_stats
WHERE OBJECT_NAME(object_id) IN ('SECURITY', 'TRADE', 'CUSTOMER', 'ACCOUNT', 'BROKER')
    AND index_id IN (0,1)
GROUP BY object_id;

-- Check for table constraints
SELECT 
    OBJECT_NAME(parent_object_id) AS TableName,
    name AS ConstraintName,
    type_desc AS ConstraintType
FROM sys.foreign_keys
UNION ALL
SELECT 
    OBJECT_NAME(parent_object_id) AS TableName,
    name AS ConstraintName,
    type_desc AS ConstraintType
FROM sys.check_constraints;
```

---

### Connection Issues

**Problem:** "Cannot connect to server"
- **Check:** Server name and port (e.g., `localhost`, `server.database.windows.net`)
- **Check:** Firewall rules allow connections from your IP
- **Try:** `telnet <server> 1433` to verify network connectivity
- **Azure SQL:** Ensure "Allow Azure services" is enabled in firewall

**Problem:** "Login failed for user"
- **Windows Auth:** Verify account has database access
- **SQL Auth:** Verify username and password are correct
- **Entra Auth:** Verify user is created in database (`CREATE USER [user@domain.com] FROM EXTERNAL PROVIDER`)

**Problem:** "ODBC Driver 18 for SQL Server not found"
- **Solution:** Install ODBC Driver 18 from https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server
- **Verify:** Run `Get-OdbcDriver | Where-Object {$_.Name -like "*SQL Server*"}` in PowerShell

**Problem:** "SSL Provider: The certificate chain was issued by an authority that is not trusted"
- **Cause:** Self-signed certificate or certificate validation issue
- **Solution:** Connection string includes `TrustServerCertificate=Yes` by default
- **Azure SQL:** Should not occur (Azure SQL uses valid certificates)

### Authentication Issues

**Problem:** "Microsoft Entra authentication failed"
- **Check:** You have permissions to access the Azure SQL Database
- **Check:** Your Azure account is signed in (`az login`)
- **Try:** Use `ActiveDirectoryInteractive` for browser-based login

**Problem:** "Access token invalid"
- **Check:** Token hasn't expired (tokens are valid for 1 hour)
- **Check:** Token was generated for the correct resource (`https://database.windows.net`)
- **Check:** Token format is correct (no extra quotes or spaces)

**Problem:** "Managed Identity not found"
- **Check:** Managed identity is enabled on the Azure resource (VM, App Service)
- **Wait:** 5-10 minutes for identity to propagate after enabling
- **Check:** Database user was created for the managed identity

### TPC-E Benchmark Issues

**Problem:** "Table 'CUSTOMER_ACCOUNT' not found"
- **Cause:** TPC-E database not set up
- **Solution:** Create TPC-E database using TPC-E tools or EGen
- **Check:** Required tables exist (`CUSTOMER_ACCOUNT`, `SECURITY`, `TRADE`, etc.)

**Problem:** "Sequence 'TRADE_SEQ' not found"
- **Cause:** TRADE sequence not created
- **Solution:** Run `sql\create_trade_sequence.sql` script
  ```powershell
  sqlcmd -S localhost -d tpce -E -i sql\create_trade_sequence.sql
  ```

**Problem:** "Success rate < 100%"
- **Check:** SQL Server error log for detailed error messages
- **Common causes:**
  - Deadlocks (expected in high-concurrency scenarios)
  - Timeout errors (query execution exceeding timeout)
  - Primary key violations (transaction logic error)

**Problem:** "Transaction mix significantly different from target"
- **Cause:** Low round count or statistical variation
- **Solution:** Increase `-r` parameter (more rounds = better mix accuracy)
- **Acceptable variance:** ±2% for rounds ≥ 1000

### Performance Issues

**Problem:** "Low throughput"
- **Check:** SQL Server CPU and memory usage (should be high during benchmark)
- **Check:** Disk I/O (IOPS and latency)
- **Check:** Wait stats (`sys.dm_os_wait_stats`) - look for IO, lock, or latch waits
- **Try:** Reduce thread count if CPU is maxed out

**Problem:** "High P99 latency"
- **Cause:** Tail latency from occasional slow queries
- **Check:** Missing indexes (use `sys.dm_db_missing_index_details`)
- **Check:** Parameter sniffing issues (outdated statistics)
- **Check:** Blocking/locking (use `sys.dm_exec_requests` to find blocked sessions)

**Problem:** "Throughput doesn't scale with threads"
- **Cause:** Resource bottleneck (CPU, disk, locks)
- **Check:** CPU usage (should be 80-100% for CPU-bound workload)
- **Check:** Lock waits (`LCK_M_*` in wait stats)
- **Solution:** Optimize indexes, partition tables, or scale up hardware

### Command-Line Issues

**Problem:** "Error: Connection string is required"
- **Cause:** Missing connection parameters
- **Solution:** Specify `-S` (server), `-d` (database), and authentication (`-E`, `-A`, or `-U`/`-P`)

**Problem:** "Error: Cannot use both -c and -S/-d/-E/-U/-P options"
- **Cause:** Mixing connection string and individual parameters
- **Solution:** Use either `-c "connection_string"` OR `-S` + `-d` + auth flags (not both)

**Problem:** "Error: Scale factor must be between 500 and 10000"
- **Cause:** Invalid `-s` parameter
- **Solution:** Use scale factor 500-50,000 (matching TPC-E spec)

## Security and Best Practices

### Credential Security

**⚠️ Command-Line Credential Visibility**

When using SQL Authentication (`-P`) or Access Tokens (`-T`), credentials are visible in process lists during execution.

**Risk Context:**
- tpcesim is a **testing and benchmarking tool** designed for developer workstations, testing environments, and CI/CD pipelines
- Not designed for production database access (use database-native tools with proper credential management)
- Recommended for use in controlled, isolated environments

**Recommended Patterns:**
```powershell
# ✅ Preferred: Windows Authentication (no credentials on command line)
tpcesim.exe -S localhost -d tpce -E  -s 5000 -n 10 -r 1000

# ✅ Preferred: Entra Interactive (browser-based, no credentials on command line)
tpcesim.exe -S myserver.database.windows.net -d tpce -A  -s 5000 -n 10 -r 1000

# ✅ If SQL Auth required: Use PowerShell variable (prevents password in shell history)
$password = Read-Host "Enter password" -AsSecureString
$plainPassword = [System.Runtime.InteropServices.Marshal]::PtrToStringAuto([System.Runtime.InteropServices.Marshal]::SecureStringToBSTR($password))
tpcesim.exe -S localhost -d tpce -U testuser -P $plainPassword  -s 5000 -n 10 -r 1000

# ✅ Access tokens: Use PowerShell variable (prevents token in shell history)
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
tpcesim.exe -S myserver.database.windows.net -d tpce -T $token  -s 5000 -n 10 -r 1000
```

**Why PowerShell Variables Help:**
- Password/token value **not stored in shell history** (only variable name appears)
- Password/token **not in scripts** (scripts reference `$password` or `$token` variable)
- Still visible in process list during execution (seconds to minutes exposure)
- Azure tokens are short-lived (1 hour default), limiting exposure window

**Acceptable Use Cases:**
- ✅ Developer workstations (single user, trusted environment)
- ✅ CI/CD pipelines (isolated, automated build agents)
- ✅ Performance testing labs (controlled access)
- ✅ Test databases (non-production data)
- ⚠️ Shared systems (prefer Windows Auth `-E` or Entra `-A` instead)

### Benchmark Best Practices

**For Maximum Performance:**
1. Run tpcesim on a separate client machine (not on the SQL Server host) to avoid resource contention
2. Ensure low network latency between client and server (same datacenter, same VNET for Azure)
3. Use adequate client hardware for high thread counts (1000+ threads may require 8+ cores, 16GB+ RAM)
4. Consider multiple tpcesim instances on different client machines for extreme load testing
5. Monitor client CPU/memory - if client is bottlenecked, results don't reflect server capacity
6. For Azure SQL, ensure client is in the same region as the database

**Start Small:**
1. Test with 1 thread, 10 rounds to verify connectivity and schema
2. Increase to 10 threads, 100 rounds to establish baseline
3. Scale to target load (50+ threads, 1000+ rounds)

**Monitor Server:**
- Use SQL Server Management Studio or Azure portal to monitor:
  - CPU usage (should be high during benchmark)
  - Memory usage (buffer pool hit ratio)
  - Disk I/O (IOPS and latency)
  - Wait stats (identify bottlenecks)

**Warm-Up Phase:**
- First few rounds warm up buffer cache and plan cache
- Results may be slower initially
- For accurate results, run multiple benchmark cycles and average

**Consistent Environment:**
- Run benchmarks on idle system (close other applications)
- Use same database state for comparison runs (see below)
- Run at same time of day (avoid peak usage hours)

**Compare Apples-to-Apples:**
- Use same scale factor (e.g., always 5000 customers)
- Use same thread count and rounds
- Use same query or transaction mix
- Document configuration changes

### Running Multiple Benchmarks

**Can I run tpcesim multiple times without rebuilding the database?**

Yes! The TPC-E workload is designed for continuous operation and can be safely run multiple times on the same database. Here's what you need to know:

**What Happens During Execution:**

| Transaction Type | Data Changes | Impact on Repeated Runs |
|------------------|-------------|------------------------|
| Read-only (76%) | None | ✅ Completely safe, no state changes |
| Trade-Order (10.1%) | INSERT new trades | Database grows slightly with each run |
| Trade-Result (10.0%) | UPDATE trades, holdings, balances | Modifies existing data |
| Trade-Update (2.0%) | UPDATE trade records | Modifies existing data |
| Data-Maintenance (0.5%)* | UPDATE reference tables | Toggles values back/forth (safe to repeat) |
| Trade-Cleanup (0.5%)* | DELETE old submitted trades | Helps manage database growth |

*Only with `--admin-txns` flag

**Safe Scenarios:**
- ✅ **Short-term testing**: Dozens of benchmark runs without any issues
- ✅ **Performance comparisons**: Run multiple configurations on same database state for fair comparisons
- ✅ **Thread scaling analysis**: Test 1, 10, 20, 50, 100 threads consecutively
- ✅ **Smoke tests**: Our test suite runs 26 tests back-to-back successfully
- ✅ **Extended benchmarks**: TPC-E is designed for long-running production simulation

**Considerations:**

1. **Database Growth**: Trade-Order inserts new trades with each run. After hundreds of runs:
   - TRADE table grows larger
   - Performance may degrade due to table size
   - Consider using `--admin-txns` to enable Trade-Cleanup (removes old trades)

2. **Data Consistency**: 
   - Data-Maintenance transactions toggle reference data (e.g., '1111' ↔ '0011')
   - Changes are designed to be repeatable and don't corrupt data
   - Account balances change but remain consistent with trade history

3. **Performance Baseline**:
   - **For comparison testing**: Use same database state (don't rebuild between runs)
   - **For absolute performance**: Fresh database may show slightly better initial results
   - **For realistic testing**: Aged database with accumulated trades is more representative

**When to Rebuild Database:**

- 🔄 After hundreds of benchmark runs (database has grown significantly)
- 🔄 When testing with different scale factors (500 → 5000 customers)
- 🔄 When database statistics become stale (see Statistics section below)
- 🔄 For clean-slate performance testing (eliminate historical data)

**Maintenance Best Practices:**

```powershell
# Monitor database size
USE tpce;
GO
SELECT 
    t.name AS TableName,
    p.rows AS RowCount,
    SUM(a.total_pages) * 8 / 1024 AS TotalSpaceMB
FROM sys.tables t
JOIN sys.indexes i ON t.object_id = i.object_id
JOIN sys.partitions p ON i.object_id = p.object_id AND i.index_id = p.index_id
JOIN sys.allocation_units a ON p.partition_id = a.container_id
WHERE t.name = 'TRADE'
GROUP BY t.name, p.rows
ORDER BY TotalSpaceMB DESC;

# Check trade accumulation
SELECT COUNT(*) AS TotalTrades,
       COUNT(CASE WHEN T_ST_ID = 'SBMT' THEN 1 END) AS SubmittedTrades,
       MIN(T_DTS) AS OldestTrade,
       MAX(T_DTS) AS NewestTrade
FROM TRADE;
```

**Using Trade-Cleanup:**
```powershell
# Include admin transactions to automatically clean up old trades
tpcesim.exe -S localhost -d tpce -E -s 5000 -n 50 -r 1000 --admin-txns
```

**Bottom Line**: For typical testing scenarios (dozens to hundreds of runs), you can safely run tpcesim repeatedly without rebuilding. The database is designed for continuous operation, just like a production OLTP system.

### Database Best Practices

**Indexes:**
- Ensure TPC-E tables have appropriate indexes
- Use `sys.dm_db_missing_index_details` to find missing indexes
- Monitor index usage with `sys.dm_db_index_usage_stats`

**Statistics:**
- Keep statistics up-to-date for accurate query plans
- Run `UPDATE STATISTICS` before major benchmarks
- Consider AUTO_UPDATE_STATISTICS on

**Resource Configuration:**
- **Max Degree of Parallelism (MAXDOP)**: Set based on CPU count
- **Cost Threshold for Parallelism**: Default 5 may be too low for OLTP
- **Max Server Memory**: Leave ~4GB for OS, allocate rest to SQL Server

**Azure SQL Database:**
- Choose appropriate service tier (Business Critical for TPC-E)
- Enable Read Scale-Out for read-heavy workloads
- Monitor DTU/vCore usage in Azure portal

### Troubleshooting Best Practices

**Capture Baseline:**
```powershell
# Always capture baseline before changes
tpcesim.exe -S localhost -d tpce -E  -s 5000 -n 10 -r 1000 > baseline.txt
```

**Enable Verbose Mode:**
```powershell
# Use -v flag for detailed connection and progress info
tpcesim.exe -S localhost -d tpce -E  -s 5000 -n 10 -r 100 -v
```

**Check SQL Server Logs:**
```sql
-- View recent errors
EXEC sp_readerrorlog 0, 1, N'error'

-- Check for deadlocks
EXEC sp_readerrorlog 0, 1, N'deadlock'
```

**Monitor Blocking:**
```sql
-- Active blocking
SELECT blocking_session_id, session_id, wait_type, wait_time, wait_resource
FROM sys.dm_exec_requests
WHERE blocking_session_id <> 0;
```

## Getting Help

### Additional Documentation

- **[SECURITY_ANALYSIS.md](SECURITY_ANALYSIS.md)** - Comprehensive security analysis and recommendations
- **[README.md](README.md)** - Quick start guide and project overview

### TPC-E Specification and Reference Implementations

**Official TPC-E Resources:**
- Website: https://www.tpc.org/tpce/
- Specification: TPC-E v1.14.0
- Official TPC-E results: https://www.tpc.org/tpce/results/tpce_results5.asp

**Example Published Result:**
The [Lenovo ThinkSystem SR655 V3 TPC-E Result](https://www.tpc.org/tpce/results/tpce_result_detail5.asp?id=123052301) (13,000 tpsE) includes downloadable supporting files showing the full TPC-E compliant implementation with multi-frame stored procedures.

### SQL Server Resources

- **ODBC Driver 18**: https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server
- **Azure SQL Database**: https://learn.microsoft.com/en-us/azure/azure-sql/
- **Performance Tuning**: https://learn.microsoft.com/en-us/sql/relational-databases/performance/

### Smoke Tests

Run comprehensive smoke tests to verify tpcesim functionality:

```powershell
# Run all smoke tests
.\smoke-test.ps1

# Run specific test
.\smoke-test.ps1 -TestName "TPC-E Benchmark"
```

Smoke tests validate:
- All authentication methods
- TPC-E workload execution
- Parameter validation
- Error handling

### Reporting Issues

When reporting issues, include:
1. **Command used**: Full tpcesim command line
2. **Error message**: Complete error output
3. **Environment**:
   - Windows version
   - SQL Server version and edition
   - ODBC Driver version (`Get-OdbcDriver`)
4. **Expected vs Actual behavior**

### Version Information

```powershell
# Display version
tpcesim.exe --version
```

Current version: 1.0

---

**Document Version:** 1.0  
**Last Updated:** January 6, 2026  
**Next Review:** Q2 2026

## License

Licensed under the MIT License. See [LICENSE](LICENSE) for the full license text.

```
Copyright (c) Microsoft Corporation.

Licensed under the MIT License. See the LICENSE file in this project for full terms.
```


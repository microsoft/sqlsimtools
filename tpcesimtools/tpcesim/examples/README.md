# TPC-E Simulator Examples

This directory contains PowerShell script examples demonstrating various ways to use tpcesim for testing and benchmarking SQL Server with TPC-E workloads.

## Prerequisites

**IMPORTANT:** Create fresh EGen databases using **tpcesimbuild**, on an explicitly
authorized disposable target. Set `TPC_EGEN_INPUT` to the separately licensed
EGen 1.14.0 kit's `flat_in`. These examples use default `-egen-scale 500` and
`-egen-days 300`; use the tools directly for other settings, matching both tools.
Old synthetic databases and performance estimates are not compatible.

The benchmark scripts expect these database names based on TestSize:

| TestSize | Database Name | Customers |
|----------|--------------|-----------|
| Small | tpce_1000 | 1,000 |
| Medium | tpce_2000 | 2,000 |
| Large | tpce_5000 | 5,000 |

Database size depends on EGen scale/history settings, not customer count alone.
Primary throughput is committed Trade-Result/sec, not aggregate successes or
an official TPC-E result. Short random runs do not establish all-type coverage.

## Quick Start

All examples assume you have:
- tpcesim.exe in your PATH or current directory
- EGen databases created with tpcesimbuild (tpce_1000, tpce_2000, tpce_5000)
- Appropriate authentication configured

## Examples Overview

| Script | Purpose | Use Case |
|--------|---------|----------|
| **01-basic-test.ps1** | Simple connectivity test | Verify setup, quick functionality check |
| **02-performance-benchmark.ps1** | Standard benchmark | Measure maximum throughput (TPS) |
| **03-thread-scaling.ps1** | Thread optimization | Find optimal concurrency for your hardware |
| **04-realistic-simulation.ps1** | User behavior simulation | Capacity planning with think times |
| **05-admin-transactions.ps1** | Write workload testing | Test lock contention and mixed read/write |
| **06-azure-sql.ps1** | Azure SQL testing | Benchmark cloud databases |
| **07-stress-test.ps1** | Maximum load testing | Identify breaking points and bottlenecks |
| **08-compare-versions.ps1** | Version comparison | Compare SQL Server 2022 vs 2025 performance |
| **09-default-localhost.ps1** | Default server demo | Using tpcesim without -S parameter (localhost default) |

## Running Examples

### Basic Usage

```powershell
# Navigate to examples directory
cd <path-to-tpcesim>\examples

# Run an example
.\01-basic-test.ps1
```

### With Parameters

Most examples support parameters for customization:

```powershell
# Performance benchmark with custom settings
.\02-performance-benchmark.ps1 -Threads 32 -Iterations 2000 -ScaleFactor 10000

# Thread scaling analysis
.\03-thread-scaling.ps1 -ScaleFactor 5000 -Iterations 1000

# Realistic simulation with 50 users for 10 minutes
.\04-realistic-simulation.ps1 -Users 50 -Duration 600

# Azure SQL benchmark
.\06-azure-sql.ps1 -ServerName "myserver.database.windows.net" -Threads 20

# Compare two SQL Server instances
.\08-compare-versions.ps1 -Server1 "sql2022" -Server2 "sql2025"
```

## Common Scenarios

### Testing SQL Server 2025 Optimized Locking

```powershell
# Test with administrative transactions (introduces write contention)
.\05-admin-transactions.ps1 -Threads 50 -Iterations 1000

# Compare before/after upgrade
.\08-compare-versions.ps1 -Server1 "sql2022" -Server2 "sql2025"
```

### Finding Optimal Configuration

```powershell
# Run thread scaling analysis
.\03-thread-scaling.ps1 -ScaleFactor 5000 -Iterations 500

# Use the optimal thread count in performance benchmark
.\02-performance-benchmark.ps1 -Threads <optimal_from_above>
```

### Capacity Planning

```powershell
# Simulate realistic user load
.\04-realistic-simulation.ps1 -Users 100 -Duration 1800

# Gradually increase users to find capacity limit
.\04-realistic-simulation.ps1 -Users 50 -Duration 600
.\04-realistic-simulation.ps1 -Users 100 -Duration 600
.\04-realistic-simulation.ps1 -Users 200 -Duration 600
```

## Understanding Results

### Key Metrics

- **tpsE**: Transactions per second (higher is better)
- **P50/P95/P99**: Latency percentiles in milliseconds (lower is better)
- **Success Rate**: Percentage of successful transactions (should be 100%)
- **Transaction Mix**: Verify distribution matches TPC-E specification

### Performance Expectations

| Scenario | Expected TPS per Thread |
|----------|-------------------------|
| Maximum throughput (no think time) | 15-25 TPS |
| With uniform think time (100ms) | 8-10 TPS |
| With TPC-E think times | 0.3-0.5 TPS |

### Optimal Thread Counts

- **Typical hardware**: 16-24 threads
- **High-end servers**: 32-64 threads
- **Beyond optimal**: Increased latency, decreased TPS per thread

## Tips

1. **Start small**: Run 01-basic-test.ps1 first to verify connectivity
2. **Find your baseline**: Use 02-performance-benchmark.ps1 with default settings
3. **Scale gradually**: Don't jump straight to 100 threads
4. **Monitor SQL Server**: Watch wait stats, CPU, and I/O during tests
5. **Consistent hardware**: Run comparisons on same hardware for accurate results
6. **Allow cooldown**: Wait between tests to avoid resource exhaustion

## Troubleshooting

### Connection Failures
```powershell
# Test basic connectivity first
.\01-basic-test.ps1

# Verify ODBC Driver 18 is installed
Get-OdbcDriver | Where-Object {$_.Name -like "*SQL Server*"}
```

### Low Performance
- Check thread count (use 03-thread-scaling.ps1)
- Verify scale factor matches database size
- Monitor SQL Server wait stats
- Check for network latency (especially with Azure SQL)

### Errors During Execution
- Verify database has READ_COMMITTED_SNAPSHOT enabled
- Check database has all required stored procedures
- Ensure sufficient database resources (CPU, memory, IOPS)

## Further Reading

See the main documentation for detailed information:
- [tpcesim.md](../tpcesim.md) - Complete usage guide
- [BUILD.md](../BUILD.md) - Build instructions
- [README.md](../README.md) - Project overview

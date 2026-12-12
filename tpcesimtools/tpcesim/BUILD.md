# Building tpcesim

The procedure-free scaffold supports compilation and offline tests, not live
workloads until original SQL has been implemented. Start with
[FRESH-START.md](../FRESH-START.md).

For this Windows x64 evaluation copy, run
`.\build.ps1 -EGenRoot 'C:\TPC-E' -Test` to build and run
offline harness, lifecycle, CLI, and text/JSON checks. No SQL connections are made
by this gate. The updated live smoke/full suites have not been executed against
SQL Server and require an explicitly authorized disposable fixture.
Pass explicit `-Server` and `-Database`, `-EGenInput` (or `TPC_EGEN_INPUT`),
and matching `-Customers`, `-EGenScaleFactor`, and `-DaysInitialTrades`.
Repeated live-suite runs also need explicit `-RecoverPending` authorization
to restore prior-run market work between measured invocations.
PowerShell 7 (`pwsh`) and the ODBC Driver 18 SDK are required. CMake discovers the
installed SDK or accepts the `ODBC_DRIVER18_INCLUDE_DIR` cache entry.
Packaging is disabled pending [redistribution review](../README.md#redistribution-status).

EGen 1.14.0 is a separately acquired/licensed source dependency. `TPC_EGEN_ROOT`
can also select the extracted kit. The build compiles its sources locally; it
does not download, vendor, or modify the original kit. The compatibility options
and build-local version-source whitespace fix are in `..\cmake\EGen.cmake`.
There is no synthetic generator fallback. `TPC_EGEN_INPUT`/`-egen-input` selects
the kit's `flat_in` data for runtime. See [EGen architecture](../README.md#egen-architecture)
for the new customer-count and dataset compatibility rules.

**How This Tool Was Built:**
Tool development used GitHub Copilot in VS Code, orchestrated by Bob Ward. Imported SQL has separate Benchmark Kit provenance; redistribution permission has not been established.

## Prerequisites Check (Recommended First Step)

Before building, check if your system has everything needed:

```powershell
.\check-prerequisites.ps1
```

This will verify Visual Studio 2022/2026, PowerShell policy, and other requirements.

## Quick Build

### Option 1: PowerShell (Recommended)
```powershell
# Clean build
.\build.ps1 -Clean

# Regular build
.\build.ps1

# Debug build
.\build.ps1 -Configuration Debug

# Verbose build (see detailed compilation)
.\build.ps1 -Verbose

# Clean verbose build
.\build.ps1 -Clean -Verbose

# Debug logging for Customer-Position transactions
.\build.ps1 -DebugCustomerPosition

# Debug logging for all ODBC operations
.\build.ps1 -DebugODBC

# Combine multiple debug flags
.\build.ps1 -DebugCustomerPosition -DebugODBC
```

### Option 2: Direct cmake (if in PATH)
```powershell
cd build
cmake .. -G "Visual Studio 17 2022" -A x64
cmake --build . --config Release
```

## Requirements

### Option 1: Visual Studio Build Tools 2026/2022 (Recommended for VS Code users)
**Lightweight installation (~1GB) with just the compiler tools**

The build script automatically detects Visual Studio Build Tools 2026 or 2022:

```powershell
# Install Build Tools 2022 via Windows Package Manager
winget install Microsoft.VisualStudio.2022.BuildTools

# Download Build Tools 2026: https://aka.ms/vs/18/release/vs_buildtools.exe
# Download Build Tools 2022: https://aka.ms/vs/17/release/vs_buildtools.exe
```

**During installation, select:**
- ✅ C++ build tools
- ✅ CMake tools
- ✅ Windows 10/11 SDK

### Option 2: Full Visual Studio 2026/2022 (If you want the IDE)
**Complete development environment (~3GB+)**

```powershell
# Community edition (free) - 2022 version
winget install Microsoft.VisualStudio.2022.Community

# Download Visual Studio 2026: https://visualstudio.microsoft.com/downloads/
# Download Visual Studio 2022: https://visualstudio.microsoft.com/downloads/
```

**During installation, select:**
- ✅ "Desktop development with C++" workload

### Other Requirements
- Windows 10/11
- PowerShell (included with Windows)

### Build Tools vs Full Visual Studio

| Feature | Build Tools 2022 | Visual Studio 2022 |
|---------|------------------|---------------------|
| **Size** | ~1GB | ~3GB+ |
| **Use Case** | Building/compiling only | Full IDE + building |
| **Good for** | VS Code users, CI/CD | Complete development |
| **Includes** | Compiler, CMake, SDK | Everything + IDE |
| **Install command** | `winget install Microsoft.VisualStudio.2022.BuildTools` | `winget install Microsoft.VisualStudio.2022.Community` |

**Recommendation:** Use Build Tools if you primarily work in VS Code or other editors.

> **Note**: Visual Studio 2022 is the current latest version. There's no "generic latest" installer - Microsoft uses year-based naming (VS 2019, VS 2022, etc.). VS 2022 will remain current for several years.

## Build Output

- **Executable**: `build\Release\tpcesim.exe`
- **Debug build**: `build\Debug\tpcesim.exe`

## Debug Build Options

### Conditional Debug Logging

The build script supports conditional compilation flags to enable detailed debug logging for specific components. These flags add diagnostic output that's useful for troubleshooting issues without impacting normal production builds.

#### Available Debug Flags

**`-DebugCustomerPosition`**: Enables detailed logging for Customer-Position transactions
```powershell
.\build.ps1 -DebugCustomerPosition
```

**Output includes:**
- Frame1/Frame2/Frame3 execution flow
- Transaction management (BEGIN/COMMIT)
- getHistory flag values
- Account length checks
- Error messages with context

**`-DebugODBC`**: Enables detailed logging for all ODBC operations
```powershell
.\build.ps1 -DebugODBC
```

**Output includes:**
- Thread ID (TID) for all ODBC operations (enables tracking operations across multiple threads)
- Connection establishment (SQLDriverConnect)
- Statement allocation/deallocation (SQLAllocHandle/SQLFreeHandle)
- Query execution (SQLExecDirect, SQLExecute, SQLPrepare)
- Data fetching (SQLFetch)
- Parameter binding (SQLBindParameter)
- Column binding (SQLBindCol)
- Transaction operations (SQLEndTran)
- Stored procedure execution
- Return codes for all ODBC calls

**Example output format:**
```
[DEBUG ODBC][TID:27696] Connect: Starting connection
[DEBUG ODBC][TID:27696] SQLAllocHandle(ENV) result=0
[DEBUG ODBC][TID:18700] SQLBindParameter: param=1, cType=-25, sqlType=-5
[DEBUG ODBC][TID:18700] executeStoredProc: {call MarketWatchFrame1(?, ?, ?, ?, ?, ?)}
```

The thread ID (TID) allows you to correlate ODBC operations when debugging multi-threaded workloads.

**Combine multiple flags:**
```powershell
.\build.ps1 -DebugCustomerPosition -DebugODBC
```

#### When to Use Debug Builds

- **Customer-Position debugging**: When investigating transaction count mismatch errors or Customer-Position failures
- **ODBC debugging**: When troubleshooting connection issues, parameter binding problems, query execution failures, or multi-threaded concurrency issues
- **Performance analysis**: To understand execution flow and identify bottlenecks
- **Thread correlation**: When debugging race conditions or tracking operations across multiple worker threads
- **Development**: When adding new transactions or modifying ODBC interactions

#### Performance Impact

Debug logging adds `std::cout` calls that write to standard output. This can significantly impact performance:
- **Normal build**: Optimized for benchmarking, no debug overhead
- **Debug build with `-DebugCustomerPosition`**: 5-15% slower (minimal output, only Customer-Position transactions)
- **Debug build with `-DebugODBC`**: 20-50% slower (high volume output, all ODBC operations)
- **Combined debug flags**: 25-60% slower (maximum diagnostic output)

**Measured Example (24 threads, scale 5000):**
- Normal build: ~750 TPS
- With `-DebugODBC`: ~597 TPS (20% slower)

**Note:** Always use normal builds (without debug flags) for actual benchmarking and performance measurements. Debug builds are for troubleshooting only.

#### Implementation Details

Debug flags use conditional compilation with preprocessor directives:
- `-DebugCustomerPosition` defines `DEBUG_CUSTOMER_POSITION` macro
- `-DebugODBC` defines `DEBUG_ODBC` macro
- Code wrapped in `#ifdef DEBUG_XXX` blocks is only compiled when the flag is enabled
- Zero runtime overhead when debug flags are not used

## Testing

After building, run tests to verify functionality:

### Smoke Tests (~26 tests, 10-30 seconds)
```powershell
# Quick validation with existing build
.\smoke-test.ps1 -SkipBuild

# With verbose output
.\smoke-test.ps1 -SkipBuild -Verbose 2

# Stop on first error
.\smoke-test.ps1 -SkipBuild -StopOnError

# Save results to file
.\smoke-test.ps1 -SkipBuild -OutputFile "results.txt"

# Test against Azure SQL Database
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
.\smoke-test.ps1 -Server "myserver.database.windows.net" -Database "tpce" -UseToken $token -SkipBuild
```

### Full Test Suite (~57 tests, 30-120 seconds)
```powershell
# Comprehensive regression testing
.\full-test-suite.ps1 -SkipBuild

# Skip stress tests (faster)
.\full-test-suite.ps1 -SkipBuild -SkipStress

# Quick mode with reduced iterations
.\full-test-suite.ps1 -SkipBuild -QuickMode

# Azure SQL Database (auto-skips DB validation)
.\full-test-suite.ps1 -Server "myserver.database.windows.net" -Database "tpce" -SkipBuild

# Azure SQL MI with extended login timeout for high concurrency stress tests
.\full-test-suite.ps1 -Server "myinstance.public.xxx.database.windows.net,3342" -Database "tpce" -UseToken $token -LoginTimeout 60 -SkipBuild
```

### Build and Test Together
```powershell
# Build then run smoke tests
.\smoke-test.ps1

# Build then run full test suite
.\full-test-suite.ps1
```

## Publishing

To publish the release build and generate HTML documentation:

```powershell
# Build and publish
.\publish.ps1

# Publish only (skip build, use existing executable)
.\publish.ps1 -SkipBuild
```

This script:
- Builds tpcesim (unless `-SkipBuild` is specified)
- Copies `build\Release\tpcesim.exe` to the release folder
- Copies `tpcesim.md` (user manual) to the release folder
- Converts `tpcesim.md` to HTML using pandoc
- Copies the `examples\` folder (sample scripts and test harnesses)

Default target: `<suite>/artifacts/win-x64-private-preview/tpcesim`

### Pandoc Requirement

The `publish.ps1` script requires **pandoc** to generate HTML documentation from `tpcesim.md`:

**Install pandoc:**
```powershell
winget install pandoc
```

**Or download:** https://pandoc.org/installing.html

After installation, pandoc will be available at:
- `C:\Users\<username>\AppData\Local\Pandoc\pandoc.exe`
- Or in PATH if installed system-wide

**Note:** The publish script automatically detects pandoc in common locations.

## Troubleshooting

1. **"cmake not found"**: Use `.\build.ps1` which automatically sets up the VS environment
2. **"Visual Studio not found"**: Install Visual Studio 2022/2026 with C++ tools
3. **Build fails**: Try clean build with `.\build.ps1 -Clean`
4. **"pandoc not found" during publish**: Install pandoc using `winget install pandoc`

The build scripts automatically detect your Visual Studio 2022/2026 installation and configure the environment properly.

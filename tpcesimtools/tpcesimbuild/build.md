# Building tpcesimbuild from Source

The public scaffold omits imported SQL procedures. Builds and offline tests do
not require those files; live setup needs original replacements.
Start with [FRESH-START.md](../FRESH-START.md).

This guide explains how to build the **tpcesimbuild** executable from source code using Visual Studio 2022/2026 or Visual Studio Build Tools.

For this Windows x64 evaluation copy, run
`.\build.ps1 -EGenRoot 'C:\TPC-E' -Test` to build and run
offline safety, typed EGen mapping, procedure-boundary, and CLI checks. No SQL
connections are made by this gate. The updated live smoke/full suites remain
unexecuted; they need an explicitly authorized server, Windows authentication,
`sqlcmd`, and permissions to create/alter/drop unique disposable databases.
Pass `-Server`, `-EGenInput` (or `TPC_EGEN_INPUT`), `-EGenScale`, and `-EGenDays`.
The full suite's `-SkipDbOperations` path avoids live operations.
PowerShell 7 (`pwsh`) and the x64 ODBC Driver 18 SDK are required. CMake discovers
the installed SDK or accepts `ODBC_DRIVER18_INCLUDE_DIR` and
`ODBC_DRIVER18_LIBRARY` cache entries. No copied SDK headers are distributed.
Packaging is disabled pending [redistribution review](../README.md#redistribution-status).

The separately acquired/licensed EGen 1.14.0 kit is required (`-EGenRoot` or
`TPC_EGEN_ROOT`). Its sources compile locally with isolated MSVC compatibility
settings; the original kit is not modified or vendored. There is no synthetic
loader fallback. Select the kit's `flat_in` with `-egen-input`/`TPC_EGEN_INPUT`.
See [EGen architecture](../README.md#egen-architecture) for settings, minimum
customer count, dataset identity, and why old databases must not be reused.

## Table of Contents

- [Prerequisites](#prerequisites)
- [Quick Build](#quick-build)
- [Manual Build Process](#manual-build-process)
- [Build Script Details](#build-script-details)
- [Troubleshooting](#troubleshooting)
- [Advanced Build Options](#advanced-build-options)

## Prerequisites

### Required Software

1. **C++ Compiler** (one of the following):
   - **Visual Studio Build Tools 2022** (recommended - lightweight)
     - Download: https://aka.ms/vs/17/release/vs_BuildTools.exe
     - Required workload: "Desktop development with C++"
   - **Visual Studio 2022** (Community, Professional, or Enterprise)
     - Download: https://visualstudio.microsoft.com/downloads/
     - Required workload: "Desktop development with C++"
   - **Visual Studio Build Tools 2026** (if available)
   
2. **CMake 3.15 or higher**
   - Included with Visual Studio 2022/2026 (Build Tools or full edition)
   - Or download standalone: https://cmake.org/download/
   - Verify: `cmake --version` should show 3.15+

3. **ODBC Driver 18 for SQL Server**
   - Required for database connectivity
   - Download: https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server
   - Verify: `Get-OdbcDriver` in PowerShell should list "ODBC Driver 18 for SQL Server"

4. **PowerShell 5.1 or higher** (Windows)
   - Built into Windows 10/11
   - Or PowerShell Core 7+: https://github.com/PowerShell/PowerShell/releases

### Installation Quick Start

**Option 1: Visual Studio Build Tools 2022 (Recommended)**
```powershell
# Download and run the installer
# Select "Desktop development with C++" workload
# Includes: MSVC v143 compiler, CMake, Windows SDK
```

**Option 2: Visual Studio 2022 Community**
```powershell
# Download Visual Studio 2022 Community
# During installation, select "Desktop development with C++" workload
```

**Install ODBC Driver 18:**
```powershell
# Download msodbcsql.msi from Microsoft
# Run installer with default options
```

### Verify Prerequisites

Run the automated prerequisite checker:

```powershell
.\check-prerequisites.ps1
```

**Expected output:**
```
========================================
TPCESIMBUILD BUILD PREREQUISITES CHECK
========================================

1. Checking PowerShell execution policy...
✓ PowerShell execution policy: RemoteSigned

2. Checking for Visual Studio Build Tools 2026/2022 or Visual Studio...
✓ Found Visual Studio Build Tools 2022

3. Checking for CMake...
✓ Found CMake: 3.27.1

4. Checking for ODBC Driver 18 for SQL Server...
✓ Found ODBC Driver 18 for SQL Server

========================================
✓ ALL PREREQUISITES MET
========================================
You can proceed with building tpcesimbuild
Run: .\build.ps1
```

## Quick Build

The simplest way to build tpcesimbuild:

```powershell
# Navigate to project directory
cd C:\path\to\tpcesimbuild

# Run the automated build script
.\build.ps1
```

The build script will:
1. ✓ Locate Visual Studio Build Tools or Visual Studio automatically
2. ✓ Configure the Visual Studio compiler environment
3. ✓ Run CMake to generate build files
4. ✓ Compile the project using MSBuild
5. ✓ Produce `build\Release\tpcesimbuild.exe`

**Expected output:**
```
========================================
TPCESIMBUILD BUILD SCRIPT
========================================
Searching for Visual Studio Build Tools (2026, then 2022)...
✓ Found: Visual Studio Build Tools 2022

Configuring build environment...
✓ Visual Studio environment configured

Running CMake configuration...
-- Selecting Windows SDK version 10.0.22621.0
-- Configuring done
-- Generating done
✓ CMake configuration successful

Building tpcesimbuild (Release)...
Microsoft (R) Build Engine version 17.8.3+195e7f5a3
  tpcesimbuild.vcxproj -> <repo>\tpcesimtools\tpcesimbuild\build\Release\tpcesimbuild.exe
✓ Build successful

========================================
BUILD COMPLETE
========================================
Executable: build\Release\tpcesimbuild.exe
Configuration: Release
```

## Manual Build Process

If you prefer to build manually without the script:

### Step 1: Open Developer PowerShell

**Option A: Using Visual Studio 2022**
```powershell
# From Start Menu, search for:
"Developer PowerShell for VS 2022"
```

**Option B: Manually configure environment**
```powershell
# Run vcvars64.bat to set up compiler environment
& "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
```

### Step 2: Generate Build Files with CMake

```powershell
# Navigate to project directory (under the cloned sqlsimtools repo)
cd <repo>\tpcesimtools\tpcesimbuild

# Generate Visual Studio 2022 solution files
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
```

**CMake will:**
- Detect Visual Studio 2022 compiler
- Find ODBC libraries (odbc32.lib, msodbcsql18.lib)
- Find threading libraries (for parallel operations)
- Generate `build\tpcesimbuild.sln` and project files

### Step 3: Build the Project

**Option A: Using CMake**
```powershell
cmake --build build --config Release
```

**Option B: Using MSBuild directly**
```powershell
msbuild build\tpcesimbuild.sln /p:Configuration=Release /m
```

**Option C: Using Visual Studio IDE**
1. Open `build\tpcesimbuild.sln` in Visual Studio
2. Select "Release" configuration
3. Build → Build Solution (Ctrl+Shift+B)

### Step 4: Find the Executable

The compiled executable will be at:
```
build\Release\tpcesimbuild.exe
```

### Step 5: Test the Build

```powershell
.\build\Release\tpcesimbuild.exe -h
```

You should see the help output with all command-line options.

## Build Script Details

### Build Script (`build.ps1`)

The automated build script provides several options:

#### Basic Usage

```powershell
# Default Release build
.\build.ps1

# Debug build (includes symbols, no optimization)
.\build.ps1 -Configuration Debug

# Clean build (removes build directory first)
.\build.ps1 -Clean

# Verbose output (shows detailed compiler messages)
.\build.ps1 -Verbose

# Combined options
.\build.ps1 -Clean -Configuration Release -Verbose
```

#### What the Script Does

1. **Visual Studio Detection**
   - Searches for Visual Studio Build Tools 2026 first (latest)
   - Falls back to Build Tools 2022
   - Falls back to full Visual Studio 2022/2026 if Build Tools not found
   - Automatically selects the best available compiler

2. **Environment Configuration**
   - Runs `vcvars64.bat` to set up compiler paths
   - Sets up MSVC, Windows SDK, and build tool paths
   - Validates that all required tools are available

3. **CMake Configuration**
   - Generates Visual Studio solution files
   - Detects and links ODBC libraries
   - Configures threading support for parallel operations
   - Sets C++17 standard

4. **Build Execution**
   - Compiles all source files (main.cpp, odbc_helper.cpp, schema_builder.cpp, data_generator.cpp, tpce_tables.cpp)
   - Links against ODBC libraries (odbc32.lib, msodbcsql18.lib)
   - Links against threading libraries
   - Applies static runtime linking (no VC++ redistributable needed)
   - Produces portable executable

5. **Output Information**
   - Displays build statistics
   - Shows executable location
   - Reports any errors clearly

#### Script Parameters

| Parameter | Description | Default |
|-----------|-------------|---------|
| `-Clean` | Remove build directory before building | Not set |
| `-Configuration` | Build type: Debug or Release | Release |
| `-Verbose` | Show detailed build output | Not set |

#### Examples

```powershell
# Clean Release build with verbose output
.\build.ps1 -Clean -Verbose

# Debug build for development
.\build.ps1 -Configuration Debug

# Quick rebuild without cleaning
.\build.ps1
```

### CMake Configuration (`CMakeLists.txt`)

The CMake configuration handles:

**Project Settings:**
- Project name: `tpcesimbuild`
- Version: 1.0.0
- Language: C++17
- Minimum CMake version: 3.15

**Dependencies:**
- **ODBC Libraries:** odbc32.lib, msodbcsql18.lib (for database connectivity)
- **Threading:** Threads::Threads (for parallel data loading, index creation, FK creation)
- **Windows SDK:** (automatically detected)

**Compiler Options:**
- `/W4` - Warning level 4 (MSVC)
- `/MT` (Release) - Static runtime linking (no redistributable needed)
- `/MTd` (Debug) - Static runtime linking with debug info
- `_CRT_SECURE_NO_WARNINGS` - Disable CRT security warnings

**Source Files:**
- `src/main.cpp` - Command-line parsing, entry point
- `src/odbc_helper.cpp` - ODBC connection, SQL execution, BCP operations
- `src/schema_builder.cpp` - Database creation, table/index/FK creation
- `src/data_generator.cpp` - TPC-E data generation algorithms
- `src/tpce_tables.cpp` - Table definitions, DDL statements

**Include Files:**
- `include/odbc_helper.h` - ODBC helper class
- `include/schema_builder.h` - Schema builder class
- `include/data_generator.h` - Data generator class
- `include/tpce_tables.h` - Table definitions
- `msodbcsql.h` - separately installed ODBC Driver 18 SDK header (BCP)

## Troubleshooting

### Common Build Errors

#### Error: "Visual Studio not found"

**Problem:** Build script cannot locate Visual Studio or Build Tools

**Solution:**
```powershell
# Install Visual Studio Build Tools 2022
# Download from: https://aka.ms/vs/17/release/vs_BuildTools.exe
# Select "Desktop development with C++" workload
```

Or use the Visual Studio Installer to modify existing installation:
1. Open "Visual Studio Installer"
2. Click "Modify" on Visual Studio 2022
3. Ensure "Desktop development with C++" is checked
4. Click "Modify" to install

#### Error: "CMake not found"

**Problem:** CMake is not installed or not in PATH

**Solution:**
```powershell
# Option 1: Install with Visual Studio Build Tools
# CMake is included in "Desktop development with C++" workload

# Option 2: Install standalone CMake
# Download from: https://cmake.org/download/
# Add to PATH during installation
```

Verify:
```powershell
cmake --version
# Should show: cmake version 3.15 or higher
```

#### Error: "ODBC Driver 18 not found"

**Problem:** ODBC Driver 18 for SQL Server is not installed

**Solution:**
```powershell
# Download ODBC Driver 18
# From: https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server
# Run msodbcsql.msi installer
```

Verify:
```powershell
Get-OdbcDriver | Where-Object {$_.Name -like "*SQL Server*"}
# Should show: ODBC Driver 18 for SQL Server
```

#### Error: "Cannot find msodbcsql18.lib"

**Problem:** SQL Server ODBC SDK is not installed

**Solution:**
```powershell
# The ODBC Driver 18 installer includes the SDK
# Reinstall ODBC Driver 18 for SQL Server
# Library should be at: C:\Program Files\Microsoft SQL Server\Client SDK\ODBC\180\SDK\Lib\x64\msodbcsql18.lib
```

If missing, modify `CMakeLists.txt` to link only odbc32:
```cmake
set(ODBC_LIBRARIES odbc32)
```

#### Error: "LNK2019: unresolved external symbol"

**Problem:** Missing library or incorrect linking

**Common causes:**
- Missing odbc32.lib or msodbcsql18.lib
- Missing threading library
- Incorrect architecture (x86 vs x64)

**Solution:**
```powershell
# Ensure building for x64
cmake -S . -B build -G "Visual Studio 17 2022" -A x64

# Verify libraries in CMakeLists.txt
# Should link: odbc32, msodbcsql18, Threads::Threads
```

#### Error: "Build failed with exit code 1"

**Problem:** Compilation error in source code

**Solution:**
```powershell
# Run build with verbose output to see details
.\build.ps1 -Verbose

# Or build manually to see full error
cmake --build build --config Release --verbose
```

### Build Performance Issues

**Problem:** Build takes a long time

**Solution:**
```powershell
# Use parallel compilation (MSBuild default)
cmake --build build --config Release -- /m

# Or in build.ps1 (already enabled)
.\build.ps1
```

**Problem:** Frequent rebuilds during development

**Solution:**
```powershell
# Use incremental builds (don't use -Clean)
.\build.ps1

# Only clean when needed
.\build.ps1 -Clean
```

### Runtime Library Issues

**Problem:** "VCRUNTIME140.dll not found" when running tpcesimbuild.exe

**Solution:**
The project uses static runtime linking (`/MT`) so this shouldn't occur. If it does:

```powershell
# Verify static linking in CMakeLists.txt
# Should have: /MT for Release, /MTd for Debug

# Rebuild with static runtime
.\build.ps1 -Clean
```

## Advanced Build Options

### Debug Build

Build with debug symbols and no optimization:

```powershell
.\build.ps1 -Configuration Debug
```

**Debug build includes:**
- Full debug symbols (.pdb files)
- No optimization
- Runtime checks
- Executable at: `build\Debug\tpcesimbuild.exe`

**Use Debug build for:**
- Debugging with Visual Studio debugger
- Investigating crashes or issues
- Development and testing

### Custom Generator

Use a different CMake generator:

```powershell
# Ninja (faster builds)
cmake -S . -B build -G "Ninja" -DCMAKE_BUILD_TYPE=Release
cmake --build build

# NMake
cmake -S . -B build -G "NMake Makefiles"
nmake -C build
```

### Custom Build Directory

Build to a different directory:

```powershell
cmake -S . -B mybuild -G "Visual Studio 17 2022" -A x64
cmake --build mybuild --config Release
```

### Cross-Platform Considerations

**Windows (x64):**
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

**Linux (future support):**
```bash
# Install dependencies
sudo apt-get install unixodbc-dev g++ cmake

# Build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

### Cleaning the Build

Remove all build artifacts:

```powershell
# Using build script
.\build.ps1 -Clean

# Manual cleanup
Remove-Item -Recurse -Force build
```

### Building with Different Compilers

**Visual Studio 2022 (v143):**
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
```

**Visual Studio 2026 (v144, if available):**
```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
```

### Parallel Compilation

Enable maximum parallel compilation:

```powershell
# MSBuild (automatic in build.ps1)
msbuild build\tpcesimbuild.sln /m /p:Configuration=Release

# Or specify number of threads
msbuild build\tpcesimbuild.sln /m:8 /p:Configuration=Release
```

## Build Output

### Successful Build

```
build/
├── Release/
│   ├── tpcesimbuild.exe      ← Main executable (statically linked)
│   ├── tpcesimbuild.pdb      ← Debug symbols (Release)
│   ├── sql/                  ← Stored procedure scripts (copied by CMake)
│   │   ├── BrokerVolume.sql
│   │   ├── CustomerPosition.sql
│   │   ├── Get_Next_T_ID.sql
│   │   └── ... (9 more .sql files)
│   └── *.obj                 ← Object files
├── tpcesimbuild.sln          ← Visual Studio solution
├── tpcesimbuild.vcxproj      ← Project file
└── CMakeCache.txt            ← CMake configuration cache
```

**Note:** The `sql/` folder is automatically copied to the build output by CMake. Both `tpcesimbuild.exe` and the `sql/` folder must be distributed together.

### Executable Details

**tpcesimbuild.exe:**
- **Size:** ~200-300 KB (statically linked)
- **Dependencies:** None (uses static runtime)
- **Architecture:** x64 (64-bit)
- **Runtime:** No VC++ redistributable needed
- **Portable:** Can be copied to any Windows x64 system with ODBC Driver 18
- **Required:** Must be distributed with `sql/` folder (12 stored procedure scripts)
  - 11 transaction files + 1 helper (Get_Next_T_ID)
  - Default location: `sql/` in same directory as executable
  - Custom location: Use `-buildscripts <path>` parameter

## Next Steps

After successful build:

1. **Test the executable:**
   ```powershell
   .\build\Release\tpcesimbuild.exe -h
   ```

2. **Run smoke tests (~20 tests, 10-30 seconds):**
   ```powershell
   # Quick validation with existing build
   .\smoke-test.ps1 -SkipBuild

   # Test against Azure SQL Database
   $token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
   .\smoke-test.ps1 -Server "myserver.database.windows.net" -Database "tpce" -UseToken $token -SkipBuild
   ```

3. **Run full test suite (~40 tests, 30-120 seconds):**
   ```powershell
   # Comprehensive regression testing
   .\full-test-suite.ps1 -SkipBuild

   # Skip database operations (faster, for parameter validation only)
   .\full-test-suite.ps1 -SkipBuild -SkipDbOperations
   ```

4. **Verify sql/ folder was copied:**
   ```powershell
   # Should show 12 .sql files
   Get-ChildItem .\build\Release\sql\*.sql
   ```

5. **Build a test database:**
   ```powershell
   .\build\Release\tpcesimbuild.exe -S localhost -E -s 500
   ```

6. **Read the user manual:**
   See [tpcesimbuild.md](tpcesimbuild.md) for complete usage documentation including `-buildscripts` parameter

## Testing Details

Two test scripts are provided for validation:

### smoke-test.ps1
**Purpose:** Quick validation of essential core functionality (~20 tests)

**What it tests:**
- Help display (-h, -?, --help)
- Script generation (-generate-script)
- Scale factor validation (minimum, valid, invalid)
- Thread configuration validation
- File output (-o)
- JSON output (-json) with validation
- Input validation (security - injection prevention)
- Mutually exclusive flags (-drop and -use-existing)

**Usage:**
```powershell
# Default (localhost, Windows auth)
.\smoke-test.ps1

# Skip build step
.\smoke-test.ps1 -SkipBuild

# Azure SQL Database
.\smoke-test.ps1 -Server "myserver.database.windows.net" -Database "tpce" -UseToken $token -SkipBuild
```

### full-test-suite.ps1
**Purpose:** Comprehensive regression testing (~40 tests)

**What it tests:**
- All smoke test functionality
- Database operations (create, populate, verify)
- Multi-threaded data generation (1, 4, 8, 16 threads)
- Authentication modes (Windows, Entra, Token)
- Stress tests with large scale factors
- Custom SQL scripts path validation
- Azure SQL Database compatibility

**Usage:**
```powershell
# Full test suite
.\full-test-suite.ps1 -SkipBuild

# Skip stress tests (faster)
.\full-test-suite.ps1 -SkipBuild -SkipStress

# Skip database operations (parameter validation only)
.\full-test-suite.ps1 -SkipBuild -SkipDbOperations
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
- Builds tpcesimbuild (unless `-SkipBuild` is specified)
- Copies `build\Release\tpcesimbuild.exe` to the release folder
- Copies `sql/` folder (12 stored procedures) to the release folder
- Copies `tpcesimbuild.md` (user manual) to the release folder
- Converts `tpcesimbuild.md` to HTML using pandoc
- Copies the `examples\` folder

Default target: `<suite>/artifacts/win-x64-private-preview/tpcesimbuild`

## Additional Resources

- **CMake Documentation:** https://cmake.org/documentation/
- **Visual Studio Build Tools:** https://visualstudio.microsoft.com/downloads/
- **ODBC Driver 18:** https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server
- **Project README:** [README.md](README.md)
- **User Manual:** [tpcesimbuild.md](tpcesimbuild.md)
- **Setup Guide:** [setup.md](setup.md)

# Developer Setup Guide

This guide helps new developers set up the complete development environment for tpcesim using VS Code.

**How This Tool Was Built:**
Tool development used GitHub Copilot in VS Code, orchestrated by Bob Ward. Imported SQL has separate Benchmark Kit provenance; redistribution permission has not been established.

## Prerequisites

### 1. Visual Studio Code
**Download:** https://code.visualstudio.com/
- Install with default settings
- Restart after installation

### 2. Visual Studio Build Tools 2022/2026 (Recommended) or Visual Studio Community 2022/2026

#### Option A: Visual Studio Build Tools 2022 (Lightweight, ~1GB)
**Recommended for VS Code developers**

**Manual Install (Recommended):**
1. Download: https://aka.ms/vs/17/release/vs_buildtools.exe
2. Run the installer as Administrator
3. In the installer, select **"C++ build tools"** workload
4. Ensure these components are selected:
   - MSVC v143 - VS 2022 C++ x64/x86 build tools (latest)
   - Windows 11 SDK (latest version)
   - CMake tools for Visual Studio
5. Click Install and wait for completion

**Alternative - Command Line Install:**
```powershell
# Download installer
Invoke-WebRequest -Uri "https://aka.ms/vs/17/release/vs_buildtools.exe" -OutFile "vs_buildtools.exe"

# Run installer with C++ components (as Administrator)
.\vs_buildtools.exe --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --quiet --wait
```

**Note:** winget may show Build Tools as "installed" but without C++ components. Use the manual method above to ensure proper installation.

#### Option B: Visual Studio Community 2022/2026 (Full IDE, ~3GB+)
**Download:** https://visualstudio.microsoft.com/downloads/
- During installation, select the **"Desktop development with C++"** workload
- Ensure CMake tools are included

### 3. ODBC Driver 18 for SQL Server
**Download:** https://learn.microsoft.com/en-us/sql/connect/odbc/download-odbc-driver-for-sql-server
- Download "Windows x64" version
- Run installer with default settings
- Required for connecting to SQL Server/Azure SQL

### 4. CMake (if not included with Build Tools)
**Download:** https://cmake.org/download/
- Add to system PATH during installation
- Or install via winget: `winget install Kitware.CMake`

## VS Code Extensions

Install these essential extensions in VS Code:

### Required Extensions

1. **C/C++** by Microsoft (`ms-vscode.cpptools`)
   - Provides IntelliSense, debugging, and code browsing

2. **C/C++ Extension Pack** by Microsoft (`ms-vscode.cpptools-extension-pack`)
   - Includes C/C++, CMake Tools, and other helpful extensions

3. **CMake Tools** by Microsoft (`ms-vscode.cmake-tools`)
   - CMake integration, build configuration, and debugging

### Recommended Extensions

4. **PowerShell** by Microsoft (`ms-vscode.powershell`)
   - For editing build scripts and running PowerShell commands

5. **GitLens** by GitKraken (`eamodio.gitlens`)
   - Enhanced Git capabilities

6. **Error Lens** by Alexander (`usernamehw.errorlens`)
   - Highlights errors and warnings inline

### Install Extensions via Command Line
```powershell
# Install all recommended extensions at once
code --install-extension ms-vscode.cpptools-extension-pack
code --install-extension ms-vscode.powershell
code --install-extension eamodio.gitlens
code --install-extension usernamehw.errorlens
```

## Project Setup

### 1. Clone and Open Project
```powershell
# Clone the repository
git clone <your-repo-url>
cd tpcesim

# Open in VS Code
code .
```

### 2. Verify Your Environment
Run our prerequisite checker:
```powershell
.\check-prerequisites.ps1
```

This script will verify:
- Visual Studio Build Tools or VS Community
- CMake availability
- ODBC Driver 18 for SQL Server
- PowerShell version

### 3. Build the Project
```powershell
# Clean build
.\build.ps1 -Clean

# Or just build
.\build.ps1
```

### 4. Run Smoke Tests
```powershell
# Quick functionality test
.\smoke-test.ps1 -SkipBuild
```

## VS Code Configuration

The project includes these VS Code configuration files:

### `.vscode/c_cpp_properties.json`
- Configures IntelliSense paths and compiler settings
- Automatically configured for Windows with MSVC

### `.vscode/launch.json`
- Debug configurations for the tpcesim executable
- Includes sample command line arguments

### `.vscode/tasks.json`
- Build tasks integrated with VS Code
- Allows building with Ctrl+Shift+P → "Tasks: Run Task"

### `.vscode/settings.json`
- Project-specific settings
- Configures CMake and C++ defaults

## Quick Verification

After setup, verify everything works:

1. **Open the project in VS Code**
2. **Check IntelliSense**: Open `src/main.cpp` - you should see syntax highlighting and error checking
3. **Build**: Press `Ctrl+Shift+P` → "CMake: Build" or use `.\build.ps1`
4. **Debug**: Press F5 to launch debugger (requires build first)

## Troubleshooting

### "CMake not found"
- Ensure CMake is installed and in PATH
- In VS Code: `Ctrl+Shift+P` → "CMake: Scan for Kits"

### "MSVC compiler not found"
- Verify Visual Studio Build Tools or VS Community is installed
- Check that C++ workload/tools were selected during installation
- Run: `.\check-prerequisites.ps1` to verify

### "ODBC Driver not found"
- Install ODBC Driver 18 for SQL Server
- Verify with: `Get-OdbcDriver | Where-Object {$_.Name -like "*SQL Server*"}`

### IntelliSense not working
- Open Command Palette (`Ctrl+Shift+P`)
- Run "C/C++: Reset IntelliSense Database"
- Ensure `.vscode/c_cpp_properties.json` exists

## Development Workflow

1. **Edit code** in VS Code with full IntelliSense support
2. **Build** using `.\build.ps1` or VS Code tasks
3. **Debug** using F5 or the Debug panel
4. **Test** using `.\smoke-test.ps1`
5. **Commit** changes using GitLens or terminal

## TPC-E Database Setup

tpcesim requires a TPC-E database to run tests. You have several options:

### Option 1: Use Existing TPC-E Database
If you already have a TPC-E database set up on SQL Server, you can use it directly:
```powershell
.\build\Release\tpcesim.exe -S localhost -D tpce -E -n 1 -r 10
```

### Option 2: Azure SQL Database
You can use Azure SQL Database with a TPC-E schema:
```powershell
.\build\Release\tpcesim.exe -S myserver.database.windows.net -D tpce -A -n 1 -r 10
```

### Option 3: Local SQL Server for Testing
If you need a local SQL Server for testing:

**SQL Server Express (Free):**
```powershell
# Install SQL Server Express
winget install Microsoft.SQLServer.2022.Express

# Or download from: https://www.microsoft.com/en-us/sql-server/sql-server-downloads
```

**SQL Server Management Studio (SSMS):**
```powershell
# Install SSMS for database management
winget install Microsoft.SQLServerManagementStudio
```

**Note:** Setting up a complete TPC-E database requires the TPC-E toolkit and data generation. Refer to TPC-E benchmark documentation for details on database schema and data generation.

## Optional: Pandoc for Documentation Publishing

If you plan to publish releases using `publish.ps1`, install **pandoc** to generate HTML documentation:

```powershell
# Install pandoc
winget install pandoc

# Or download from: https://pandoc.org/installing.html
```

**What it does:** The `publish.ps1` script uses pandoc to convert `tpcesim.md` to HTML format for distribution.

## Summary

**Minimum required:**
- VS Code + C++ extensions
- Visual Studio Build Tools 2022/2026 (with C++ tools)
- ODBC Driver 18 for SQL Server
- CMake (usually included with Build Tools)
- TPC-E database (for runtime testing)

**Time to set up:** ~15-30 minutes depending on download speeds

**Total disk space:** ~2-3 GB for Build Tools option, ~4-5 GB for full VS Community

Once set up, you'll have a complete C++ development environment optimized for VS Code with full IntelliSense, debugging, and integrated build tools.

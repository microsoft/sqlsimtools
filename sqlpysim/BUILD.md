# Installing sqlpysim

**How This Tool Was Built:**
100% of the code, scripts, and documentation for sqlpysim was developed with GitHub Copilot in Visual Studio Code using various AI models, but 100% orchestrated by Bob Ward.

## Prerequisites Check (Recommended First Step)

For released 1.1.0+ macOS 15+ Apple Silicon use, prefer the versioned
`sqlsimtools` Homebrew bottle:
[installation guide](../INSTALL.md#install-on-macos-arm64-homebrew) and
[macOS guide](MACOS-PRIVATE-PREVIEW.md). It supplies isolated Python 3.11,
wheels, and the OpenSSL-aware `libexec/python` launcher for CLI and Studio;
no user-created venv or manual pip setup is required. Run `sqlpysim` on PATH.
The instructions below apply to source/standalone Python setups.

Before installing, check that Python 3.10 or later is available, then after
installing the requirements below, check that the `mssql-python` driver imports:

```powershell
python --version
python -c "import mssql_python; print('mssql-python', mssql_python.__version__)"
```

To check everything the source test suites need, including ODBC connectivity
and the AdventureWorksLT fixture, run `..\scripts\check-test-prerequisites.ps1`
from this directory.

## Microsoft package-feed proxy (Windows)

If your environment requires Microsoft's package-feed proxy, run these
commands **before installing dependencies**:

```powershell
py -m pip config set global.index-url https://packagefeedproxy.microsoft.io/pypi/simple/
py -m pip config list -v
```

The first command persists pip's package-index setting; it is not a
repository-local change. The second shows the configuration files and
settings pip loads so you can check which index is selected. If you use an
activated virtual environment, you can replace `py` with `python` to inspect
pip with that interpreter.

Then use the normal installation commands below without an explicit
`--index-url https://pypi.org/simple`, which would override the configured
proxy. A `PIP_INDEX_URL` environment variable also overrides the configuration
file. Other environments can keep their existing package-index configuration.

Configuring the proxy does not guarantee that the pinned driver version is
available in that feed. If pip cannot find it, check feed availability rather
than downgrading the requirement or treating a source build as validation of
the published wheel.

## Quick Install

### Option 1: pip install (Recommended)

```powershell
# Install runtime dependencies
pip install mssql-python

# Verify installation
python sqlpysim.py -h
```

### Option 2: Install from requirements.txt

```powershell
pip install -r requirements.txt
```

### Option 3: Install as package

```powershell
pip install -e .
```

## Requirements

### Python 3.10 or Later (Required)

**Download:** https://www.python.org/downloads/

sqlpysim requires Python 3.10 or later. The mssql-python driver requires Python 3.10+.

```powershell
# Check Python version
python --version
```

### mssql-python Driver (Required)

The mssql-python driver is Microsoft's native Python driver for SQL Server. Its wheels include the native connectivity layer, so no separately installed ODBC driver is required.

The 1.1.0 candidate pin is `mssql-python==1.19.0`, required for the
`Cursor.cancel()` API used by `-maxruntime`. Earlier Windows x64 live smoke
and full results apply to 1.18.0, not this new candidate. Revalidation of
1.19.0 on Windows, Ubuntu, and Azure is pending. The full suites include a
maximum-runtime cancellation check; unit tests exercise execute, fetch,
next-result cancellation, retry delays, and final JSON.
For ongoing policy and cadence, see [../DRIVER-COMPATIBILITY.md](../DRIVER-COMPATIBILITY.md).

**Install:**
```powershell
pip install mssql-python
```

**Platform-specific requirements:**

| Platform | Additional Requirements |
|----------|------------------------|
| **Windows** | None (batteries included) |
| **Linux (Debian/Ubuntu)** | `apt-get install -y libltdl7 libkrb5-3 libgssapi-krb5-2` |
| **Linux (RHEL)** | `dnf install -y libtool-ltdl krb5-libs` |
| **macOS** | `brew install openssl` |

### Azure CLI (Optional - for Token Authentication)

**Download:** https://learn.microsoft.com/en-us/cli/azure/install-azure-cli

Only required if you plan to use token authentication (`-T` option):

```powershell
az login
$token = (az account get-access-token --resource https://database.windows.net/ --query accessToken -o tsv)
$token | python sqlpysim.py -S myserver.database.windows.net -d mydb -T - -Q "SELECT @@VERSION"
```

## Verification

After installation, verify everything works:

```powershell
# Show help
python sqlpysim.py -h

# Quick connection test (requires local SQL Server)
python sqlpysim.py -S localhost -E -C -Q "SELECT @@VERSION"

# Run smoke tests
.\smoke-test.ps1
```

## Testing

### Quick Smoke Test (Recommended First Step)

Run the minimal smoke test for quick validation (~2-3 seconds):

```powershell
.\smoke-test.ps1

# Skip pip install check
.\smoke-test.ps1 -SkipInstall
```

### Comprehensive Testing

For complete validation:

```powershell
.\full-test-suite.ps1

# With Azure SQL
$token = (az account get-access-token --resource https://database.windows.net --query accessToken -o tsv)
.\full-test-suite.ps1 -ServerName "myserver.database.windows.net" -DatabaseName "mydb" -UseToken $token
```

The suites pass `-UseToken` and `-Password` values to sqlpysim through stdin
(`-T -` and `-P -`), so the secret never appears in a process list. On Linux,
use `--token-file` or `--password-file` with the Bash suites for the same
reason.

## Troubleshooting

### "mssql-python driver not installed"

```powershell
pip install mssql-python
```

### "SSL certificate error" on localhost

Use `-C` flag to trust server certificate:
```powershell
python sqlpysim.py -S localhost -E -C -Q "SELECT 1"
```

### Python version error

Upgrade to Python 3.10 or later:
```powershell
python --version  # Must be 3.10+
```

### Permission denied on Linux

Install system dependencies:
```bash
# Debian/Ubuntu
sudo apt-get install -y libltdl7 libkrb5-3 libgssapi-krb5-2

# RHEL/CentOS
sudo dnf install -y libtool-ltdl krb5-libs
```

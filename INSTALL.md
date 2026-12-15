# Install sqlsimtools

The recommended installation method is to download a versioned archive from
[GitHub Releases](https://github.com/microsoft/sqlsimtools/releases) and extract
it into the project where you want to use the tool.

Release archives are project overlays. They include the runtime, examples,
manuals, and workspace agent guidance in their expected relative paths.

## Choose a package

Replace `<version>` with the release version shown on GitHub.

| Tool | Supported public platform | Release asset |
| --- | --- | --- |
| sqlsim | Windows x64 | `sqlsim-<version>-win-x64.zip` |
| sqlsim | Windows ARM64 | `sqlsim-<version>-win-arm64.zip` |
| sqlsim | Ubuntu 24.04/26.04 LTS x64 | `sqlsim-<version>-linux-x64.tar.gz` |
| sqlpysim | Windows or Ubuntu with Python 3.10+ | `sqlpysim-<version>-src.zip` |
| sqlsimtools: sqlsim Studio with the complete sqlsim and sqlpysim packages | Windows x64 | `sqlsimtools-<version>-win-x64.zip` |
| sqlsim Studio with both engine payloads, starting with 1.1.0 | Ubuntu 24.04/26.04 LTS x64 | `sqlsimstudio-<version>-linux-x64.tar.gz` |
| sqlsim Studio with both engine payloads, starting with 1.1.0 | Windows ARM64 | `sqlsimstudio-<version>-win-arm64.zip` |
| All three tools, starting with 1.1.0 | macOS 15+ ARM64 (Apple Silicon) | [Versioned Homebrew bottle](#install-on-macos-arm64-homebrew) |

The newest release is always at
<https://github.com/microsoft/sqlsimtools/releases/latest>; older versions are on
the [Releases](https://github.com/microsoft/sqlsimtools/releases) page.

Starting with 1.1.0, Studio is Public Preview on all platforms listed above.
Public Preview is for general evaluation, not a claim that every OS/browser,
SQL target, or authentication combination has been validated. Development
Actions artifacts are not substitutes for the versioned release packages.

Validated driver versions, and what to expect from newer driver releases, are
documented in [DRIVER-COMPATIBILITY.md](DRIVER-COMPATIBILITY.md).

## Install on macOS ARM64 (Homebrew)

Starting with **1.1.0**, all three tools are **Public Preview** on Apple
Silicon with macOS 15 or later. Intel Macs are not supported. These instructions
apply after the selected release is published; the older 1.0.0 release does
not include Homebrew assets.

Install [Homebrew](https://brew.sh) using its official instructions. Check
`uname -m` reports `arm64` and `brew --prefix` reports `/opt/homebrew`; do not
install this bottle through an Intel/Rosetta Homebrew.

Install Microsoft's ODBC Driver 18 (required by native sqlsim). Accept the
driver license only if you agree to it:

```bash
brew tap microsoft/mssql-release https://github.com/Microsoft/homebrew-mssql-release
brew trust microsoft/mssql-release
HOMEBREW_ACCEPT_EULA=Y brew install msodbcsql18
odbcinst -q -d -n 'ODBC Driver 18 for SQL Server'
```

Create a local tap once. If `microsoft/sqlsimtools` already appears in
`brew tap`, skip `brew tap-new`:

```bash
brew tap-new --no-git microsoft/sqlsimtools
```

Download the formula from the **specific official release**, not from a
development branch. Review it before trusting and installing it:

```bash
version=1.1.0
formula="$(brew --repository microsoft/sqlsimtools)/Formula/sqlsimtools.rb"
curl --fail --location --output "$formula" \
  "https://github.com/microsoft/sqlsimtools/releases/download/v${version}/sqlsimtools.rb"
cat "$formula"
brew trust microsoft/sqlsimtools
brew install --force-bottle microsoft/sqlsimtools/sqlsimtools
brew test microsoft/sqlsimtools/sqlsimtools
sqlsim --version
sqlpysim --version
sqlsimstudio
```

The formula pins the release version, source commit, payload SHA-256, and
bottle SHA-256. Homebrew verifies the downloaded bottle. The release also
includes `SHA256SUMS-macos.txt` for independent verification of its macOS
assets. `sqlsimtools-<version>-macos-arm64.tar.gz` is the formula's prebuilt
payload, not a standalone recommended installer or a source-build archive.

Homebrew supplies Python 3.11, OpenSSL, and unixODBC, and installs the pinned
Python driver from included wheels into an isolated environment. No separate
Python, pip, .NET installation, or activated virtual environment is needed.
Launch Studio through `sqlsimstudio`, so it discovers both engines and the
same OpenSSL-aware Python launcher used by `sqlpysim`. PowerShell is only
needed for optional PowerShell examples/test suites, not normal tool use.

For a first Azure SQL query, use an access token from an authorized Azure CLI
session, passed on stdin:

```bash
az account get-access-token --resource https://database.windows.net \
  --query accessToken -o tsv |
  sqlsim -S <server>.database.windows.net -d <database> -T - -N m -Q "SELECT 1"
```

Use the same arguments with `sqlpysim`. For SQL authentication use `-U` with
`-P -` and pass the password on stdin. Entra interactive (`-A` without a
noninteractive method) is not supported on macOS. Run only against authorized
databases; start with one connection before increasing load.

**Distribution limits:** Developer ID signing and Apple notarization are not
provided. Human clean-Mac/quarantine and Safari acceptance was not obtained;
automated build, install, startup, and recorded SQL checks do not prove those
experiences. If macOS blocks execution, stop and report the exact message.
Do not disable Gatekeeper or remove quarantine attributes. Studio uses system
ICU on macOS, so culture-sensitive comparisons may differ from Windows/Linux.

### Upgrade or uninstall the macOS package

This is a release-file-backed local tap, not an automatically updated remote
tap. `brew update` alone does not fetch a new sqlsimtools formula. Download and
review the desired version's formula using the commands above, then:

```bash
brew upgrade --force-bottle microsoft/sqlsimtools/sqlsimtools
brew test microsoft/sqlsimtools/sqlsimtools
```

To remove the package:

```bash
brew uninstall sqlsimtools
brew untap microsoft/sqlsimtools
```

Uninstall does not remove Studio's per-user settings or saved results.
If you installed the older experiment, first run `brew uninstall
sqlsimtools-preview` to avoid its conflicting command names; the stable
package does not overwrite that installation silently.

## Install sqlsim on Windows

1. Install [Microsoft ODBC Driver 18 for SQL Server](https://learn.microsoft.com/sql/connect/odbc/download-odbc-driver-for-sql-server).
2. Download `sqlsim-<version>-win-x64.zip` from the release.
3. If you trust the archive downloaded from the official release, remove
   Windows' Internet security mark before extracting it:

```powershell
Unblock-File .\sqlsim-<version>-win-x64.zip
Expand-Archive .\sqlsim-<version>-win-x64.zip -DestinationPath .
```

For Windows ARM64, substitute the `win-arm64` archive name. Unblocking before
extraction prevents PowerShell from rejecting the included unsigned example
scripts under the `RemoteSigned` execution policy.

If you already extracted the archive, unblock only its PowerShell scripts:

```powershell
Get-ChildItem .\sqlsim -Recurse -File -Filter *.ps1 | Unblock-File
```

4. Verify the executable:

```powershell
.\sqlsim\x64\sqlsim.exe --version
.\sqlsim\x64\sqlsim.exe -h
```

If a script still reports that it is not digitally signed, run
`Get-ExecutionPolicy -List`. A `MachinePolicy` or `UserPolicy` of `AllSigned`
is organization-managed and requires an approved signing or execution process
from your administrator. Do not weaken a managed execution policy.

The resulting project layout includes:

```text
your-project/
|-- .github/
|   |-- agents/sqlsimtools-workload-builder.agent.md
|   `-- skills/sqlsim/SKILL.md
`-- sqlsim/
    |-- AGENTS.md
    |-- examples/
    |-- replay/
    |-- sqlsim.md
    `-- x64/sqlsim.exe
```

## Install sqlsim on Ubuntu

1. Install unixODBC and Microsoft ODBC Driver 18 using Microsoft's
   [Linux installation instructions](https://learn.microsoft.com/sql/connect/odbc/linux-mac/installing-the-microsoft-odbc-driver-for-sql-server).
2. Download `sqlsim-<version>-linux-x64.tar.gz` from the release.
3. Extract it at your project root:

```bash
tar -xzf sqlsim-<version>-linux-x64.tar.gz
./sqlsim/x64/sqlsim --version
./sqlsim/x64/sqlsim -h
```

The Linux executable has no `.exe` extension. If an archive tool did not retain
its executable bit, run `chmod +x ./sqlsim/x64/sqlsim`.

## Install sqlpysim

sqlpysim requires Python 3.10 or later.

Windows environments that require Microsoft's package-feed proxy should
[configure pip before installing dependencies](sqlpysim/BUILD.md#microsoft-package-feed-proxy-windows).

1. Download `sqlpysim-<version>-src.zip` from the release.
2. On Windows, if you trust the download, unblock it so the included PowerShell
   examples run: `Unblock-File .\sqlpysim-<version>-src.zip`.
3. Extract it at your project root.
4. Create a virtual environment and install the pinned requirements:

```powershell
python -m venv .venv
.\.venv\Scripts\Activate.ps1
python -m pip install --upgrade pip
python -m pip install -r .\sqlpysim\requirements.txt
python .\sqlpysim\sqlpysim.py --version
```

On Linux:

```bash
python3 -m venv .venv
. .venv/bin/activate
python -m pip install --upgrade pip
python -m pip install -r ./sqlpysim/requirements.txt
python ./sqlpysim/sqlpysim.py --version
```

See [sqlpysim/SETUP.md](sqlpysim/SETUP.md) for platform-specific Python driver
dependencies.

## Install sqlsim Studio

sqlsim Studio is a local browser app for building, running, monitoring, and
comparing workloads. It ships in the sqlsimtools Windows x64 package, which also
contains the complete sqlsim and sqlpysim packages that Studio uses as its
engines. Studio is self-contained; you do not need to install .NET.
Starting with 1.1.0, standalone public packages also support
[Ubuntu x64](#install-studio-on-ubuntu-x64) and
[Windows ARM64](#install-studio-on-windows-arm64); macOS uses
[Homebrew](#install-on-macos-arm64-homebrew).
The following Windows x64 instructions describe the complete bundle.

### Prerequisites

- Microsoft ODBC Driver 18 for SQL Server, required by the bundled `sqlsim`
  engine. See [DRIVER-COMPATIBILITY.md](DRIVER-COMPATIBILITY.md).
- Current Microsoft Edge or Google Chrome.
- Optional: Python 3.10 or later, only if you want to use the `sqlpysim`
  engine.

### Install and start

1. Download `sqlsimtools-<version>-win-x64.zip` from
   [GitHub Releases](https://github.com/microsoft/sqlsimtools/releases).
2. If you trust the download, unblock it before extracting. Studio is not code
   signed, so a blocked download triggers a SmartScreen warning when Studio
   starts, and PowerShell rejects the included example scripts. Right-click the
   ZIP, choose **Properties**, select **Unblock**, and click **OK**, or run:

   ```powershell
   Unblock-File .\sqlsimtools-<version>-win-x64.zip
   ```

   If you already extracted it, run this from the extracted folder instead:

   ```powershell
   Get-ChildItem . -Recurse -File -Include *.exe, *.ps1 | Unblock-File
   ```

3. Extract it to a folder you control, such as `C:\Tools\sqlsimtools`.
4. Double-click `sqlsimstudio\sqlsimstudio.exe`.

Studio opens your default browser. The header shows the Studio version, and the
**Execution engine** list shows the engine versions.

The extracted folder contains:

```text
README.md
examples\            shared SQL scripts, JSON workloads, and replay inputs
tutorials\           linked step-by-step guides
sqlsimstudio\        sqlsimstudio.exe, manual, CONFIGURATION.md
sqlsim\              the complete sqlsim x64 package (x64\sqlsim.exe, manual, examples, reports, replay)
sqlpysim\            the complete sqlpysim package (sqlpysim.py, requirements.txt, manual, examples)
.github\             agent skills for each tool and the Workload Builder agent
```

Studio runs `sqlsim\x64\sqlsim.exe` and `sqlpysim\sqlpysim.py` from the
sqlsimtools folder. Keep the folder structure intact. The `sqlsim` and
`sqlpysim` folders are the same as the separate downloads, so the command-line
tools are ready to use too.

### Enable the optional sqlpysim engine

Create a Python environment named `.venv` in the sqlsimtools folder and install
the sqlpysim dependencies. The same environment runs sqlpysim from the command
line:

```powershell
cd C:\Tools\sqlsimtools
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install --upgrade pip
.\.venv\Scripts\python.exe -m pip install -r .\sqlpysim\requirements.txt
```

Refresh Studio. The engine list should show `sqlpysim <version> ·
mssql-python` without a warning.

Studio chooses Python in this order:

1. The `SQLSIM_STUDIO_PYTHON_PATH` environment variable.
2. `.venv\Scripts\python.exe` beside `sqlsimstudio.exe`.
3. `.venv\Scripts\python.exe` in the sqlsimtools folder.
4. `python` on `PATH`.

If the engine list says **Python not found** or **mssql-python not
installed**, repeat the commands above or set `SQLSIM_STUDIO_PYTHON_PATH` to the
Python executable that has `mssql-python` installed.

Open `sqlsimstudio\sqlsimstudio.html` for the browser-friendly offline manual.
The Markdown source is `sqlsimstudio\sqlsimstudio.md` in the package and
[sqlsimstudio/sqlsimstudio.md](sqlsimstudio/sqlsimstudio.md) in this repository.
See [sqlsimstudio/README.md](sqlsimstudio/README.md) for browser support,
security behavior, and preview limitations.

## Install Studio on Ubuntu x64

Starting with 1.1.0, Ubuntu **24.04 and 26.04 LTS x64** are Public Preview
platforms. Download `sqlsimstudio-<version>-linux-x64.tar.gz` after that release
is published. Other Linux distributions and Linux ARM64 are not supported.

1. Install unixODBC and Microsoft ODBC Driver 18 using Microsoft's
   [Linux instructions](https://learn.microsoft.com/sql/connect/odbc/linux-mac/installing-the-microsoft-odbc-driver-for-sql-server).
2. Use a graphical desktop session with current Edge, Chrome, or Firefox.
   Studio binds to loopback; do not expose its port as a remote service.
3. Extract the complete archive into a new directory:

```bash
mkdir sqlsimstudio-<version>
tar -xzf sqlsimstudio-<version>-linux-x64.tar.gz -C sqlsimstudio-<version>
cd sqlsimstudio-<version>
./sqlsim/sqlsim --version
./sqlsimstudio
```

Keep `sqlsim/`, `sqlpysim/`, `.github/`, examples, manuals, and native
libraries beside Studio. No .NET installation is needed.

To enable the optional Python engine, install Python 3.10+ and venv support
using your OS package manager, then:

```bash
python3 -m venv .venv
.venv/bin/python -m pip install -r sqlpysim/requirements.txt
export SQLSIM_STUDIO_PYTHON_PATH="$PWD/.venv/bin/python"
./sqlsimstudio
```

See [Python platform prerequisites](sqlpysim/SETUP.md) if driver imports
report a missing system library. Use access-token or SQL authentication;
Entra interactive authentication is not supported on Linux.

## Install Studio on Windows ARM64

Starting with 1.1.0, use the native
`sqlsimstudio-<version>-win-arm64.zip` on Windows ARM64, not the Windows x64
bundle through emulation.

1. Install **ARM64** Microsoft ODBC Driver 18 using Microsoft's
   [download instructions](https://learn.microsoft.com/sql/connect/odbc/download-odbc-driver-for-sql-server).
2. Use current Edge or Chrome.
3. If you trust the official unsigned download, unblock the ZIP before
   extraction, as in the Windows x64 instructions above. Respect managed
   execution policy and security controls; stop and report blocked execution
   rather than disabling protection.
4. Extract to a new directory and launch the executable at its root:

```powershell
Unblock-File .\sqlsimstudio-<version>-win-arm64.zip
Expand-Archive .\sqlsimstudio-<version>-win-arm64.zip -DestinationPath .\Studio-arm64
cd .\Studio-arm64
.\sqlsim\sqlsim.exe --version
.\sqlsimstudio.exe
```

Keep the complete extracted directory intact. Studio and sqlsim are native
ARM64; Studio is self-contained and does not need .NET installed.

The optional Python engine requires **native ARM64 Python 3.11+**:

```powershell
python -c "import sysconfig; assert sysconfig.get_platform() == 'win-arm64', 'Install native ARM64 Python'"
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r .\sqlpysim\requirements.txt
$env:SQLSIM_STUDIO_PYTHON_PATH = (Resolve-Path .\.venv\Scripts\python.exe).Path
.\sqlsimstudio.exe
```

### Standalone package verification and upgrades

Both standalone packages include `BUILD-INFO.json` with the release version,
runtime, exact source commit, and Actions build URL. Native build, clean
archive extraction, engine startup, Studio startup, and offline API suites
are automated gates; the same Linux archive is checked on Ubuntu 24.04 and
26.04. This does **not** establish real-browser/clean-desktop acceptance or
fresh platform-specific live SQL/authentication coverage. Those remain
explicit Public Preview gaps, not passing tests.

To upgrade, shut down Studio, extract the newer archive into a new directory,
and recreate any optional venv using its shipped requirements. Do not overlay
different versions or architectures. Keep saved results and workloads outside
the installation. To uninstall, shut down Studio and remove only its extracted
installation directory; per-user settings and separately saved results remain.

## Install both command-line tools

The sqlsim and sqlpysim archives can be extracted into the same project. Their
tool and skill paths do not overwrite each other. Both contain the same shared
Workload Builder at:

```text
.github/agents/sqlsimtools-workload-builder.agent.md
```

VS Code usually discovers the new skills and custom agent automatically. If a
skill or the Workload Builder does not appear in chat, reload the window
(**Developer: Reload Window**) or restart your agent client. See
[Using sqlsimtools with agents](USING-WITH-AGENTS.md).

## Upgrade

1. Download the desired newer release asset.
2. Keep workload scripts and result files outside the installed `sqlsim/` or
   `sqlpysim/` directory.
3. Replace the old tool directory with the directory from the new archive.
4. Allow the new archive to update its matching `.github/skills/` entry and the
   shared Workload Builder.
5. Run `--version` and `-h` before connecting to a database.

GitHub retains older published releases, so you can reinstall or compare an
older version from the repository's
[Releases](https://github.com/microsoft/sqlsimtools/releases) page.

## Build instead

To compile from source or create local release-shaped output, continue to
[BUILDING.md](BUILDING.md). To build from a source checkout and install into a
project in one step, use `scripts\install-local.ps1`, described in
[Install a source build into a project](BUILDING.md#install-a-source-build-into-a-project).

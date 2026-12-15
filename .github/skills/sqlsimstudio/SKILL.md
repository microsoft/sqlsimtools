---
name: sqlsimstudio
description: "Use when a user wants to install, launch, configure, authenticate, run, monitor, compare, or troubleshoot released sqlsim Studio, including Windows packages, macOS ARM64 Homebrew bottles, browser bootstrap, sqlsim or sqlpysim workloads, JSON results, Query Store statistics, cancellation, saved configurations, themes, or A/B comparisons. DO NOT USE FOR: source builds, CI, repository manual acceptance testing, or repository load-test tier recording."
---

# Use sqlsim Studio

sqlsim Studio is a local browser application for configuring, running,
monitoring, and comparing SQL Server workloads. It starts a loopback-only web
server and opens the interface in the user's browser. It does not send workload
data to a hosted service.

## Choose the right workflow

- Use this skill for an installed or extracted Studio release.
- Use `sqlsimstudio-manual-test` for the source repository's manual acceptance
  checklist.
- Use `sqlsimstudio-load-test` for the source repository's light, medium, and
  heavy AdventureWorksLT test tiers.
- Use `sqlsimtools-build` to build or test Studio from source.
- Use `sqlsim` or `sqlpysim` for direct command-line execution.

## Platform status

| Platform | v1.1.0 status |
| --- | --- |
| Windows x64 | Public Preview release |
| Ubuntu 24.04/26.04 LTS x64 | Public Preview; standalone archive |
| Windows ARM64 | Public Preview; standalone archive |
| macOS 15+ Apple Silicon ARM64 | Public Preview; versioned Homebrew bottle |

Public availability does not establish clean-desktop installation, real-browser
acceptance, or live SQL coverage on the newly public platforms. Actual Safari,
Linux browsers, and Windows ARM64 browser end-to-end acceptance remain
unestablished. Record those results separately; never infer a pass from offline
checks. Legacy `studio-private-preview` workflow filenames and test helpers
are general Public Preview validation kits, not access restrictions.

## Locate and launch the package

### macOS ARM64 Homebrew

See the [installation guide](https://github.com/microsoft/sqlsimtools/blob/main/INSTALL.md#install-on-macos-arm64-homebrew).
Install Microsoft's ODBC Driver 18 prerequisite manually, then the bottle:

```bash
brew tap microsoft/mssql-release https://github.com/Microsoft/homebrew-mssql-release
brew trust microsoft/mssql-release
HOMEBREW_ACCEPT_EULA=Y brew install msodbcsql18
brew tap-new --no-git microsoft/sqlsimtools
curl -fL https://github.com/microsoft/sqlsimtools/releases/download/v1.1.0/sqlsimtools.rb \
  -o "$(brew --repository microsoft/sqlsimtools)/Formula/sqlsimtools.rb"
brew trust microsoft/sqlsimtools
brew install --force-bottle microsoft/sqlsimtools/sqlsimtools
sqlsimstudio
```

Skip `brew tap-new` if that local tap already exists. The `sqlsimtools`
formula installs public commands `sqlsim`, `sqlpysim`, and `sqlsimstudio`.
It supplies isolated Python 3.11, wheels, and the OpenSSL-aware
`libexec/python` launcher for CLI and Studio. Both engines are included;
no user-created Python venv or .NET runtime installation is needed.
Public assets are `sqlsimtools-<version>-macos-arm64.tar.gz` (binary source
payload for the formula), `sqlsimtools.rb`,
`sqlsimtools-<version>.arm64_sequoia.bottle.tar.gz`, and `SHA256SUMS-macos.txt`.
Use the formula/bottle, not payload extraction, as the normal install path.
Signing/notarization are not provided. If macOS blocks execution, stop and
report it; never bypass Gatekeeper or remove quarantine. Public Preview
does not establish human Mac/Safari acceptance; Safari, Edge, Chrome, and
Firefox on Mac remain browser targets rather than native acceptance evidence.

### Windows x64 extracted package

Studio's public Windows x64 release is `sqlsimtools-<version>-win-x64.zip`. It
contains Studio plus the complete sqlsim x64 and sqlpysim packages:

```text
README.md
sqlsimstudio/sqlsimstudio.exe
sqlsimstudio/sqlsimstudio.md
sqlsimstudio/sqlsimstudio.html
sqlsimstudio/CONFIGURATION.md
sqlsimstudio/sqlsimstudio-cleanup.ps1
examples/README.md
examples/sql/
examples/workload/
examples/replay/
examples/convert-workload-for-studio.ps1
tutorials/README.md
sqlsim/x64/sqlsim.exe
sqlsim/examples/results/index-baseline.json
sqlsim/examples/reports/
sqlsim/replay/
sqlpysim/sqlpysim.py
sqlpysim/requirements.txt
.github/skills/sqlsimstudio/SKILL.md
```

Studio is self-contained; no separate .NET runtime is required. Install
Microsoft ODBC Driver 18 x64 separately for the bundled native engine.

Studio runs `sqlsim/x64/sqlsim.exe` and `sqlpysim/sqlpysim.py` from the
sqlsimtools folder. Shared `examples/sql/any-database/` and
`examples/workload/any-database/` hold catalog inputs; the corresponding
`adventureworkslt/` subfolders hold light, medium, and heavy sample-data tiers.
Portable captures are in `examples/replay/`. For Compare without a database,
import `sqlsim/examples/results/index-baseline.json` and `index-candidate.json`.
Use `examples/convert-workload-for-studio.ps1` before **Import JSON** when a
sqlsim workload references SQL files with `file`; set `-WorkingDirectory` to the
CLI working directory when its relative paths are not workload-relative.

Launch from the extracted sqlsimtools folder:

```powershell
.\sqlsimstudio\sqlsimstudio.exe
```

For this Windows package, create `.venv` in the sqlsimtools folder and install
the sqlpysim requirements. Studio uses `SQLSIM_STUDIO_PYTHON_PATH`, then `.venv`
beside `sqlsimstudio.exe`, then `.venv` in the sqlsimtools folder, then
`python` on `PATH`:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r .\sqlpysim\requirements.txt
```

### Ubuntu x64 and Windows ARM64 standalone packages

See the [Ubuntu x64 installation guide](https://github.com/microsoft/sqlsimtools/blob/main/INSTALL.md#install-studio-on-ubuntu-x64)
or [Windows ARM64 installation guide](https://github.com/microsoft/sqlsimtools/blob/main/INSTALL.md#install-studio-on-windows-arm64).
Download `sqlsimstudio-<version>-linux-x64.tar.gz` for Ubuntu 24.04/26.04 LTS
x64 or `sqlsimstudio-<version>-win-arm64.zip` for Windows ARM64 from the public
GitHub Release and extract it to a folder you control.

Both archives place Studio at the archive root (`sqlsimstudio` on Linux,
`sqlsimstudio.exe` on Windows), the native engine in `sqlsim/sqlsim` or
`sqlsim\sqlsim.exe`, and Python source in `sqlpysim/`. They also include
`.github/skills/sqlsimstudio/SKILL.md`, `README.md`, `BUILD-INFO.json`, licenses,
the manual, configuration documentation, examples, and tutorials. Keep this
layout intact; it is not the nested Windows x64 bundle layout.

Studio is self-contained; no separate .NET runtime is needed. Install
Microsoft ODBC Driver 18 separately, matching the native architecture: x64 on
Ubuntu or ARM64 on Windows. From the extracted root, launch `./sqlsimstudio`
on Ubuntu or `.\sqlsimstudio.exe` on Windows ARM64. If execution is blocked,
stop and report the message; do not bypass operating-system security policies.

Python is optional. For sqlpysim on Ubuntu, use Python 3.10+ (CI uses 3.11):

```bash
python3 -m venv .venv
./.venv/bin/python -m pip install -r ./sqlpysim/requirements.txt
```

For sqlpysim on Windows ARM64, use native ARM64 Python 3.11+ from the standalone
root:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r .\sqlpysim\requirements.txt
```

Studio can use the `.venv` beside its executable; set
`SQLSIM_STUDIO_PYTHON_PATH` to `.venv/bin/python` on Linux or
`.venv\Scripts\python.exe` on Windows (prefer an absolute interpreter path)
if explicit selection is needed. Refresh Studio after installing dependencies.

### Browser bootstrap and shutdown

Studio binds to a random loopback port and opens a one-time bootstrap URL in
the default browser. Treat that URL as a temporary local credential:

- Do not paste or publish it.
- Do not replace its host with a remote name.
- If the browser did not open, stop Studio and launch it again rather than
  sharing or repeatedly reusing an old bootstrap URL.
- Shut Studio down with the power button so an active child workload is also
  stopped.

## Configure a connection

1. Choose `sqlsim` for the lowest client overhead, replay, and the full native
   feature set.
2. Choose `sqlpysim` to exercise Microsoft's native `mssql-python` driver.
3. Enter the SQL Server or Azure SQL target and database.
4. Select exactly one authentication mode.
5. Review encryption and certificate settings.
6. Use **Test connection** before starting a load.

Server and Database offer editable recent-name dropdowns shared by Configure
and Live A/B. Studio saves up to 50 successfully connected server/database pairs
in its local per-user settings file, never credentials or SQL. Database
suggestions depend on the entered server. Use **Clear connection history** in
App Settings to remove them immediately without changing the theme or entered values.

Supported authentication modes are Windows/Kerberos integrated, Microsoft
Entra token, Microsoft Entra interactive, managed identity, service principal,
and SQL authentication. Availability depends on the platform, engine, and
target.

Never put passwords, access tokens, or client secrets in chat, saved
configuration files, SQL text, screenshots, or command arguments. Studio keeps
the current secret in server memory and passes it to the child engine through
standard input. Saved configurations always clear and omit the secret.

For Azure SQL token authentication, acquire a token for the database audience
outside Studio, then paste it into the credential field:

```powershell
az account get-access-token --resource https://database.windows.net --query accessToken -o tsv
```

## Choose a workload mode

| Mode | Use it for |
| --- | --- |
| Query | One SQL batch with a connection and iteration count |
| SQL File | A `.sql` script, including `GO`-separated batches |
| Workload | Multiple scripts with independent connections, iterations, and think time |
| Replay | Native sqlsim session-ordered or load-stress replay from converted XML |

Replay requires the `sqlsim` engine. When switching engines, follow the
capability messages in the interface instead of forcing an unsupported
combination.

Select the converted replay XML and review the preflight event/session summary
before running. Studio summarizes the entire capture but displays at most 100
capture-preview rows. Original-versus-Replay results aggregate the entire
capture by exact SQL text; they are not limited to the preview. Replay defaults
to Final results to minimize streaming overhead, but Live progress also writes
canonical final JSON so the same comparison is available after completion.
Replay preserves supported
statement order within captured sessions but does not reproduce timestamp
pacing, transactions, think time, connection state, or session `SET` options.
Treat the XML as sensitive because it can contain SQL text and literal values.
This Studio release accepts Replay files with zero or one captured database.
It runs captures without database context in the selected Studio target and
redirects one captured database to that target. It rejects multi-database
captures during preflight; source-to-target mapping is deferred. Studio
validates connectivity, not schema or data equivalence, so confirm the target
contains synchronized schema and data before comparing performance.

Enable **Collect per-query performance** to compare original XEvent duration,
CPU, reads, rows, execution counts, and outcomes with Replay measurements.
Runtime query statistics show a bounded SPID list for each query in Query, SQL
file, Workload, and Replay runs. Studio matches exact captured SQL text in the
original-versus-Replay comparison and labels stress-mode results as a
transformed workload. Diagnostics add `SET STATISTICS TIME/IO` overhead, so
disable them for maximum-throughput measurements.

Start conservatively when the user has not supplied a load level: one
connection and one iteration. Before running, confirm the exact target,
database, SQL write behavior, connection count, iteration count, and estimated
executions. Studio validates the configured connection before it starts every
workload and remains on Configure when that validation fails. Use only a
dedicated test system for stress or load testing.

## Select telemetry and statistics

**Maximum runtime (optional)** accepts 1-86400 seconds for Query, SQL file,
and Workload runs with either engine; blank disables it and Replay rejects it.
It forwards `-maxruntime`, requesting cancellation rather than guaranteeing
an exact exit time. Live progress shows a stopwatch countdown after engine
telemetry starts and "Stopping..." at zero. Login, rollback, and cleanup can
take longer. Structured results distinguish deadline completion from errors.

- **Live progress** streams aggregate progress and supports the Monitor view.
- **Final results** minimizes monitoring overhead and maps canonical JSON when
  the run finishes.
- **Console output** displays bounded result rows and raw engine output.
- **Runtime query statistics** uses engine-reported query statistics where
  supported.
- **Query Store** takes read-only before/after snapshots and can include work
  from other sessions; use a quiet test database for meaningful deltas.

Use the interface's capability notes as authoritative for the selected engine.

## Run, monitor, and stop

1. Review the command preview. Private staged paths are expected.
2. Select **Run** only after confirming the target and load.
3. Use Monitor for progress, throughput, connection state, sanitized logs, and
   live per-query statistics when Live progress uses runtime statistics.
4. Use **Stop run** to cancel. Closing the browser tab does not stop the child
   workload.
5. Use **View results** after completion.

Studio logs are session-only and sanitized, but SQL errors can still reveal
object names or query text. Review them before sharing.

## Results and comparisons

Results include canonical engine metrics when structured telemetry is used.
Export JSON when the result needs to be retained outside the current session.

Compare session runs or imported result files only when they are successful,
compatible final results. Keep the target, database, engine, workload, authentication mode,
connection count, iterations, telemetry, and statistics settings equivalent.
For an explicitly configured **Live A/B** pair, use **Compare results** after
both sources finish successfully. This opens Compare with both sources selected,
labels intentional target/authentication differences, and keeps overall
throughput based on total runtime including setup. Ordinary independently
selected runs still require equivalent targets and settings. Export/import the
whole comparison to preserve the Live A/B context. **Present comparison** in
Compare provides the same distraction-free view for live-pair and saved results.
Live A/B separates setup from monitoring: configure the shared workload and
both source connections, then select **Run** below the compact setup panels.
Studio switches to the side-by-side live charts. After completion or stopping,
**Edit configuration** returns to the retained inputs for another run;
passwords and tokens must be reentered. **View comparison** returns to the
retained charts without running again.
Open **Statistics: None · execution options** in Live A/B setup to choose
Runtime messages or Query Store, plus shared execution settings. Each source's
**Connection options** independently sets login timeout, retries, application
name, certificate hostname, read-only intent, and multi-subnet failover.
Runtime diagnostics add overhead and appear
under **Per-query statistics** on each source card for both engines. Query Store
requires read-write Query Store and performance-state permission on each target;
its aggregate deltas appear after completion, can include other sessions, and
can include both sources when they share a database. Apply the same diagnostics
to both sides. Pooling requires reconnect; sqlpysim reserves its application
name and ignores prepared statements. Live telemetry and suppressed result rows
remain fixed for A/B. Compare retains query details; export the whole comparison
to preserve Query Store deltas, which are not part of canonical engine JSON.
Use **Export JSON** and Compare's **Import JSON** buttons to compare results
across Studio sessions.
Treat differences in driver and client overhead as part of an intentional
sqlsim-versus-sqlpysim experiment, not as interchangeable measurements.

## Save and load configurations

Studio configuration files may include server names, database names, query
text, SQL scripts, workload scripts, and replay XML in plain text. They never
include passwords, tokens, or client secrets.

Review a configuration from another person before loading or running it.
For the versioned format and limits, see `../../../sqlsimstudio/CONFIGURATION.md`
relative to this skill in a source checkout or Windows x64 bundle, or
`../../../CONFIGURATION.md` in an Ubuntu/Windows ARM64 standalone package.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Browser does not open | Confirm Studio is still running; relaunch from the package directory |
| Bootstrap link fails | It is single-use; stop and relaunch Studio |
| Engine missing | Keep the package layout intact: Windows x64 bundle uses `sqlsim/x64/sqlsim.exe`; standalone Ubuntu uses `sqlsim/sqlsim`; standalone Windows ARM64 uses `sqlsim\sqlsim.exe`. Python source is `sqlpysim/sqlpysim.py` |
| sqlpysim unavailable | Create `.venv` at the Windows x64 bundle root or standalone Ubuntu/Windows ARM64 root, install `sqlpysim/requirements.txt`, and refresh Studio. Use native ARM64 Python 3.11+ on Windows ARM64, Python 3.10+ on Ubuntu, or set `SQLSIM_STUDIO_PYTHON_PATH` explicitly. On macOS Homebrew, check the supplied `libexec/python` launcher; do not create a replacement venv |
| ODBC or TLS failure | Verify the packaged engine prerequisites, ODBC Driver 18, encryption, and certificate settings |
| Authentication failure | Reacquire an expired token and verify the selected mode is supported on this platform |
| Query Store unavailable | Verify it is read-write and the identity has the required performance-state permission |
| Run continues after tab closes | Reopen Studio through a fresh launch or use the packaged cleanup guidance |
| Comparison is disabled | Complete or import two successful, compatible final results |

The authoritative user manual is `sqlsimstudio/sqlsimstudio.md` in the Windows
x64 bundle or `sqlsimstudio.md` at the standalone archive root; Homebrew users
should follow the formula's packaged documentation. Do not work
around an explicit validation or capability error by changing hidden files or
calling the local API directly.

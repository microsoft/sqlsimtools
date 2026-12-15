# Driver Compatibility Policy

This document defines supported and tested client-driver versions for tools in this repository.

## Purpose

- Keep driver compatibility expectations explicit.
- Avoid silent drift between release validation and user environments.
- Provide a repeatable cadence for revalidation.

## Current Baseline

This table records the **validated driver selections for the unreleased 1.1.0
branch**, updated 2026-12-08. The machine-readable tracked versions are in
[`.github/driver-versions.json`](.github/driver-versions.json); the release
workflow writes them into every draft GitHub Release. Promoting this baseline
does not pass final RC or human acceptance gates. Published 1.0.0 assets remain
unchanged: they use mssql-python 1.15.0 and Studio SqlClient 7.1.0.

| Tool | Driver | Tracked version | Source |
| --- | --- | --- | --- |
| `sqlsim` Windows | Microsoft ODBC Driver 18 for SQL Server | 18.7.1.1 | Installed on the host |
| `sqlsim` Ubuntu | Microsoft ODBC Driver 18 for SQL Server, unixODBC 2.3.14 | 18.7.1.1 | Installed on the host |
| `sqlpysim` | `mssql-python` | 1.19.0 | `sqlpysim/requirements.txt`; bundles its own ODBC Driver 18 build |
| sqlsim Studio | `Microsoft.Data.SqlClient` | 7.1.2 | Compiled into Studio; used only for Query Store collection |

### Minimum supported versions for 1.1.0

| Component | Minimum / distribution requirement | Tested 1.1.0 candidate |
| --- | --- | --- |
| Native sqlsim | ODBC Driver **18.0**, the existing compatibility floor within the 18.x family | **18.7.1.1** |
| sqlpysim | **mssql-python 1.19.0** for the complete feature set, including whole-run cancellation | **1.19.0**, pinned in `requirements.txt` and `setup.py` |
| Studio Query Store collection | **Microsoft.Data.SqlClient 7.1.2**, bundled into Studio | **7.1.2**; users do not install or select this dependency |

**Minimum compatibility is not full validation.** ODBC 18.0 is the documented
native floor, not a claim that every 18.x build was retested. Recommend
18.7.1.1 when a user wants the tested version. Driver availability on the
selected OS and feature-specific authentication/encryption requirements still
apply. ODBC 17 is not supported; sqlsim requests the Driver 18 name.

For sqlpysim 1.1.0, older drivers are not supported for the complete tool:
`-maxruntime` requires the public `Cursor.cancel()` API introduced in 1.19.0.
Use the exact requirements shipped with the release. Newer 1.x versions are
best-effort until validated, not an instruction to unpin the package.
The host ODBC minimum does not select sqlpysim's bundled ODBC components.

### 1.1.0 candidate versions

The `1.1.0` branch pins these validated selections for the
[1.1.0 release plan](RELEASE-PLAN-1.1.0.md). The machine-readable baseline and
Current Baseline table now match them. The release workflow reads the Studio
`Microsoft.Data.SqlClient` version directly from
`sqlsimstudio/server/SqlsimStudio.csproj`. Final stamped-candidate validation
and packaged-dependency inspection remain required before tagging 1.1.0.

| Tool | Driver | Candidate | Recorded validation before final RC |
| --- | --- | --- | --- |
| `sqlsim` Windows and Ubuntu | Microsoft ODBC Driver 18 for SQL Server | 18.7.1.1, unchanged | Windows x64 SQL Server 2025 validation passed with scale exclusions on the shared machine. Ubuntu x64 full suite passed 210/210, including scale tests, on the dedicated Azure fixture. Windows ARM64 Azure SQL SQL-auth/Redirect full suite passed 243 checks with scale exclusions. Local native Entra full coverage remains incomplete; the transport investigation is deferred in #52. |
| `sqlpysim` | `mssql-python` | 1.19.0 (`Cursor.cancel()` / #49) | Published Windows x64 wheel: SQL Server 2025 smoke 53/53, full 94/94, unit 31/31, plus focused cancellation checks. Ubuntu x64: smoke 53, full 93 with one Kerberos skip, unit 31. Windows ARM64 Azure SQL SQL-auth and local Windows x64 Azure SQL Entra each passed smoke 52 and full 91 with secret-transport/local-auth skips. See the release plan for exact targets, commits, exclusions, and evidence. |
| sqlsim Studio | `Microsoft.Data.SqlClient` | 7.1.2 | Build, startup smoke, offline suite (75 passed; 4 live-only tests skipped), and live full suite (91/91) passed on Windows x64. The live smoke captured a Query Store before/after delta on AdventureWorks. The transitive NuGet audit reported no vulnerable packages. Restore resolves `System.Security.Cryptography.Pkcs` 9.0.21; the self-contained executable actually bundles 10.0.15 from the ASP.NET runtime pack. Both versions patch GHSA-846f-f764-76mx and GHSA-2fmv-rv2c-59x7. Embedded assembly hashes and versions were verified; see the release plan for artifact identities. |

These are development-candidate results, not blanket platform/authentication
coverage or final-RC sign-off. macOS becomes Public Preview via Homebrew in
1.1.0; human Mac/browser acceptance remains unverified. Local Entra is
the chosen sign-off path; hosted Entra/OIDC repair and #52 are deferred, without
marking the incomplete native suite passed.

The [installed macOS ARM64 Homebrew live run](https://github.com/microsoft/sqlsimtools/actions/runs/48006888048)
passed all native/Python/Studio smoke and full groups on source `cc1c87d`
against dedicated Azure SQL with SQL authentication. Python full passed 91
with three capability skips; Studio full passed 110 with no failures.
Native full passed 201 with nine documented exclusions. Human Mac acceptance
remains separate. Automatic transitive NuGet audit enforcement is tracked in
[#54](https://github.com/microsoft/sqlsimtools/issues/54); the recorded clean
candidate audit does not imply that enforcement is implemented.

### sqlsim (C++ / ODBC)

- Preferred driver family: Microsoft ODBC Driver 18 for SQL Server (`msodbcsql18`).
- Windows tracked version: 18.7.1.1. The 1.0.0 live Windows integrated-auth validation on 2026-10-13 ran ODBC Driver 18.7.1.1 against SQL Server 17.0.4085.5: sqlsim smoke 48/48, full suite 255/255, replay 24/24, examples 39/39, and the sqlsim Studio smoke test. The earlier 2026-10-12 run on 18.6.1.1 also passed.
- Ubuntu validation version: 18.7.1.1 with unixODBC 2.3.14.
- Supported floor: ODBC Driver 18.0; sqlsim names `ODBC Driver 18 for SQL Server` explicitly.
- Recommended for release validation and customer guidance: latest available 18.x.
- Supported Linux platforms: Ubuntu 24.04 and 26.04 LTS x64 with ODBC Driver 18.
- Ubuntu 26.04 build and offline smoke validation passed on 2026-09-17.

### sqlpysim (Python / mssql-python)

- Driver package: `mssql-python`.
- Latest package observed at update time: 1.19.0 (PyPI, queried 2026-11-30).
- Last released dependency pin: `mssql-python==1.15.0` (1.0.0). The `1.1.0` branch pins the 1.19.0 candidate in `sqlpysim/requirements.txt` and `sqlpysim/setup.py`; its cancellation API is required for `-maxruntime`. Historical local validation of 1.18.0 does not carry forward to this candidate.
- For 1.1.0, the minimum complete-feature version and pinned candidate are
  1.19.0. Freeze the reviewed driver for the RC; a later non-security release
  does not automatically restart validation.
- Public Preview platforms match sqlsim: Windows x64 and ARM64, Ubuntu 24.04 and 26.04 LTS x64, and (from 1.1.0) macOS 15+ ARM64 via Homebrew. Windows ARM64 requires Python 3.11 or later; the macOS formula supplies Python 3.11, pinned wheels, and OpenSSL. Linux ARM64 and musl wheels remain untested and unsupported.
- Windows integrated-auth validation on SQL Server 17.0.4085.5 passed on 2026-10-12: full suite 92/92 with `mssql-python` 1.15.0.
- `mssql-python` loads the ODBC Driver 18 build bundled in its wheel, not the driver installed on the host. Updating the host ODBC driver does not change `sqlpysim`; a newer `mssql-python` release does.
- Linux offline validation passed on 2026-09-23 on Ubuntu x86_64 with Python 3.12.3: `mssql-python` 1.15.0 and `defusedxml` 0.7.1 installed from PyPI wheels, offline unit tests 4/4, and CLI startup checks succeeded.
- Linux live validation passed on 2026-09-23 from an Ubuntu x86_64 client (Python 3.12.3) against SQL Server 2025 running in a container: SQL auth connect and query, `-querystats` across 3 iterations (35 logical reads, 3 executions, 0 failures), a 4-thread x 5-iteration workload, prepared statements, and `-N m -C` encryption.
- Linux `-E` uses Kerberos and requires a domain-joined host with a valid credential cache from `kinit`. It is untested and unsupported; use `-U/-P` or `-T` on Linux.

### sqlsim Studio

- Studio runs workloads through the `sqlsim` and `sqlpysim` engines above, so their driver policy applies to workload execution.
- Studio uses `Microsoft.Data.SqlClient` only to collect Query Store statistics: 7.1.0 in 1.0.0, and the 7.1.2 candidate on the `1.1.0` branch. It is compiled into the self-contained Studio executable; users do not install it.
- The Windows x64 Studio full GUI suite passed 91/91 on 2026-10-12 against SQL Server 17.0.4085.5.
- `Microsoft.Data.SqlClient` updates are taken by rebuilding Studio and rerunning its full suite; they ship only in a new Studio release.

## Newer Driver Versions

sqlsimtools targets driver families, not specific builds. `sqlsim` requests
`ODBC Driver 18 for SQL Server` by name and supports the 18.x family at or
above the 18.0 compatibility floor, subject to OS and feature requirements.
`sqlpysim` 1.1.0 requires at least `mssql-python` 1.19.0 for its full feature
set; newer 1.x versions are best-effort until validated. The 1.0.0 dependency
remains its historical 1.15.0 pin.

Newer releases within those families and above the tool version's minimum are
expected to work on a best-effort basis. Candidate test results are recorded
above; only the corresponding published release baseline represents completed
release qualification. A version outside that evidence has not been validated
here. Report a regression as a GitHub issue and include the exact driver version.

A new major driver version, such as a future ODBC Driver 19 or `mssql-python`
2.x, is unsupported until it is validated and recorded here.

Because these tools measure performance, the client driver is part of the
measurement environment. `sqlsim` records `odbc_driver_version` in its JSON
output and `sqlpysim` reports the `mssql-python` version it loaded. Pin your
driver version for any comparison you intend to keep. sqlsim Studio Compare and
`comparison-report.ps1` show a driver difference as an informational
difference: they still compare the runs, but a driver change can explain part
of any performance change and should be held constant when it is not what you
are testing.

## Validation Matrix for Releases

Before tagging a release:

1. Validate `sqlsim` with ODBC Driver 18 latest GA against:
   - SQL Server 2025
   - Azure SQL Database
   - Windows x64 and Ubuntu x64
   - Windows auth modes: `-E`, interactive `-A`, `-T`, `-U/-P`
   - Ubuntu auth modes: Kerberos `-E`, `ActiveDirectoryIntegrated`, `ActiveDirectoryMsi` where available, `ActiveDirectoryServicePrincipal`, `-T`, and `-U/-P`
   - Confirm bare `-A` / `ActiveDirectoryInteractive` is rejected on Ubuntu because the ODBC driver supports it only on Windows
2. Validate `sqlpysim` with the frozen `mssql-python` 1.19.0 candidate against:
   - SQL Server 2025
   - Azure SQL Database
   - Windows x64 and Ubuntu x64
   - Windows auth modes: `-E`, `-A`, `-T`, `-U/-P`
   - Ubuntu auth modes: `-T` and `-U/-P`. Linux `-E` requires a domain-joined Kerberos host and is outside the supported matrix.
   - Confirm `-querystats` reports non-zero logical reads and consistent totals on each platform

## Automated Update Monitoring

The `Driver update monitor` workflow runs every Monday and can also be dispatched manually.

1. `release/check-driver-updates.ps1` compares `.github/driver-versions.json` with:
   - Windows ODBC Driver 18 from winget.
   - Ubuntu ODBC Driver 18 from `packages.microsoft.com`.
   - macOS ODBC Driver 18 from Microsoft's Homebrew formula.
   - `mssql-python` from PyPI JSON metadata.
2. Only drivers with changed versions run their platform-specific offline smoke job.
3. The workflow opens or updates one issue with detected versions and smoke results, assigned to a maintainer for notification.
4. A human reviews release notes and runs the live authentication/performance matrix before updating tracked versions.
5. Record any failures or regressions on that issue until they are resolved.

Manual validation of the workflow can set `force_smoke: true` to run every smoke job without filing an issue when upstream versions still match the tracked versions.

## Update Cadence

- Revalidate when a new Microsoft ODBC Driver GA is published.
- Revalidate when `mssql-python` publishes a new minor release.
- At minimum, run a monthly review of available driver updates.

## CI Scope

Current CI workflows perform offline sanity checks only because hosted runners do not provide live SQL targets.

- `sqlsim CI`: Windows and Ubuntu x64 builds + offline smoke + PowerShell linting.
- `sqlpysim CI`: dependency install, dependency and source security audit, offline unit tests, and offline smoke (`-h` / `--version`) on Windows and Ubuntu x64.

Live connection/authentication regression tests remain a manual pre-release gate.

## Release Notes Requirement

Every release calls out the validated driver versions. The release workflow
generates a **Validated client drivers** section in the draft GitHub Release
from `.github/driver-versions.json` and the Studio project file:

- `sqlsim`: ODBC Driver 18 version for Windows and Ubuntu.
- `sqlpysim`: `mssql-python` version.
- sqlsim Studio: `Microsoft.Data.SqlClient` version.

Update `.github/driver-versions.json` only after the live validation above
passes, so the release body never claims an untested version.

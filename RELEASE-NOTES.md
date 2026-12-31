# Release Notes

Release changes, known issues, and behavioral limitations.

This is the canonical record for issues that affect released versions,
including issues under investigation for possible future releases. An issue
remains documented here until it no longer applies to a supported release.
Investigation does not commit the project to a fix or release date.

[BACKLOG.md](BACKLOG.md) tracks planned project work and points here for
release issues rather than duplicating their descriptions.

## Upcoming 1.2.0

- [#89](https://github.com/microsoft/sqlsimtools/issues/89): Both tools
  support literal semicolons and braces in `-U` and `-P` credentials,
  including passwords read with `-P -`. This prevents sqlpysim from
  interpreting credential fragments as connection settings or exposing
  them in connection-string parsing errors. Native sqlsim previously
  rejected these characters.

- [#80](https://github.com/microsoft/sqlsimtools/issues/80): sqlsim and
  sqlpysim now support `-loginretry <count>` for up to three extra attempts
  after a transient login failure, with delays of 1, 2, and 4 seconds.
  The default is `0`. It does not retry credential or certificate
  failures, rerun queries, or change idle connection recovery.

- [#79](https://github.com/microsoft/sqlsimtools/issues/79): sqlsim and
  sqlpysim now use their driver defaults when neither `-N` nor `-C` is
  specified. With the supported drivers, this means mandatory encryption
  and server-certificate validation. For local test servers with an
  untrusted certificate, install a trusted certificate or explicitly use
  `-C`. Explicit TLS flags and raw `-c` connection strings are unchanged.

- [#65](https://github.com/microsoft/sqlsimtools/issues/65): `-retry` and
  `-retrydelay` now configure driver-managed idle connection recovery in
  both tools. `-retry 0` disables that recovery. **Behavior change:**
  these flags no longer make sqlpysim retry failed logins; use `-loginretry`
  to opt in to initial connection retries.
  With `-c`, configure recovery using `ConnectRetryCount` and
  `ConnectRetryInterval` in the connection string. JSON includes
  `retry_count` and `retry_delay` only for explicitly supplied flags.

- [#64](https://github.com/microsoft/sqlsimtools/issues/64): sqlsim now keeps
  the `-T` access-token buffer alive for the lifetime of the ODBC connection,
  preventing a crash if the driver needs the token during idle connection
  recovery.

## What's new in 1.1.0

Changes below are relative to `v1.0.0`. See the
[installation guide](INSTALL.md) for release packages and setup instructions.

### Driver updates

- **sqlpysim: `mssql-python` 1.15.0 to 1.19.0.** The new pinned driver provides
  the public `Cursor.cancel()` API used by whole-run cancellation. Version
  1.19.0 is required for the complete 1.1.0 feature set.
- **Studio: `Microsoft.Data.SqlClient` 7.1.0 to 7.1.2.** The bundled Query Store
  driver update resolves the dependency advisories described under Fixes.
  Users do not install this dependency separately.
- **Native sqlsim: ODBC 18.7.1.1 remains the tested version.** There is no new
  native ODBC requirement: the documented compatibility floor stays at 18.0
  within the 18.x family. Minimum compatibility and fully tested versions
  remain distinct.

### New features

#### Whole-run cancellation for both engines

- **sqlsim and sqlpysim:** [#49](https://github.com/microsoft/sqlsimtools/issues/49)
  adds opt-in `-maxruntime <seconds>`, accepting 1-86400 seconds, for query,
  SQL-file, mixed-workload, and connection-test runs. The timer includes
  connection/ramp-up time and requests cancellation of active statements.
  Existing graceful JSON `duration_seconds` and per-query `-t` are unchanged.
- Opted-in final JSON and completed stream events report `stop_reason` and
  `cancelled_executions`. Deadline completion exits 0 unless another error
  occurs; inspect success, errors, and cancellations rather than treating an
  exit code as proof of completed work. Login, rollback, and cleanup can exceed
  the requested limit. Native replay rejects the option.
- **Studio:** configure the same deadline for either engine, retain it in saved
  configurations, and watch a live stopwatch countdown. At zero the UI shows
  that stopping/cleanup is pending. Result and comparison handling distinguish
  deadline-limited work from normal completion. HTML reports display the limit
  and reject otherwise incompatible limits in comparisons.

#### Larger native replay captures

Replay is supported only by native **sqlsim**, not **sqlpysim**. Larger
captures and `-replaymemory` are available through the sqlsim CLI; Studio uses
sqlsim for Replay but retains its separate upload limits below.

- **sqlsim:** [#51](https://github.com/microsoft/sqlsimtools/issues/51) removes
  the old native replay input caps of 100 MiB and 100,000 events. XML is
  validated incrementally before execution; smaller captures stay in RAM and
  larger captures spill to private temporary files, with bounded caching and
  external sorting for stress replay.
- New `-replaymemory <MiB>` sets the retained-data/cache budget: 16-65536 MiB,
  default 256. It is not a total-process RAM cap; connections, parser buffers,
  distinct-query aggregates, and other state need additional memory.
  Disk-backed preparation and cache misses can affect performance.
- Fast replay retains session ordering and prepared-handle lifecycles; stress
  ties preserve input order. This extends the documented v1.0.0 capacity rather
  than correcting its documented limits. **Studio's separate upload limits
  remain 100 MB and 100,000 replay events.**

#### Studio Live A/B and connection history

- **Live A/B:** run one shared Query, SQL file, inline mixed workload, or native
  Replay against two independently configured sources. One shared engine
  applies to both sides; this is not a native-versus-Python pair.
- Configure each source's target, authentication, encryption, login/retry
  settings, and other connection options independently. Both sources are
  validated before launch. Shared execution options and either Runtime messages
  or Query Store diagnostics apply equally to both sides.
- Watch side-by-side throughput charts, execution/error counts, per-query
  diagnostics, and provisional B-versus-A differences. Overall throughput
  includes setup time. Stop one source or both; retain finished charts and
  return to setup without rerunning. Reenter secrets for another run.
- Open successful pairs directly in the existing **Compare** view, including
  its presentation view. Export the whole comparison to preserve intentional
  source differences and Query Store deltas. A source's canonical engine JSON
  alone does not retain this Studio-specific context. Failed, stopped, or
  deadline-cancelled pairs do not receive a performance verdict.
- **Recent connections:** editable Server and Database dropdowns remember up
  to 50 successfully connected server/database pairs across Studio sessions,
  shared by Configure and Live A/B. Database suggestions follow the server.
  App Settings can clear history without changing the theme or entered values.
  History contains no credentials or SQL.
- Compact setup panels, upload cards, responsive Run controls, coordinated
  chart scales, and light/dark theme refinements improve side-by-side demos.
  Simultaneous launch is not statement synchronization or proof of causality.
  See the [Studio manual](sqlsimstudio/sqlsimstudio.md#live-ab) for limits.

#### Shared examples and hands-on tutorials

- Canonical reusable inputs now live under root
  [examples/sql](examples/sql/), [examples/workload](examples/workload/), and
  [examples/replay](examples/replay/). Tool-specific PowerShell runners remain
  in each tool's own examples folder. Publishers, combined bundles, Studio
  input discovery, and documentation use the shared layout.
- New [learning paths](tutorials/README.md) cover setup/authentication,
  execution-count calculations, workload design, repeated measurements,
  diagnostics, streaming, cancellation, replay, and controlled comparisons.
  The Studio guide includes seven real screenshots and an offline Compare lab
  using shipped historical result files.
- The Studio workload converter can explicitly resolve SQL files against the
  CLI working directory with `-WorkingDirectory`, preserving all groups when
  converting shared file-backed workloads to inline Studio inputs.

### Fixes

- **Native prepared RPC replay -- [#53](https://github.com/microsoft/sqlsimtools/issues/53):**
  resolve inline captured handles per session, retain prepare/execute/unprepare
  lifecycles and reset boundaries, and normalize prepared SQL before stress
  flattening. Bind captured inputs without rewriting variable names inside
  SQL strings/comments or rounding decimal literals through `double`.
  Unresolved/unsupported captures fail preparation explicitly instead of
  sending stale server handles. Finalize event/query-statistics outcomes after
  result consumption, so late errors are not also counted as successful.
  Deterministic fixtures cover these paths. A real SQL Server 2025 XEvent test
  also captures all four prepared RPC types, including inline handle wrappers,
  and replays the original payloads in both modes. Restore timestamp order
  before handle resolution: XEvent file buffers can place executions after
  their later unprepare, or before their earlier preparation. Equal timestamps
  retain XML input order; large captures use bounded external sorting.
  Direct `sp_executesql` RPCs share the same declaration-preserving normalization,
  fixing arbitrary parameter names, repeated references, and named assignments.
  Database-backed reporter captures also expose invalid temporal text in the
  original XEL statement rendering. Prepared RPCs with captured `data_stream`
  now recover exact `datetime2(0..7)` values, including NULL, from supported
  trace records, with strict framing/scale validation. No display fractions
  are silently truncated; text-only captures retain their existing behavior.
  The reporter's 2026-12-09 SQL Server 2025 retest completed all 7,372
  expected replay events with zero errors or aborts. This confirms the
  reported replay result, not an independent database-effect comparison.
- **Native file paths -- [#34](https://github.com/microsoft/sqlsimtools/issues/34):**
  remove arbitrary application input/replay path-length caps and report the
  operating system's file-open reason. Windows long paths still depend on OS,
  filesystem, and process support; this is not a promise of unlimited paths.
- **Concurrent native output -- [#33](https://github.com/microsoft/sqlsimtools/issues/33):**
  build messages privately and serialize stdout/stderr writes to prevent
  interleaved messages, shared formatting-state leakage, and repeated SPID
  timestamps. Preserve existing text layout, numeric precision, and JSON
  schemas for this fix.
- **Final query-statistics snapshots -- #33:** both engines stop and join the
  periodic writer before publishing `complete`, preventing an older in-flight
  snapshot from replacing the final statistics. Python also waits for periodic
  writes that exceed the former five-second shutdown wait. Output correctness
  may add client overhead; no fixed performance percentage is claimed.
- **Native replay spill I/O:** retain buffered sequential record writes instead
  of seeking and flushing before every append. Reads and event promotions still
  reposition safely before later appends; disk-backed replay is not promised
  to match in-memory speed.
- **Studio Live A/B rendering:** retain unchanged per-query statistics rows
  instead of rebuilding them on every poll, including a finished source while
  its peer runs. Changed statistics, status notes, and new runs still refresh.
- **Native worker startup:** fix lost wakeups at the connection-completion
  barrier in ordinary and replay workloads. Failed connections and
  stop/exception paths release waiting workers rather than leaving startup
  blocked. This does not fix the separate long-lived Azure SQL connection
  problem in #52.
- **Studio dependency advisories -- [#40](https://github.com/microsoft/sqlsimtools/issues/40):**
  update Microsoft.Data.SqlClient from 7.1.0 to 7.1.2 and resolve patched
  cryptography dependencies for GHSA-846f-f764-76mx and GHSA-2fmv-rv2c-59x7.
  The validated candidate passed its NuGet audit; final packaged dependency
  verification remains an RC check.
- **Live test targeting:** native and Python connection, certificate, and
  performance checks honor the selected server/database instead of silently
  probing localhost, Windows authentication, or an inappropriate Azure database.
  Local-only authentication cases are guarded; SQL/token secrets stay on stdin.
- **Test failure diagnostics:** retain complete failed-command output in native
  full suites. Explicit native retry count/delay can be forwarded through live
  validation without changing default retry behavior or scale thresholds.
- **Validation orchestration:** add bounded recovery for delayed GitHub
  run/artifact visibility, honor immutable GitHub OIDC subject claims, and
  verify Azure SQL SKU/routing/readiness and owned-resource teardown. These
  fixes do not bypass tenant authentication or network policy.

### Driver requirements and SQL Server validation

| Component | 1.1.0 requirement | Tested candidate |
| --- | --- | --- |
| Native sqlsim | ODBC Driver **18.0** compatibility floor; use the 18.x family | **18.7.1.1** |
| sqlpysim | **mssql-python 1.19.0** for the complete feature set, including `Cursor.cancel()` | **1.19.0**, pinned in requirements and package metadata |
| Studio Query Store collection | **Microsoft.Data.SqlClient 7.1.2**, bundled with Studio; not a separate user install | **7.1.2** |

The native compatibility floor is not a claim that every ODBC 18.x version has
been fully tested. Prefer the tested version; ODBC 17 and a future major driver
are not substitutes. sqlpysim uses its wheel's bundled ODBC components, not the
host-installed native driver. Older Python drivers are not supported for the
complete 1.1.0 feature set. See
[Driver Compatibility](DRIVER-COMPATIBILITY.md) for versioned baselines,
platform/authentication evidence, and remaining candidate checks.

For 1.1.0, **SQL Server 2025 is the fully tested and validated on-premises
target**. Earlier versions are expected to work but are not fully tested and
verified; [report problems as issues](https://github.com/microsoft/sqlsimtools/issues/new/choose).
Azure SQL Database remains validated. Azure SQL Managed Instance and SQL
database in Microsoft Fabric remain targets; this change does not add blanket
validation claims for every service, edition, feature, or authentication mode.

### macOS ARM64 via Homebrew

- Starting with 1.1.0, **sqlsim, sqlpysim, and sqlsim Studio are Public Preview
  on Apple Silicon with macOS 15 or later**, installed together using the
  versioned Homebrew bottle. Intel Macs are not supported.
- The release workflow builds macOS packages from the same commit as the other
  release assets, then validates a fresh-runner bottle installation, both CLI
  entry points, Python/OpenSSL loading, Studio startup, offline suites, and
  uninstall/reinstall before allowing the draft release.
- The formula records the version, exact source commit, and SHA-256 checksums.
  Homebrew supplies the isolated Python 3.11 environment and OpenSSL; users
  separately install Microsoft's ODBC Driver 18 and accept its license.
  See [installation and upgrades](INSTALL.md#install-on-macos-arm64-homebrew).
- Studio uses macOS system ICU; culture-sensitive comparisons can differ.

### Packaging, preview platforms, and maintainer tooling

- **Studio on Ubuntu 24.04/26.04 LTS x64 and Windows ARM64 becomes Public
  Preview in 1.1.0.** The standalone public release archives are
  `sqlsimstudio-<version>-linux-x64.tar.gz` and
  `sqlsimstudio-<version>-win-arm64.zip`. Each includes the matching native
  sqlsim engine, Python source/requirements, manuals, examples, and a
  commit-linked `BUILD-INFO.json`; .NET is self-contained.
- The release workflow validates extracted public packages on native Windows
  ARM64 and Ubuntu 24.04/26.04, using the same unchanged Linux archive on both.
  Engine help/version, native Python driver imports, Studio startup, and the
  offline suite must pass before draft creation. Python remains optional for
  normal use; Windows ARM64 requires native Python 3.11+ when enabled.
- See
  [installation and upgrade instructions](INSTALL.md#install-studio-on-ubuntu-x64).
- Maintain macOS ARM64 validation kits for all three tools and
  Studio validation kits for Ubuntu x64 and Windows ARM64, with canonical
  offline tests, structured reports, and explicit consent for live/load tests.
  The kits alone do not promote platforms; the explicit 1.1.0 promotion
  decisions above do. Legacy internal workflow/artifact names may retain
  `private-preview`; they are not access restrictions or current support labels.
- Publish only versioned public release assets rather than additional
  unversioned aliases.
- Add maintainer-dispatched live validation, native Windows ARM64 execution
  checks, and authorized disposable Azure SQL fixtures with verified teardown.
  Controls distinguish SQL-auth, local Entra, routing, and runner-policy
  evidence instead of treating offline builds as live validation.
- Add the project-statistics helper and maintainer skill for GitHub downloads
  and repository traffic; this is not product usage telemetry. Refresh GitHub
  Actions dependencies, preview-request forms, and website/demo/download links.

### Compatibility and known gaps

- Existing CLI options and SQL/workload input formats remain compatible.
  **Example file locations changed:** update your own commands and JSON file
  references if they use removed per-tool SQL/workload/replay copies. Relative
  CLI `file` references still resolve against the process working directory,
  not the JSON file's directory.
- Native long-running local Windows x64 Azure SQL Entra connections can fail
  with `08S01`; investigation is deferred in
  [#52](https://github.com/microsoft/sqlsimtools/issues/52). Local Python Entra
  suites and focused native token/cancellation checks passed, but native full
  Entra coverage is incomplete. Do not interpret the deferral as a passing suite.
- Hosted GitHub Entra/OIDC automation remains deferred; local Entra validation
  is the chosen release sign-off path.
- Replay still does not reproduce timestamp pacing, cross-session scheduling,
  transactions, or session state. Studio still accepts at most one captured
  database. Existing Python CLI/metrics differences and preview-platform
  limitations below remain unless explicitly changed above.
- TPC-inspired benchmarks, bulk-load simulation, and vector-search simulation
  are future work, **not 1.1.0 features**.

## Preview status and platform availability

Public Preview builds are published for general evaluation. Private Preview
builds are shared only with invited customers and testers helping validate
platform support; they are not supported public release assets. To ask for
access, open a [Private Preview request](https://github.com/microsoft/sqlsimtools/issues/new?template=private-preview.yml). Access is granted to your
GitHub account.

| Tool | Platform | Status |
| --- | --- | --- |
| `sqlsim` | Windows x64 | Public Preview |
| `sqlsim` | Windows ARM64 | Public Preview |
| `sqlsim` | Ubuntu 24.04/26.04 LTS x64 | Public Preview |
| `sqlsim` | macOS 15+ ARM64 | Public Preview starting with 1.1.0, via Homebrew |
| `sqlpysim` | Windows x64 and ARM64 | Public Preview; Windows ARM64 requires Python 3.11 or later |
| `sqlpysim` | Ubuntu 24.04/26.04 LTS x64 | Public Preview |
| `sqlpysim` | macOS 15+ ARM64 | Public Preview starting with 1.1.0, via Homebrew |
| `sqlsim Studio` | Windows x64 | Public Preview, shipped in `sqlsimtools-<version>-win-x64.zip` with the sqlsim x64 and sqlpysim packages |
| `sqlsim Studio` | Ubuntu 24.04/26.04 LTS x64 | Public Preview starting with 1.1.0, standalone archive |
| `sqlsim Studio` | Windows ARM64 | Public Preview starting with 1.1.0, native standalone archive |
| `sqlsim Studio` | macOS 15+ ARM64 | Public Preview starting with 1.1.0, via Homebrew |

## Known issues and limitations

### sqlsim Studio Replay supports one target database

sqlsim Studio v1.0 accepts converted Replay files containing zero or one
distinct captured database. The destination is always the database selected in
Configure. If the trace contains one captured `database_name`, Studio redirects
that context to the selected destination when it stages the private Replay XML.
The converted file does not need a hand-authored target attribute.

Studio rejects captures containing multiple distinct databases during file
preflight. Source-to-target mapping for multi-database Replay is tracked in
[BACKLOG.md](BACKLOG.md) for a future release.

Studio validates target connectivity, not schema or data equivalence. Users are
responsible for synchronizing target schema and data before interpreting
performance comparisons. Server configuration, indexes, statistics, cache
state, concurrency, and Query Store activity can also affect results.

### sqlpysim does not yet have full sqlsim CLI or output compatibility

`sqlpysim` is in **Public Preview**. These compatibility gaps remain and are
tracked for future releases.

`sqlpysim` supports the shared core workflow: connection tests, `-Q` and `-i`
query execution, `-workload` mixed workload groups with per-group threads,
iterations, think time, duration mode and ramp-up, concurrent threads and
iterations, reconnect mode, text, JSON and `-stream-json` live event output,
and `-querystats` aggregates with optional `-querystats-interval` snapshots.
It does not yet implement the entire `sqlsim` command surface or every
low-level client measurement.

The following `sqlsim` options are unavailable in `sqlpysim`:

- `-replay` and `-replayfile` for fast or stress replay of converted XEvent
  traces. Replay is deliberately deferred from the sqlpysim v1.0 Public
  Preview because matching sqlsim requires a substantial session-aware
  scheduling, RPC fidelity, metrics, and testing subsystem. Future support may
  be considered; use `sqlsim` for replay.
- `-F` for overriding the hostname used during certificate validation

Some accepted options also differ in effect:

- `-p` prints a warning and runs unprepared. `mssql-python` prepares only
  executions with bound parameters, while sqlpysim workloads contain complete
  SQL text and expose no parameter-binding source. This cannot reproduce
  sqlsim's prepare/execute mode for raw SQL.
- `-app` is rejected. The driver reserves the application name and always
  reports `MSSQL-Python` to the server, so a requested name can never take
  effect. This is documented driver behavior rather than a `sqlpysim`
  limitation: see
  [Connection strings for mssql-python](https://learn.microsoft.com/sql/connect/python/mssql-python/connection-strings),
  which lists `APP` as reserved and `Application Name` as unrecognized.
  `sqlpysim` refuses the option and reports `MSSQL-Python` as the application
  name, which is what `APP_NAME()` returns, so a session can be found by the
  name shown. Earlier versions accepted `-app` and echoed the requested name
  back in text and JSON while the server saw something else. Use `sqlsim` when
  the application name matters. `sqlsim Studio` disables its Application name
  field for the Python engine for the same reason.
JSON output remains suitable for tool-specific automation but is not an
identical metrics contract. The document uses the same driver, configuration,
warning, and verbose-operation field names as `sqlsim`, while retaining
engine-specific values such as `odbc_driver: "mssql-python"`. Both tools report
query execution time through result consumption and report zero fetch
operations in JSON mode. `sqlpysim` now derives `-querystats` aggregates from
the same `SET STATISTICS TIME/IO` diagnostic path as `sqlsim`.

Use `sqlsim` when any unavailable option, exact validation behavior, prepared
execution, or an identical metrics contract is required. Compatibility work is
tracked in [BACKLOG.md](BACKLOG.md).

`sqlpysim` also spends more client CPU per query than `sqlsim`. In pre-release
measurements against a local server, a trivial `SELECT 1` used about 15 times
the client CPU per execution, and at 50 threads `sqlpysim` reached roughly a
tenth of `sqlsim`'s throughput because Python threads share one interpreter
lock. For light queries the client, not SQL Server, becomes the limit. Use
`sqlpysim` to measure `mssql-python` driver behavior, and `sqlsim` when you
need maximum load or are comparing server-side performance.

### sqlsim Studio ships only controls that work

sqlsim Studio v1.0 omits unimplemented features from the interface rather than
showing them greyed out. A visible button always does something.

All six authentication modes are wired: Windows integrated, Microsoft Entra
token, Microsoft Entra interactive, managed identity, service principal, and SQL
authentication. Studio shows only the credential fields a mode uses and enforces
the same rules the engines do, so an unusable combination is refused before a
process starts.

One option disables itself where the capability genuinely does not exist:

| Option | Unavailable when | Reason |
| --- | --- | --- |
| Microsoft Entra interactive | Studio runs on Linux or macOS | ODBC Driver 18 implements interactive sign-in on Windows only |

For repeated runs against Azure SQL, prefer **Microsoft Entra token**. Each
connection under interactive sign-in can prompt, which does not suit a
high-connection workload:

```powershell
az account get-access-token --resource https://database.windows.net --query accessToken -o tsv
```

Planned for a future preview revision, currently absent from the interface:
copying the Monitor event stream, Run again, opening a completed run's
configuration, and copying, exporting, or clearing the execution log display.
The log itself works; only those actions are missing.

Some controls start disabled and enable themselves when they become meaningful —
Stress connections in stress replay, Connection pooling once Reconnect each
iteration is on, Suppress result rows in console telemetry, Stop run during a
run, and the comparison selectors once a final result exists. Those are
working as intended, not gaps.

**HTML reporting is a two-step flow, not a Studio button.** Studio exports the
canonical results JSON with the verbose fields included, and
`sqlsim/examples/reports/execution-report.ps1` turns that file into an HTML
report. The Compare view likewise exports a comparison bundle that
`sqlsim/examples/reports/comparison-report.ps1` renders as an A/B report. A
single generator serves both the command line and Studio rather than two
implementations that drift apart.

**Studio run history is session-scoped.** It is held in memory and discarded
when Studio exits. To compare across sessions, export each run's JSON and use
**Import JSON** in the Compare view, or pass the two files to
`comparison-report.ps1 -BaselineFile <a> -CandidateFile <b>` for an HTML report.

The three authentication modes are the most consequential. `sqlsim` and
`sqlpysim` support all of them through `-A`; only the Studio wiring is
outstanding. **Use Microsoft Entra token instead**, which is fully implemented
and is the recommended path for Azure SQL Database, Azure SQL Managed Instance,
and SQL database in Microsoft Fabric:

```powershell
az account get-access-token --resource https://database.windows.net --query accessToken -o tsv
```

Some controls start disabled and enable themselves when they become meaningful —
Stress connections in stress replay, Connection pooling once Reconnect each
iteration is on, Suppress result rows in console telemetry, Stop run during a
run, and the comparison selectors once a final result exists. Those are
working as intended, not gaps.

Studio run history is held in memory for the current session only. It is
discarded when Studio exits; use **Export JSON** and **Import JSON** to compare
results across sessions.

### Microsoft Entra interactive authentication is Windows-only

`-A` (and `-A ActiveDirectoryInteractive`) works on Windows only. Both `sqlsim`
and `sqlpysim` reject it on Linux and macOS during argument validation:

```text
ActiveDirectoryInteractive is not supported by ODBC Driver 18 on Linux.
```

The cause is Microsoft ODBC Driver 18, which implements interactive Entra sign-in
only on Windows. Rejecting early is deliberate and avoids a hang on headless
hosts.

**Use instead on Linux and macOS:**

- `-T <token>` — an access token, for example from
  `az account get-access-token --resource https://database.windows.net --query accessToken -o tsv`
- `-A ActiveDirectoryMsi` — a managed identity

### Certificate validation is off unless you ask for it

This section describes 1.1.0 and earlier; see the 1.2.0 entry above for the
updated CLI defaults.

`sqlsim` follows the same negotiation rule as `sqlcmd` (Go): with neither `-N`
nor `-C` the server certificate is **not validated**, `-N` without `-C`
requires validation, and `-C` bypasses it. A bare
`sqlsim -S localhost -E` therefore connects to a server with a self-signed
certificate, where `sqlcmd` (ODBC) 18 and later would refuse.

This is deliberate, matching the documented `sqlcmd` (Go) behavior, but it is
easy to carry into production unnoticed. **For Azure SQL and any connection
that leaves the host, pass `-N m` or `-N s`.** Azure presents a certificate
from a trusted authority, so validation costs nothing and the connection
crosses the internet.

The rule applies to every authentication mode, including access token
authentication (`-T`). `-T` on its own connects without validating; add `-N m`
to opt in.

`sqlpysim` follows the same default. sqlsim Studio starts with **Trust server
certificate** checked, matching SQL Server Management Studio, and uses the same
setting for Query Store collection. Clear it for Azure SQL or any server with a
certificate from a trusted authority.

`-F <hostname>` sets the name the certificate is checked against, for a server
reached by an IP address, a DNS alias, or an availability-group listener. It
cannot be combined with `-C`. sqlsim supports `-F`; sqlpysim does not expose
the option in v1.0. Support will be investigated for a future release.

### `-p` (prepared statements) is ignored by sqlpysim

`sqlsim` executes complete SQL text through `SQLPrepare` / `SQLExecute` without
requiring bound parameters. `mssql-python` takes its prepare path only for
executions with bound parameters, while sqlpysim workloads expose no
parameter-binding source. `sqlpysim` therefore prints a warning and runs the
workload unprepared:

```text
Warning: Prepared statements (-p) are not supported for raw SQL workloads by mssql-python; flag ignored
```

Timings taken with `-p` are therefore comparable between `sqlpysim` runs, but not
between `sqlpysim` and `sqlsim`.

Parameterized sqlpysim workloads, including a format for supplying bound values,
may be considered for a future release. They are not part of the v1.0 Public
Preview contract.

### sqlpysim's ODBC driver version is pinned by its wheel, not the operating system

Both tools connect through Microsoft ODBC Driver 18, but they get it from
different places. `sqlsim` loads the driver installed on the host. `sqlpysim`
loads the copy vendored inside `mssql-python`, which hard-pins
`mssql-python-odbc`.

The two can differ: the 1.0.0 package used bundled ODBC 18.6.2.1 even on a host
with `msodbcsql18` 18.7.1.1 installed. The validated Windows 1.1.0 Python wheel
uses bundled ODBC 18.6.2.2. Updating the system package does not move
`sqlpysim`; that requires a different `mssql-python` release.

### sqlpysim driver requirements are version-specific

`sqlpysim` 1.0.0 was validated and shipped with `mssql-python==1.15.0`.
The 1.1.0 branch pins **1.19.0**, whose public `Cursor.cancel()` API is required
for whole-run cancellation. Do not use the historical 1.0.0 baseline as the
minimum for 1.1.0. Install the requirements shipped with your tool version.
Newer releases within the supported driver family are best-effort until
validated; see [DRIVER-COMPATIBILITY.md](DRIVER-COMPATIBILITY.md).

### Very long, high-rate runs keep growing in memory

`sqlsim` and `sqlpysim` keep one latency sample per query execution until the
run ends. `sqlsim` stores 8 bytes per execution, so a run executing about 70,000
queries per second grows by roughly 2 GB per hour; at a few thousand executions
per second the growth is about 100 MB per hour. `sqlpysim` grows about
0.3 MB per second at its typical rates. Memory is released when the run ends.

For multi-hour runs of very fast queries, watch client memory, or split the
test into shorter runs. Query statistics (`-querystats`) no longer add
per-execution memory. Replacing the samples with running statistics is tracked
for a future release.

### sqlpysim threads start as they connect

`sqlsim` opens every connection first and then releases all threads together,
so its measurement window starts with full concurrency. `sqlpysim` starts each
thread as soon as its own connection opens, so the first moments of a run have
fewer active threads. On long runs the difference is negligible; on runs of a
few seconds it can lower `sqlpysim` throughput compared with `sqlsim`. Run
cross-tool comparisons long enough that connection time is a small fraction of
the run. A start barrier is tracked for a future release.

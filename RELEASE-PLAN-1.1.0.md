# sqlsimtools 1.1.0 release plan

**Status: release-candidate preparation.** Starting point:
[v1.0.0](https://github.com/microsoft/sqlsimtools/releases/tag/v1.0.0).
Target a backward-compatible minor release. Review all three SQL client drivers
for 1.1; the Studio dependency fix is required. SQL Server 2025 is the fully
validated on-premises target. The user-facing feature scope and ship date are
still subject to final acceptance.

## Studio Ubuntu x64 and Windows ARM64 release decision (2026-12-14)

- The maintainer explicitly approved applying the macOS Public Preview
  standard to Studio on Ubuntu 24.04/26.04 LTS x64 and native Windows ARM64.
  Both are Public Preview in 1.1.0, without waiting for private tester replies.
  This supersedes older Private Preview status statements below.
- Public standalone archives are `sqlsimstudio-<version>-linux-x64.tar.gz` and
  `sqlsimstudio-<version>-win-arm64.zip`. They include native engines, optional
  Python source/requirements, documentation, examples, and commit-linked
  metadata. Windows x64 remains the complete sqlsimtools bundle.
- The normal RC/tag pipeline must pass native build, archive extraction,
  engine/Python imports and help/version, Studio startup, and offline API
  checks on Windows ARM64 and both Ubuntu versions. The same Linux archive
  is verified unchanged on Ubuntu 24.04 and 26.04. All eleven public assets
  must stage successfully before draft release creation.
- Platform-specific actual-browser, clean-desktop, and fresh live SQL/auth
  acceptance remains incomplete, **not passed**. No platform promotion creates
  blanket authentication/service support or signs Windows executables.
  Final sign-off and an exact-final-commit RC remain separate; this is not
  authorization to merge, tag, or publish.

## macOS release decision (2026-12-14)

- Target release date: 2026-12-15. The maintainer explicitly waived waiting
  for private macOS tester replies. This supersedes older feedback gates in
  this document and the historical support/signing plans; **human clean-Mac,
  quarantine, and Safari acceptance was not obtained**, not passed.
- All three tools are promoted to **Public Preview on Apple Silicon, macOS
  15+**, through a versioned Homebrew bottle starting with 1.1.0. No Intel Mac
  support or signed/notarized distribution is claimed. Do not bypass Gatekeeper.
  Studio Ubuntu x64/Windows ARM64 promotion is recorded above.
- The normal release workflow now includes same-commit macOS source/kit
  validation, bottle assembly, fresh-runner install/offline/Studio startup
  checks, and uninstall/reinstall. It stages the payload, bottle, formula,
  and macOS checksum manifest alongside the seven Windows/Linux/Python packages.
- The new wiring requires an actual successful RC run before tagging; a
  prior preview or green source-only run does not validate it. Final release
  sign-off, dependency auditing, applicable live checks, exact-final-commit RC,
  and post-publication public-URL checks remain separate. This change does
  not authorize a tag, merge, or publication.

## Candidate evidence recorded 2026-12-09

- All five in-tree version declarations are stamped `1.1.0` for an
  Actions-only `1.1.0-rc1` dry run. This does not create a release tag,
  publish a release, or pass candidate validation.
- The replay fix and synthetic full-suite regressions are merged into
  `1.1.0` through PR #55 (`b8e9110`). The #53 reporter confirmed 7,372
  expected events replayed successfully with zero errors or aborts on
  SQL Server 2025. Independent database-effect comparison is not claimed.
- Automatic NuGet audit enforcement (#54) is deferred beyond 1.1.0.
  A fresh transitive audit and final packaged-dependency inspection remain
  required. Native Azure SQL connection investigation (#52) and hosted
  Entra/OIDC automation remain deferred.
- Run final package and available regression checks on the stamped candidate.
  Keep the existing shared-host scale exclusions; do not provision paid
  test infrastructure without approval. Record any unavailable platform or
  authentication checks explicitly rather than treating older evidence as
  a pass on the final candidate.
- The former real-Mac feedback requirement was waived on 2026-12-14 as
  recorded above. Final candidate validation remains required.

### Candidate validation evidence (2026-12-09)

- [RC1 packaging](https://github.com/microsoft/sqlsimtools/actions/runs/48406250216)
  passed at `be6c89d`; all five public archives were downloaded and inspected.
  Windows packaged native full regression passed 261/261 with `-SkipScale`.
  Packaged Python smoke passed 53/53, full passed 92 with one normal
  local-default skip, and unit tests passed 32/32 using `mssql-python` 1.19.0.
  Packaged Studio smoke and full regression passed, including 110/110 full
  checks, both engines, file/workload/replay modes, and cancellation.
- Browser interface/configuration/A-B checks passed 70 with one live-only
  skip; responsive checks passed 44 across Edge, Firefox, and WebKit.
  The separate real-backend GUI walkthrough, converted replay, and two-source
  Live A/B stop/isolation/cleanup checks passed against the downloaded bundle.
  Four stale GUI assertions were aligned with the existing UI; application
  behavior was not changed. Twelve packaged tutorial CLI cases passed.
- A fresh transitive NuGet audit was clean. Managed assemblies extracted from
  the shipped Studio executable matched the installed package/runtime bytes:
  `Microsoft.Data.SqlClient` 7.1.2 and
  `System.Security.Cryptography.Pkcs` 10.0.15.
- [macOS source/tester-kit checks](https://github.com/microsoft/sqlsimtools/actions/runs/48408118948)
  and [fresh-runner Homebrew bottle install/uninstall/reinstall checks](https://github.com/microsoft/sqlsimtools/actions/runs/48408757408)
  passed at `be6c89d`. This was offline macOS validation, not a fresh live
  database run or human desktop acceptance.
- No fresh Linux, macOS, or Windows ARM64 live SQL/authentication matrix was
  run for RC1, and no new Azure resources were provisioned. Prior platform
  evidence remains historical. Human Mac acceptance was not obtained; final
  release sign-off remains outstanding. Do not tag or publish automatically. Any subsequent
  release commit still requires a passing dry run on that exact commit.

## Resume on another computer (2026-12-05 UTC handoff)

- Check out and pull branch `1.1.0`. Completed work is committed through
  `ba27152` (hosted scale handoff), including `3498438`
  (complete native full-suite failure output), `d4b2faa`
  (published Python wheel validation), `bee0d5a`
  (concurrent output/final statistics accuracy) and `cf402b0` (native paths).
  This document is the portable handoff; local chat history, virtual
  environments, binaries, and raw session logs are not transferred by Git.
- Ubuntu x64 sqlpysim validation passed against SQL Server 2025 using the
  published `mssql-python==1.19.0` wheel: smoke 53, full 93 plus one Kerberos
  capability skip, unit 31. Native smoke passed 65 with one replay capability
  skip; full passed 208 but failed both 1024-connection tests.
  [Latest hosted all-tools run](https://github.com/microsoft/sqlsimtools/actions/runs/47407841947)
  tested source `3498438`. The dispatch-only workflow and maintainer skill
  are pushed separately on `feat/live-validation`, through `929393d`; they
  have not been merged into this release branch or `main`.
  Windows x64 published-wheel validation is complete: smoke 53/53, full
  94/94, unit 31/31, and four focused live checks; details below.
- The native scale gate passed on the authorized 16-vCPU Azure VM: full
  210/210, including both unchanged 1024-connection cases; all selected Python
  suites passed and deallocation was verified. See
  [Azure evidence](#azure-vm-scale-validation-2026-12-05-utc).
  The on-demand scripts and updated handoff are included on this release branch.
  Four-core hosted-runner diagnostics showed near-full SQL CPU and
  substantial worker waits; increasing workers from automatic 512 to 2048
  did not fix either 1024-connection case, so that tuning was removed.
  Keep the tests enabled. Do not run them on a shared machine or provision
  paid infrastructure without approval. Windows ARM64 Azure SQL SQL-auth suites
  now pass with scale exclusions; see the full Redirect gate below.
  Remaining Azure/authentication modes are separate gates.
- Remaining work includes the support-policy documentation updates below,
  real-Mac Homebrew feedback, remaining local Azure/authentication validation,
  final version stamping, and an RC dry run with archive inspection before
  tagging. No stable performance overhead estimate is established for #33.
- On 2026-12-07 the maintainer chose local Entra validation for release sign-off.
  GitHub Entra/OIDC automation is deferred to the backlog, not a 1.1.0 blocker.
  Local Windows x64 sqlpysim Entra smoke/full suites pass. Native local full
  coverage remains incomplete; the connection investigation is deferred beyond
  1.1.0 in [#52](https://github.com/microsoft/sqlsimtools/issues/52), not a release
  blocker. Focused native token and active-cancellation probes pass.
  Final candidate checks remain separate. See the
  [local validation decision](#local-entra-release-validation-decision-2026-12-07).
- The published Homebrew preview uses source `460fdb3`, before the #33 and #34
  fixes. Do not treat it as validation of the latest branch. Actions-only
  candidate `cc1c87d` now passes fresh macOS source, Homebrew installed-bottle
  offline checks, and all installed native/Python/Studio live smoke/full groups
  against dedicated Azure SQL. Human desktop acceptance and final RC validation
  remain separate; see the automated follow-up below.
- No release has been published and no release tag has been created for
  1.1.0. Continue validation rather than tagging or publishing automatically.

## Scope decisions

| Status | Work | Decision |
| --- | --- | --- |
| Include | [#51: Larger native replay captures](https://github.com/microsoft/sqlsimtools/issues/51) | Accepted 2026-12-05 as an enhancement to documented v1.0.0 limits, not a bug. Stream XML, retain smaller captures in RAM, spill larger captures to private temporary files, bound shared caching and stress sorting, and preserve session/prepared-statement behavior. Validate memory and throughput before RC; Studio upload limits remain unchanged. |
| Implemented | [#53: Prepared RPC replay](https://github.com/microsoft/sqlsimtools/issues/53) | Fixes and synthetic full-suite regressions merged through PR #55. The reporter's 2026-12-09 SQL Server 2025 retest completed all 7,372 expected replay events with zero errors or aborts. Independent database-effect comparison is not claimed; final candidate regressions remain separate. |
| Include | [#49: Whole-run cancellation deadline](https://github.com/microsoft/sqlsimtools/issues/49) | Add opt-in `-maxruntime <seconds>` to sqlsim and sqlpysim for query, file, mixed-workload, and connection-test runs. Preserve graceful JSON `duration_seconds` and per-query `-t`. Requires Python driver 1.19.0; native replay explicitly rejects the new flag. |
| Include | [#40: Studio NuGet advisories](https://github.com/microsoft/sqlsimtools/issues/40) | Upgrade `Microsoft.Data.SqlClient` from 7.1.0 to 7.1.2 (or a later reviewed stable patch). Verify that the shipped Studio build resolves a version of `System.Security.Cryptography.Pkcs` patched for both advisories. Update the driver compatibility doc and Studio notices. |
| Include | [#42: ODBC and Python drivers](https://github.com/microsoft/sqlsimtools/issues/42) | Review stable updates within the supported driver families. Adopt those that pass the release checks below; keep the last validated version and record the reason if a candidate regresses. |
| Include | [SQL Server support policy](#sql-server-support-policy) | Fully test and validate on SQL Server 2025. Earlier versions are expected to work but are not fully tested; users report problems as issues. Update the general support statements to match. |
| Include | [Tutorials](#tutorials) | Add step-by-step tutorials for getting started and running workloads with sqlsim, sqlpysim, and Studio. |
| Include | [Shared examples](#shared-examples) | Centralize SQL scripts, JSON workloads, and replay examples; keep tool-specific PowerShell runners in their respective tool folders. Tutorials link to the shared examples. |
| Futures | [Simulation workloads](#futures) | Track TPC-inspired simulation benchmarks, bulk load simulation, and vector search simulation as future work, not 1.1.0 features or release blockers. |
| Deferred | [#52: Local native Azure SQL connection loss](https://github.com/microsoft/sqlsimtools/issues/52) | Investigate long-lived local Windows x64 Entra connection failures after 1.1.0. Not a release blocker; preserve incomplete native full-suite coverage rather than marking it passed. |
| Include | [On-demand live validation](#on-demand-live-validation) | Add a manually started GitHub Actions workflow and a repository skill so live suites no longer depend on the maintainer's machines. Build it one platform at a time, starting with Ubuntu x64 against SQL Server 2025. |
| Already on main | [Changes since v1.0.0](https://github.com/microsoft/sqlsimtools/compare/v1.0.0...main) | Account for packaging and CI changes when testing. The [macOS tester kits](https://github.com/microsoft/sqlsimtools/pull/44) and [Ubuntu / Windows ARM64 Studio kits](https://github.com/microsoft/sqlsimtools/pull/45) remain Private Preview. Their availability is not a public platform launch. |
| Waived 2026-12-14 | [macOS Homebrew tester feedback](https://github.com/microsoft/sqlsimtools/releases/tag/homebrew-macos-preview-20261203.1) | Do not wait for replies. Human desktop/quarantine/Safari acceptance is unavailable, not passed. Same-commit automated release/bottle checks and explicit distribution limitations remain required. |
| Deferred | [#35 XEL ordering](https://github.com/microsoft/sqlsimtools/issues/35), [#39 replay timing and ordering](https://github.com/microsoft/sqlsimtools/issues/39) | Both concern replay and are deferred beyond 1.1.0 per the 2026-12-03 scope decision. #35 covers capture/conversion ordering; #39 adds timed and cross-session replay. Neither is a prerequisite for shipping 1.1.0. |
| Deferred | [#36 parser evaluation](https://github.com/microsoft/sqlsimtools/issues/36) | Defer the generated-parser evaluation beyond 1.1.0 per the 2026-12-03 scope decision. No specific parsing failure is identified in this issue; the architectural evaluation is not a release prerequisite. |
| Include | [#34 path length](https://github.com/microsoft/sqlsimtools/issues/34) | Implemented: remove arbitrary input/replay path caps and report OS reasons for file-open failures, with Windows long-path guidance. Windows x64/ARM64 and WSL Ubuntu builds pass. Offline validation: 9 Windows path checks (including 4,236-character input/replay paths), 7 Linux path checks, 19 Linux smoke checks, and 15 Windows replay checks. Live SQL Server 2025 validation on 2026-12-03: 48/48 smoke and 254/254 executed full-suite checks pass with `-SkipScale` and the normal capability skips, plus six end-to-end extended-path checks; see below. |
| Include | [#33 threaded output](https://github.com/microsoft/sqlsimtools/issues/33) | Accuracy takes precedence over a small output-related performance cost, per the 2026-12-03 decision. Adapt the private-message/shared-lock fix without cosmetic format or JSON schema changes. Stop the periodic statistics writer before publishing the final snapshot. Validate concurrent text/error output and agreement between streamed counts, canonical results, and final statistics snapshots; measure overhead separately. |
| Deferred | [#47 T-SQL testing idea](https://github.com/microsoft/sqlsimtools/issues/47) | Keep the prior decision; not a prerequisite for shipping 1.1. |

### Larger replay capture enhancement, 2026-12-05

- New `-replaymemory <MiB>` (16-65536, default 256) budgets estimated retained
  replay data. A disk-backed cache uses at most half that budget; XML buffers,
  session/connection state, JSON replay-capture aggregation, and query statistics
  are additional memory, not covered by a total-process cap.
- Streaming parses one top-level XML child at a time. Records have shared
  ownership, disk locators and per-session links; stress sorting uses bounded
  merge passes. Complete XML validation and spool flush precede replay SQL.
  Windows targets explicitly enable `/EHsc` so failures unwind locks, prepared
  handles and private delete-on-close spools.
- Windows x64 and ARM64 compile; ARM64 is cross-compiled, not executed.
  Focused storage/parser checks cover memory/spill parity, concurrent and
  repeated cursors, prepared-event filtering, CDATA, malformed tails, nesting,
  oversized events, malformed disk-backed tails, spool-creation failure and
  pinned-cache exhaustion/recovery. Windows replay CLI/live checks: 28/28
  (including the 19 offline checks), accepting the former event-count cap.
- Standalone Windows fixture: 396,616,700 bytes / 321,327 events with a 16 MiB
  replay budget, peak process working set 23,478,272 bytes; parsing took
  31.50 seconds and traversal/sorting 25.36 seconds. A 2,326,437,855-byte /
  140,000-event fixture peaked at 23,597,056 bytes, parsing in 131.66 seconds
  and traversing/sorting in 29.34 seconds. These are parser/store/sort
  tests, not live SQL or total-runtime performance claims.
- Ubuntu 24.04 x64 build and focused checks passed; the 396,616,700-byte
  fixture parsed in 11.49 seconds and session traversal plus stress ordering
  took 2.43 seconds, with peak RSS 19,932 KiB. Offline smoke: 19 passed.
  Measurements are fixture/host-specific and not a fixed overhead estimate.
- Final Windows binaries against an isolated SQL Server 2025 CU11 container
  (4 CPUs / 4 GiB): smoke 47/47, full 250/250 including its smoke phase.
  `-SkipScale` deliberately excludes the 1024-connection cases on this fixture;
  this is not new evidence for the earlier Azure scale gate.
- Final disk-backed live capture: 144,801,465 bytes / 100,001 events, 16 MiB
  budget, two iterations. Fast: 200,002 successful executions / eight
  successful connections; stress: 400,004 / two. Both have zero query or
  connection failures and matching canonical JSON replay counts.
- Final Ubuntu-built binary executed inside the isolated Ubuntu SQL fixture:
  disk-backed fast/stress small captures completed two iterations with
  8,000/16,000 successes respectively; the 144.8 MB capture completed fast
  replay twice with 200,002 successes / eight connections. All three canonical
  JSON results have exact counts and zero query/connection failures.
- Owned SQL containers, generated captures and the temporary baseline worktree
  were removed; Docker Desktop was returned to its initially stopped state.
- Cppcheck passed with the CI warning/performance/portability options.
  PowerShell error-level analysis, suite parity, and whitespace checks passed.
- Pre-commit review corrected normal-exit prepared-handle cleanup and explicitly
  sealed the external stress-order spool before execution. Windows x64/ARM64
  and Ubuntu rebuilt successfully; focused/spool-failure and 321,327-event
  checks passed on both executable platforms. The final Windows full suite
  passed 257/257 against localhost/tempdb with `-SkipScale`; the extra checks
  reflect this target's capabilities, not a changed scale gate.

#### Replay performance measurements

The pre-cleanup development candidate was compared with source `2b55452`
using 4,000 events, eight captured sessions, identical 6,000-character SQL
comments, RAM budget 256 MiB, and forced-spill budget 16 MiB. Each combination
has three trials; stress uses two workers. This isolates replay storage from
growth in distinct-query statistics, not every real capture's behavior.

| Mode / iterations | Baseline runtime median (s) | RAM delta | Spill delta | Baseline wall median (s) | RAM wall delta | Spill wall delta |
| --- | --- | --- | --- | --- | --- | --- |
| Fast / 1 | 1.378 | +4.50% | +5.08% | 1.757 | +40.85% | +48.93% |
| Fast / 2 | 2.523 | +0.67% | +4.20% | 2.841 | +26.44% | +31.44% |
| Stress / 1 | 6.073 | +3.11% | +5.86% | 6.372 | +13.51% | +17.16% |
| Stress / 2 | 12.096 | -3.71% | +12.91% | 12.390 | +3.08% | +19.53% |

Runtime is the tool's execution metric; wall time additionally includes
preparation, process startup and JSON aggregation, not an isolated parsing
timer. Preparation/output overhead is visible even on the RAM path. The SQL
fixture was isolated but the developer host was shared with other validation,
so these are descriptive measurements, not fixed percentages or a throughput
equivalence guarantee. Final guard/cleanup changes were validated separately.
Large stress runtime varied from 318.88 to 203.55 seconds across development
and final-code runs, further demonstrating why release performance conclusions
need a dedicated client and controlled repeated measurements.

### Path-length fix live validation, 2026-12-03

- Local SQL Server 2025 Developer Edition, version `17.0.5045.3`, Windows x64
  with ODBC Driver 18 and Windows integrated authentication against `tempdb`.
- Native smoke: 48/48. Full suite: 254/254 executed checks, including its smoke
  phase. The two 1,024-connection scale tests were deliberately excluded with
  `-SkipScale` on the shared machine. Read-replica/multi-subnet tests and the
  suite's optional SQL-login-creation check retained their normal skips.
- Six additional single-connection end-to-end checks passed through Windows
  extended-length paths above 4,096 characters (SQL input path: 4,241):
  SQL-file execution, replay XML execution, workload JSON plus its SQL script,
  JSON output, streamed/final JSON output, and query-statistics snapshots.
  Result and snapshot files were parsed as JSON and temporary fixtures removed.
- This validates the native path-handling change, not the pending Python driver
  or cross-platform/authentication release matrix.

### Output and live-statistics accuracy, 2026-12-03

- Implemented #33 with private message formatting and one shared stdout/stderr
  write lock. Existing text layout, JSON fields/types, and numeric precision
  remain compatible. The historical patch's cosmetic precision changes were
  deliberately excluded; repeated SPID timestamps and interleaving are fixed.
- Stop and join the periodic statistics writer before publishing the final
  `complete` snapshot, preventing an in-flight periodic write from replacing it.
  Output-write failures are reported explicitly and produce a failing exit.
- Windows x64/ARM64 and WSL Ubuntu x64 builds pass; ARM64 is cross-compiled,
  not executed. Windows full suite: 257/257 executed checks, with `-SkipScale`
  and normal capability skips. This includes three new regressions for SPID
  formatting, concurrent errors, and agreement between streamed counts,
  canonical JSON, and the final snapshot (48 executions and 96 returned rows).
- Additional validation: 9 file-path checks, 24 replay checks, 9 report checks,
  19 Linux offline smoke checks, and 10 Linux offline failure-output trials.
  Baseline/patched canonical JSON paths and types match with and without query
  statistics, as do snapshot and started/progress/completed event schemas.
  Execution/row counts are verified. PowerShell/Bash syntax, lint,
  whitespace checks, and suite parity pass (196 shared native full-suite tests).
- Local before/after measurements used one warm-up pair and seven alternating
  measured pairs per mode. Median wall time changed by +8.8% for quiet JSON,
  +2.3% for live query statistics, and -5.4% for result output. These are bounded
  local observations, not a claim of zero overhead or cross-platform performance.
  Accuracy takes priority; retain performance validation in the release matrix.
- Follow-up measurements covered final-only `-json -querystats` explicitly on
  Windows x64, using the exact pre-fix commit `cf402b0` and matching VS 2026
  Release settings. Every run verified successful final JSON, zero failures,
  and independently expected execution/row counts. Extended trials used one
  warm-up pair and five alternating measured pairs: 64,000 executions/rows for
  `SELECT 1`, and 16,000 executions/512,000 rows for a 32-row catalog query.
  Wall-time medians changed by -14.0% and +12.7%, respectively, but paired
  differences ranged from -29.2% to +34.4% and -39.9% to +38.0%. Shorter trials
  also varied substantially. These shared-host results do not establish a
  reliable overhead figure; do not treat the earlier percentages as stable
  regression estimates. Repeat on a controlled host before making that claim.
  The isolated baseline's x64 build passed; its fresh ARM64 configuration hit
  an MSBuild `VCTargetsPath` error, so no ARM64 benchmark result is claimed.
  The current release branch subsequently passed fresh VS 2026 configuration
  and offline execution on native ARM64; see the execution gate below.
- No Studio schema change, release publication, or issue closure is implied.
  Linux live SQL, ARM64 execution, and Azure remain release-matrix checks.

### Security/performance code-sweep follow-up, 2026-12-07

- Fixed redundant data-spool seeks during native replay preparation. Sequential
  appends remain buffered; reads and event promotions invalidate append
  positioning so later appends still seek safely. The focused regression checks
  Windows write-operation counts and appends after reads and promotions.
- Studio Live A/B now retains unchanged per-query rows while continuing to
  refresh changed statistics, status notes, and new runs. Browser regressions
  cover Runtime messages and Query Store, including clearing old rows.
- Fixed the pre-existing Python snapshot shutdown race: a periodic writer that
  exceeds five seconds must finish before the final `complete` snapshot is
  published. The regression holds a real periodic replacement in flight.
- Validation: native x64 and ARM64 builds pass (ARM64 cross-compiled, not
  executed); x64 replay parser/storage, spool-failure, and connection-barrier
  checks pass. Python offline tests: 32/32. Studio offline checks: 90/90.
  Live A/B browser checks: 31 passed; the live-backend case was not run.
  Bandit reports no issues with the existing B105 exclusion.
- No live SQL workloads were rerun for these fixes. Existing suite/timing
  evidence remains applicable supporting evidence, not a fixed overhead claim.
  The stale background Studio process was stopped with user authorization
  after verifying its identity. The Windows x64 self-contained package rebuilt
  successfully and passed startup/security smoke plus all 90 offline checks
  (eight live cases skipped). Its bundled native executable, Python source,
  and Python requirements match the validated build/source by SHA256.
  Real-Mac Homebrew feedback and final RC/package verification remain pending.

## Driver decisions for 1.1

**2026-11-30 update for #49:** the Python candidate is now **1.19.0**
(released 2026-11-27). Its public synchronous `Cursor.cancel()` API is
required for `-maxruntime`; 1.18.0 has no such API. The pins in
`requirements.txt` and `setup.py` now select 1.19.0. All 1.18.0 test results
below remain historical evidence, not validation of 1.19.0.
The published-wheel validation recorded below supports the 2026-12-08
promotion to the tracked 1.1.0 driver baseline; final stamped-candidate
validation remains separate.

### Maximum-runtime feature contract

- Integer seconds, 1-86400; disabled unless supplied. Starts before worker
  connections and ramp-up. Natural completion or graceful JSON duration can
  end a run earlier.
- Deadline stops new work, interrupts ramp/think/retry waits where managed
  by the engine, and requests statement cancellation. Login and native
  driver-managed retries remain subject to `-l`; cancellation and cleanup
  have no exact response-time guarantee.
- Deadline completion exits 0 unless another error occurred. Final JSON
  adds `configuration.max_runtime_seconds`, `stop_reason`, and
  `cancelled_executions`; completed stream events add the latter two.
  Started events include `max_runtime_seconds`. Normal/verbose text
  configuration (including `-o`) and saved-result execution reports show
  the limit; report comparisons guard against different limits.
  Intentional cancellation is not a successful execution or a SQL error.
- Studio exposes an optional maximum-runtime field for both engines, saves
  and loads the limit, forwards it to the CLI, and shows a stopwatch countdown
  with live telemetry. The visual timer does not enforce cancellation.
  Native replay remains unsupported.
- New Python unit coverage and matching PowerShell/Bash live suite checks
  accompany the change. Cross-platform/live driver validation remains a
  release gate. Version stamping remains part of release-candidate selection.

#### Feature validation, 2026-11-30

- [x] sqlsim builds for Windows x64 and ARM64. ARM64 is cross-compiled,
  not executed on this x64 host.
- [x] SQL Server 2025 Windows x64 native smoke: 48/48; full suite:
  248/248, with the two 1024-connection scale checks excluded by
  `-SkipScale` on the shared machine.
- [x] Focused native checks: prepared execution, cancellation during result
  processing, SQL file and mixed workloads, ramp/think delays, early natural
  completion, independent query timeout, retention of prior SQL errors,
  graceful JSON duration, combined NDJSON/final JSON, and invalid inputs.
  Active 10-second queries stopped in roughly 1.05 seconds with a
  one-second limit.
- [x] Python unit tests: 31/31, including simulated execute/fetch/next-result
  cancellation, retry-delay interruption, cursor cleanup, JSON opt-in fields,
  successful bounded completion of the simulator's stream lifecycle, help
  details, and normal/verbose stdout/file configuration output.
  These tests do not establish native 1.19.0 driver compatibility.
- [x] Report tests: 9/9, including maximum-runtime display and comparison
  guardrails.
- [x] Studio Windows x64 build and packaged live smoke pass. Full suite:
  99/99, including both engines cancelling two active ten-second queries
  under a one-second limit with live and final telemetry. The Python driver
  is the isolated source-built 1.19.0 described below, not a published wheel.
  GUI/configuration tests: 29/29, including stopwatch start, paused-tab
  countdown, early completion, deadline status, replay rejection, and Python
  live/workload configuration round-trips. The configuration loader now
  accepts the Python live/workload capabilities already supported by Studio.
- [x] Updated PowerShell/Bash suite inventories match; script syntax,
  plugin synchronization/validation, and whitespace checks pass.
- [x] Source-built sqlpysim driver validation on Windows x64: built
  Microsoft's official `v1.19.0` tag
  (`5eb50e155a8e3968d61dce9f23738f74cf64df5d`) using its native build script
  and installed it in an isolated Python 3.13.17 environment. `pip check`
  and driver import/cancellation API checks pass. SQL Server 2025 live
  smoke: 53/53; full suite: 94/94; unit tests: 31/31.
  Two active ten-second queries were cancelled at a one-second limit:
  reported runtime 1.008 seconds, `cancelled_executions: 2`,
  `stop_reason: maxruntime`, `success: true`, exit 0.
  Focused live checks also pass for SQL-file cancellation after an initial
  result set, a two-group workload with `duration_seconds: 60` stopped by
  `-maxruntime 1`, consistent started/completed stream and final JSON
  output, and natural completion before the deadline.
- [x] Published 1.19.0 Windows x64 wheel live validation, 2026-12-03, on
  commit `bee0d5a`: installed the official
  `mssql_python-1.19.0-cp313-cp313-win_amd64.whl` into a new isolated Python
  3.13.17 environment, not the earlier source-built wheel. Its SHA-256 is
  `dcec78528976020cfe0aef89beab12021eda14a35dc1269e7e8fb0ffd341b247`,
  matching PyPI. The installed `mssql-python-odbc` 18.6.2.2 and
  `mssql-python-rs` 0.5.0 wheel hashes also match PyPI. `pip check`, driver
  import, and the public `Cursor.cancel()` API check pass.
  Windows integrated authentication against SQL Server 2025
  (17.0.5045.3, Enterprise Developer Edition) at `tcp:localhost,1433`, using
  `tempdb`: smoke 53/53, full suite 94/94, and unit tests 31/31; no suite
  tests skipped.
  Four additional live checks pass: combined NDJSON/canonical JSON with two
  cancelled executions; SQL-file cancellation after the initial result set;
  a two-group, 60-second workload interrupted by `-maxruntime 1`; and natural
  completion before a ten-second limit. The two ten-second queries cancelled
  in 1.020 seconds of reported runtime with zero SQL errors, `success: true`,
  and exit 0. The SQL-file and mixed-workload cases each reported 1.017
  seconds. Natural completion recorded six successful executions, zero
  cancellations, and `stop_reason: completed`.
  The configured Windows feed still offered only through 1.18.0, and Windows
  HTTPS clients still hit TLS handshake failures at the PyPI download host.
  Downloading the unchanged official wheel through WSL HTTPS succeeded;
  Windows pip installed it locally and resolved dependencies from the
  configured feed. All three native driver component hashes were verified
  against PyPI. No TLS checks were disabled or global Python packages changed.
  Logs, the install report, wheel provenance, and focused result JSON are
  retained in the session evidence.
- [x] Published-wheel macOS ARM64 offline validation passes, as recorded
  below; it does not establish live cancellation or authentication
  compatibility on macOS.
- [x] Windows ARM64 native offline execution and clean VS 2026 builds;
  [runner evidence](#windows-arm64-engine-execution-gate-2026-12-05).
- [x] Windows ARM64 Azure SQL SQL-auth live suites with existing scale exclusions;
  see [full Redirect evidence](#full-windows-arm64-redirect-gate-2026-12-07-utc).
- [ ] Remaining release-candidate Azure/authentication checks, using local Entra
  validation for sign-off. GitHub Entra/OIDC automation (`AADSTS53003`) is
  deferred to the backlog, not a 1.1.0 blocker. Local Windows x64 sqlpysim
  smoke/full suites pass; native local full coverage remains incomplete.
  Its transport investigation is deferred beyond 1.1.0 in
  [#52](https://github.com/microsoft/sqlsimtools/issues/52), not a release blocker.

### Automated macOS/Homebrew follow-up, 2026-12-07

- [Source and extracted tester-kit validation](https://github.com/microsoft/sqlsimtools/actions/runs/47966464913)
  passed on native Apple Silicon for production-fix commit
  `754b15c765d290fe1f52e32129dcb7377cb9cd34`: all seven offline check groups,
  including 13 native smoke checks, 32 Python unit tests, authenticated Studio
  startup, and 90 Studio offline checks.
- [Homebrew bottle and fresh-runner installed validation](https://github.com/microsoft/sqlsimtools/actions/runs/47967090254)
  passed using automation commit `834fe94`. The package receipt proves
  `poured_from_bottle=true` for `1.1.0-preview47966464913`; the installed report
  confirms the exact production-fix source above. All seven installed offline
  groups, the Studio PATH wrapper startup, driver import/dependency checks, and
  uninstall/reinstall pass. This is an Actions-only candidate, not an update to
  the public December 3 preview or its download URLs.
- The artifact-only Homebrew workflow accepts a successful macOS source run
  instead of a hardcoded old candidate. The existing ephemeral controller now
  supports `-RunnerPlatform MacOSArm64 -MacOSBuildRun <run>` for installed-tool
  smoke/full suites against dedicated Azure SQL with SQL authentication.
  It rejects failed/mismatched source runs before provisioning. Gateway and
  redirected real-query egress are discovered separately using mandatory-TLS
  firewall rejections; the controller independently revalidates the raw proof
  and permits at most four separately evidenced exact-IP rules. All 82 focused
  lifecycle/egress Pester cases pass; PowerShell error-level analysis and
  workflow/embedded-shell syntax pass.
- **Authorized live validation passed on 2026-12-08.**
  [Exact-source build](https://github.com/microsoft/sqlsimtools/actions/runs/48006125352)
  and [fresh Homebrew bottle/install/live validation](https://github.com/microsoft/sqlsimtools/actions/runs/48006888048)
  test commit `cc1c87de025ff7eff6cbdf462571bc9bc1ff3a3f` on macOS 15.8.2
  ARM64, using `mssql-python==1.19.0` and a dedicated provisioned 2-vCore
  Azure SQL database with Redirect routing and SQL authentication. All four
  Smoke report groups and all five Full report groups passed, including
  Studio smoke with both engines, console/structured queries, SQL files,
  mixed workloads and replay. The full Studio suite includes live Python
  telemetry/statistics/pooling and both engines' maximum-runtime cancellation.

  | Installed suite | Passed | Failed | Capability skips |
  | --- | ---: | ---: | ---: |
  | sqlsim smoke | 63 | 0 | 3 |
  | sqlpysim smoke | 52 | 0 | 1 |
  | sqlsim full | 201 | 0 | 9 |
  | sqlpysim full | 91 | 0 | 3 |
  | Studio full | 110 | 0 | 0 |

  Existing exclusions remain explicit: native scale tests, low-latency
  performance gates against Azure SQL, invalid-certificate checks against its
  valid certificate, live XEvent conversion in the Bash smoke suite, the
  4-CPU smoke scaling check on a 3-CPU runner, and integrated-authentication/
  raw-connection-string checks without secure secret transport. These are not
  new passes or evidence for macOS Entra/Kerberos, on-premises SQL Server,
  excluded load levels, or local performance thresholds.
- Earlier real runs exposed and fixed Homebrew OpenSSL visibility for encrypted
  Python connections, centralized workload/replay fixture handling, missing
  failure diagnostics, redirected backend NAT discovery, and early Studio live
  suite checks incorrectly selecting integrated authentication. CLI, Studio
  and installed Python tests now share the private OpenSSL-aware launcher.
  The final run's marker is `passed_scale_excluded`; its persistent receipt
  records `status=passed` and `teardown=verified_deleted`. Both evidenced
  exact-IP rules, the dedicated Azure fixture and run-only credentials were
  deleted and verified. Earlier failed fixtures/secrets were also deleted.
  No retained VM network policy was changed or bypassed.
- Human desktop/Gatekeeper/browser acceptance remains required for 1.1.0 and
  is independent of automated validation. The tested candidate is Actions-only:
  no public December 3 preview assets or tags were changed. Automation does not
  change macOS Private Preview support status or constitute final RC/package
  sign-off.

### Updated macOS Homebrew candidate, 2026-12-03

- Published a new, unsupported
  [Homebrew preview](https://github.com/microsoft/sqlsimtools/releases/tag/homebrew-macos-preview-20261203.1):
  package version `1.1.0-preview20261203.1`, tool source commit
  `460fdb3aa1d405078a5a905c095e59713362eb9d` from `1.1.0`.
  It includes the latest Studio Live A/B, connection history, color/layout,
  dependency, and maximum-runtime changes. Tool version output remains
  `1.0.0` until final release stamping; the package version and `BUILD-INFO.txt`
  identify this candidate.
- [macOS source build and extracted-kit validation](https://github.com/microsoft/sqlsimtools/actions/runs/47125496426)
  passed all seven offline checks, including 31 Python unit tests and 90
  Studio offline tests. Live-only cases remain excluded.
- [Bottle build and fresh-runner validation](https://github.com/microsoft/sqlsimtools/actions/runs/47126963599)
  passed using published `mssql-python==1.19.0` wheels only. The first
  packaging attempt exposed insufficient Mach-O header padding in the wheel's
  bundled driver when Homebrew tried to rewrite its library ID. The recipe
  now creates its isolated Python environment after pouring the bottle,
  installing bundled wheels offline without compilation or rewriting those
  native libraries.
- [Exact public-install validation](https://github.com/microsoft/sqlsimtools/actions/runs/47127957679)
  passed on a fresh Apple Silicon macOS runner: bottle receipt, Python driver
  version/import, dependency consistency, authenticated Studio startup, both
  engines detected, Live A/B endpoint/frontend, shutdown, and uninstall/reinstall.
- The previous preview assets and stable `v1.0.0` release are unchanged.
  The local tap does not auto-update; the new release includes instructions
  for both fresh installs and replacing the November 30 preview.
- Real-Mac Gatekeeper/browser acceptance and live SQL testing remain pending.
  The instructions work for additional testers, who can report in their own
  Private Preview request rather than the original tester's issue.

### Prior driver review and validation history

- **Native sqlsim (host ODBC Driver 18):** The
  [November 16 monitor run](https://github.com/microsoft/sqlsimtools/issues/42#issuecomment-6918091442)
  reported 18.7.1.1 on Windows, Ubuntu, and macOS. A recheck on 2026-11-23
  found the same version, which matches the tracked baseline. There is nothing
  to bundle or bump unless a newer stable 18.x ships; revalidate the host
  driver against the 1.1 build. macOS validation remains Private Preview.
- **sqlpysim (`mssql-python`), prior 2026-11-23 review:** The candidate at that
  time was **1.18.0**, then the latest stable on PyPI (2026-11-17), replacing the monitor's earlier 1.17.0
  suggestion. It installs `mssql-python-odbc` 18.6.2.2 and `mssql-python-rs`
  0.5.0. The 1.16–1.18 release notes show no breaking change on sqlpysim's
  path: `msodbcsql18` remains the default native provider, and sqlpysim never
  selects the opt-in `mssql-odbc` provider. The branch subsequently moved
  to 1.19.0 for #49, as recorded above. Test the wheel, which supplies its own
  driver, independently of host ODBC.
- **Studio (`Microsoft.Data.SqlClient`):** Applied **7.1.2** for #40,
  independently of the other drivers, so an unrelated Python or ODBC
  regression does not hold up the security fix. Restore resolves
  `System.Security.Cryptography.Pkcs` 9.0.21; the Windows x64 self-contained
  executable bundles 10.0.15 from the ASP.NET runtime pack instead. Both
  versions patch the two advisories (the patched 10.x floor is 10.0.13).

### Driver validation status

Branch `1.1.0`, Windows x64, 2026-11-23. The SQL target was the local
SQL Server 2025 (17.0.5065.9) Developer Edition (`bwhpomen`), using Windows
integrated authentication. The ODBC driver was 18.7.1.1. Tests used `tempdb`,
except the Studio Query Store check, which used AdventureWorks with Query Store
already enabled.

- [x] sqlsim `build.ps1 -Clean` for x64 and ARM64.
- [x] Studio `build.ps1 -Runtime win-x64`, startup smoke, and offline suite
  (75/75; 4 live-only tests skipped).
- [x] Studio transitive NuGet vulnerability audit: no vulnerable packages.
- [x] Inspect the published Studio single-file bundle, not just restore
  metadata: embedded SqlClient is 7.1.2 and Pkcs is 10.0.15. Their SHA-256
  hashes match the NuGet/runtime-pack assemblies and publish output.
  Packaged sqlsim matches the rebuilt x64 executable; packaged sqlpysim
  source and requirements match the branch.
- [x] sqlpysim with 1.18.0 on Python 3.13.17: unit tests 21/21, CI
  dependency and source audit (`pip-audit`, `bandit`) clean, and `-h` /
  `--version` passed.
- The initial live attempt timed out during Windows-integrated login for
  sqlsim and sqlpysim 1.15.0. A later direct query on the explicit TCP route
  and the live candidate suites below succeeded. The cause of the earlier
  timeout remains unknown.
- [x] Retried a direct query on 2026-11-23 using `tcp:localhost,1433`:
  Windows-integrated login and query succeeded in 91 ms. This confirms the
  earlier timeout is not currently reproducible on that explicit TCP route;
  its cause is unknown.
- [x] Live Windows sqlsim smoke: 48/48. Full suite: 247/247 passed; the two
  1024-thread scale tests were deliberately skipped with `-SkipScale`.
- [x] Live Windows sqlpysim 1.18.0 smoke: 53/53. Full suite: 93/93.
  `Application name: MSSQL-Python` matched `APP_NAME()`.
- [x] Packaged Studio live smoke and full suite: 91/91. The smoke included
  sqlsim and sqlpysim workloads and captured a Query Store before/after
  aggregate delta on AdventureWorks using bundled SqlClient 7.1.2.
- [x] Ubuntu x64 sqlpysim against SQL Server 2025 with published driver 1.19.0:
  smoke 53 passed, full 93 passed / one Kerberos capability skip, unit 31
  passed. See [run 47407841947](https://github.com/microsoft/sqlsimtools/actions/runs/47407841947).
- [x] Ubuntu x64 sqlsim full scale gate on the dedicated Azure fixture:
  smoke 65 passed / one replay capability skip; full 210/210 with no scale
  skips. See [Azure evidence](#azure-vm-scale-validation-2026-12-05-utc).
  The four-core hosted workflow still fails its two scale cases.
- [x] Windows ARM64 sqlpysim suites against Azure SQL Database with SQL auth:
  smoke 52 passed / one secret-transport skip; full 91 passed / two
  local-auth/secret-transport skips; zero failures. Published driver 1.19.0,
  [run 47891678198](https://github.com/microsoft/sqlsimtools/actions/runs/47891678198).
- [x] Local Windows x64 Azure SQL access-token probe, 2026-12-07: sqlsim with
  ODBC 18.7.1.1 and sqlpysim with published `mssql-python==1.19.0` each executed
  one `SELECT 1` with zero errors. Tokens came from the existing Azure CLI
  user sign-in, passed on stdin; mandatory encryption and certificate
  validation were enabled. No password, firewall change or Azure resource
  creation was needed. This is focused token coverage, not full-suite sign-off.
- [ ] Release matrix against SQL Server 2025 and Azure SQL Database, including
  the supported access-token, Microsoft Entra, and SQL authentication modes.
  The Windows x64 integrated-authentication runs above already used
  SQL Server 2025.
- [x] On 2026-12-08, promote validated `mssql-python==1.19.0` in
  `.github/driver-versions.json` and update the DRIVER-COMPATIBILITY.md
  baseline. RELEASE-NOTES.md already records the driver changes under
  unreleased 1.1.0. This does not mark the remaining release-candidate
  matrix or human acceptance complete.

The recovered build logs report successful clean sqlsim builds for both
architectures and a successful Studio publish. The corresponding artifacts
were checked on 2026-11-23:

| Artifact | Build timestamp (UTC) | SHA-256 |
| --- | --- | --- |
| `sqlsim/build/x64/Release/sqlsim.exe` | 2026-11-23 16:14:16 | `18711DB7CA83D925E22CA808FE494A6F5EA181F1825FCA3256E0A494097C988D` |
| `sqlsim/build/ARM64/Release/sqlsim.exe` | 2026-11-23 16:14:46 | `2F073A4CAA97EB37280EDBB9B10B4226918D5AB619DCDEB38193F506298DC269` |
| `sqlsimstudio/build/win-x64/sqlsimstudio.exe` | 2026-11-23 16:15:27 | `6267DE8136AC027477D03052B624218CD2297FC374390D57A3D116CACDE36228` |

PE headers confirm x64 and ARM64 respectively; ARM64 was cross-compiled, not
executed on this x64 host. Application version strings remain 1.0.0 until the
release version bump below.

**Feature candidate, not yet in scope:** `mssql-python` 1.18.0 accepts `APP`
(`Application Name`) in the connection string, and the server sees a custom
name as `MSSQL-Python|<name>`. sqlpysim could stop rejecting `-app`. That would
be a user-visible change, so triage it like the other candidate issues rather
than folding it into the driver update.

At release-candidate selection, review upstream release notes and freeze exact
stable versions. Follow the
[release matrix](DRIVER-COMPATIBILITY.md#validation-matrix-for-releases),
updated to SQL Server 2025 under the support policy below: run the supported
authentication and query checks on Windows and Ubuntu against SQL Server 2025
and Azure SQL Database. Compare a representative workload with the
same database, client, query, and concurrency, changing only the driver.
Record versions, results, and any decision not to upgrade in #42. Update
tracked baselines, compatibility documentation, and release notes only after
validation. A later non-security driver release does not restart the cycle.

## SQL Server support policy

Starting with 1.1.0, the public support statement is:

> sqlsimtools is fully tested and validated on SQL Server 2025. Earlier
> versions of SQL Server are expected to work, but they are not fully tested
> and verified. If you encounter a problem with an earlier version, please
> [file an issue](https://github.com/microsoft/sqlsimtools/issues/new/choose).

- Azure SQL Database remains a validated target. This decision does not change
  the Azure SQL Managed Instance or SQL database in Microsoft Fabric
  statements.
- Release validation, including the on-demand runners, targets SQL Server 2025.
  Earlier versions are not part of any release gate.
- Keep feature-specific minimums. For example, `-N s` (TDS 8.0 strict
  encryption) and Microsoft Entra authentication still need SQL Server 2022 or
  later. Those describe server capabilities, not test coverage.
- Keep SQL Server 2019 and 2022 in the bug-report and Private Preview
  issue-template dropdowns so users can report problems with them.

Support-policy updates completed for 1.1.0 (2026-12-07):

| File | Previous claim | 1.1.0 wording |
| --- | --- | --- |
| `README.md`, `PROJECT-GUIDE.md`, `FAQ.md`, `BACKLOG.md` | Targets SQL Server 2019, 2022, and 2025 | Policy statement distinguishes SQL Server 2025 validation from expected older-version compatibility. |
| `sqlsim/sqlsim.md` | Lists supported versions from SQL Server 2005 through 2025 | Policy statement replaces the list in the shipped manual. |
| `DRIVER-COMPATIBILITY.md` | The release matrix names SQL Server 2022 | Release matrix targets SQL Server 2025. |
| `.github/copilot-instructions.md` | All tools target SQL Server 2019, 2022, and 2025 | Policy statement preserves feature-specific minimums. |
| `examples/sql/adventureworkslt/README.md` | Requires SQL Server 2019 or later | SQL Server 2025 is validated; older versions are expected to work, with script feature requirements distinguished. |
| `sqlpysim/sqlpysim.md`, `sqlpysim/examples/github-actions-ci/README.md` | Container examples use `mssql/server:2022-latest` | Examples use `mssql/server:2025-latest`. |

Driver documentation now separates the native ODBC 18.0 compatibility floor
from tested 18.7.1.1, the Python 1.19.0 complete-feature requirement, and Studio's
bundled SqlClient 7.1.2. Candidate evidence includes the completed Ubuntu,
ARM64 SQL-auth, and local Python Entra checks without marking native Entra
coverage passed. The tracked baseline in `.github/driver-versions.json` now
selects validated Python 1.19.0 for the unreleased 1.1.0 branch; published
1.0.0 assets are unchanged.

The [1.1.0 release notes](RELEASE-NOTES.md#whats-new-in-110-unreleased) now group implemented
features, fixes, driver requirements, packaging/preview changes, and known gaps
relative to v1.0.0. They remain explicitly unreleased; this documentation work
does not pass the remaining RC gates or create a release.

## On-demand live validation

**Goal:** run the live test suites on GitHub-hosted runners whenever the
maintainer asks, such as before a release, instead of relying on manual runs on
the maintainer's own Windows, Ubuntu, macOS, and Azure environments.

- **Trigger:** one workflow, proposed as
  `.github/workflows/live-validation.yml`, started only by
  `workflow_dispatch`. It has no pull request, push, or schedule trigger, and
  existing CI does not change.
- **Inputs:** currently platform `ubuntu-x64`, tool (`sqlsim`, `sqlpysim`, or
  `all`), suite (`smoke`, `full`, or native-only `scale` diagnostics), and the
  branch, tag, or full commit SHA to test. Later rollout adds Studio and
  other platforms; they are not implemented by the current workflow.
- **Jobs:** each job builds from the requested ref and runs the tools' existing
  smoke and full suites unchanged. It uploads the suite logs as artifacts and
  writes the tested commit, SQL Server version, driver versions, and pass/fail
  counts to the run summary. The PowerShell suites can also write a results
  file with `-OutputFile`; the Bash suites print results only, so Linux jobs
  report from the logs.
- **Skill:** a repository skill, proposed as `sqlsimtools-live-test`, maps
  requests such as "run the entire test" or "run Windows x64 only" to workflow
  inputs. It starts the run, watches it, and reports the results. Like
  `sqlsimtools-build` and `sqlsimtools-release`, it is for maintainers and
  does not ship.
- **Scale tests:** both tests open 1024 connections and run `SELECT 1`
  (two iterations direct, one prepared), with a 60-second login timeout.
  Full failed-command output now exposes pre-login `08001` TCP resets
  (`0x2746`) and some timeouts. A 180-second timeout did not fix the older
  [run 45308943683](https://github.com/microsoft/sqlsimtools/actions/runs/45308943683).
  Keep both tests enabled and failures visible. The standard four-core runner
  plus its co-located container is not yet validated for this gate.
  The dedicated Azure fixture passed the unchanged gate; see
  [Azure evidence](#azure-vm-scale-validation-2026-12-05-utc).
  Azure SQL jobs pass `-SkipScale` unless the database allows at least 1024
  concurrent logins and workers. For example, General Purpose serverless with a
  10-vCore maximum allows 750 of each.
- **Cost:** the repository is public, so standard GitHub-hosted runners are
  free and unlimited, including Windows ARM64, Ubuntu ARM64, and macOS. The
  workflow uses no larger runners, which are always billed. Steps 1 and 2 use
  the free SQL Server 2025 Developer edition and cost nothing. Steps 3 and 5
  use an Azure SQL Database free tier database set to pause at its monthly
  limit of 100,000 vCore seconds, so they cost nothing either. If a month's
  allowance runs out, the database stays paused and those jobs fail until the
  next month. Step 4 remains in scope; the maintainer accepts its Azure costs.
  Deallocating the VM stops compute charges, but attached disks and any
  billable networking resources can continue to incur charges. Clean up
  ephemeral resources when they are no longer needed. The standard hosted
  runner is free but has not passed the 1024-connection test; budget for a
  larger/dedicated target separately if that coverage remains required.
- **Dispatch:** the registered feature-branch workflow already accepts manual
  dispatches before a default-branch merge, as the linked runs demonstrate.
  Use `--ref feat/live-validation` to select the workflow definition and
  `-f ref=1.1.0` (or a full source SHA) to select the source under test.
  Eventual integration still needs a separate reviewed PR; no merge or
  release is implied by validation.

### Scale diagnostic evidence (2026-12-04)

- [Baseline ladder](https://github.com/microsoft/sqlsimtools/actions/runs/47406798868):
  128/256 direct and prepared passed; 512/1024 failed. SQL Server peaked near
  392% CPU on four logical CPUs. `THREADPOOL` increased by 4090 waits /
  116965 ms. Memory and the 65536 open-file limit were not demonstrated
  bottlenecks. Aggregate wait time is not wall-clock elapsed time.
- [2048-worker trial](https://github.com/microsoft/sqlsimtools/actions/runs/47407834589):
  both 512 cases passed, but 1024 direct connected 972/1024 and prepared
  970/1024. SQL CPU again peaked near 392%; `THREADPOOL` increased by 4141
  waits / 119177 ms. More workers did not solve the gate, and the setting
  was removed in `929393d`. Do not equate worker count with a session limit.
- [Unchanged full-suite trial](https://github.com/microsoft/sqlsimtools/actions/runs/47407841947):
  native 208 passed / two failed; Python smoke/full/unit passed as recorded
  above. Authentication, encryption, iteration counts, and scale thresholds
  were not weakened. SQL Server 2025's documented PBKDF2 login cost is a
  possible CPU contributor, not independently profiled proof.
- The diagnostic mode retains canonical case JSON, complete errors, source
  and driver receipts, host/container limits and samples, client resource
  usage, SQL settings, and before/after waits. All eight cases run even
  when earlier ones fail; the job fails on any failed case. Monitor cleanup,
  artifact upload, and disposable-server cleanup completed normally.
- No self-hosted runner is configured. The authorized higher-capacity Azure
  target passed the unchanged gate as recorded below; hosted workflow
  integration remains separate. Do not run the burst on a shared local SQL instance.

### Azure VM scale validation (2026-12-05 UTC)

- [`scripts/azure-live-validation.ps1`](scripts/azure-live-validation.ps1)
  used Azure Run Command on a dedicated `Standard_D16s_v5`, Ubuntu 24.04,
  16 x64 vCPUs / 64 GiB. Exact source:
  `ba27152fd7fe88a2b8d190173b3da8129252a411`; run ID:
  `sqlsim-0d44d9f6479f456585b9db85aabcbd59`.
- SQL Server 2025 CU11, `17.0.5065.9`, Enterprise Developer, from
  `mcr.microsoft.com/mssql/server:2025-CU11-ubuntu-24.04`.
  ODBC package `18.7.2.1-1` (reported driver `18.07.0002`).
  Published `mssql-python==1.19.0` on Python 3.12.3.
- Native smoke: 65 passed / zero failed / one replay capability skip.
  Native full: **210 passed / zero failed / zero skipped**, including
  `Higher Thread Count (1024)` and its prepared-statement counterpart.
  The existing suites retain `-n 1024 -r 2 -l 60 -v` and
  `-p -n 1024 -r 1 -l 60 -v`; no scale skips, worker tuning, or test retries.
  Successful commands' verbose output is not retained by the suite, so this
  evidence establishes both gate passes, not a separate per-case JSON count.
- Python unit: 31/31; smoke: 53/53; full: 93 passed / zero failed /
  one Kerberos capability skip. All five recorded suite exits and the guest
  result were zero; the controller verified the manifest and guest exit marker.
- SQL exposed 16 CPUs and 704 automatic workers (`max worker threads=0`).
  Across the entire suite interval, `THREADPOOL` increased by 154 waits /
  30378 ms; sampled SQL CPU peaked at 1485.34%. These are whole-interval,
  sampled diagnostics, not isolated login-cost measurements or wall time.
  The initial Docker sample artifact contains ANSI terminal sequences despite
  its `.jsonl` suffix; they were explicitly removed before JSON parsing.
  Subsequent runs name this raw stream `server-samples.log`.
- Full logs, source/driver receipts, JSON suite status, and resource diagnostics
  downloaded to `$HOME\sqlsimtools-validation-results\<run-id>`.
  Private Blob uploads used the VM's system-assigned identity with access only
  to the artifact container. Anonymous access is disabled, HTTPS-only is enabled,
  and minimum TLS is 1.2. No public inbound or SQL port was required.
- Controller cleanup and independent status inspection verified **VM deallocated**.
  Disk, public-IP, Blob storage, and transaction charges can remain; no resources
  were deleted. This passes the native Ubuntu scale gate on the larger fixture,
  not the existing four-core workflow or Azure SQL/authentication release gates.
  Reuse and recovery commands are in
  [`scripts/README.md`](scripts/README.md#on-demand-azure-validation-vm).

```powershell
gh workflow run live-validation.yml --repo microsoft/sqlsimtools `
  --ref feat/live-validation -f platform=ubuntu-x64 -f tool=sqlsim `
  -f suite=scale -f ref=1.1.0
```

### Windows ARM64 engine execution gate (2026-12-05)

- Fresh local `sqlsim/build.ps1 -Clean -Verbose` configuration and builds passed
  for x64 and ARM64 with VS 2026. The historical `VCTargetsPath` failure did not
  reproduce. This is a cross-build, not ARM64 execution evidence.
- The registered Studio preview workflow now has an `arm64_engines_only=true`
  dispatch mode. It clean-builds both architectures on `windows-11-arm` and
  executes the native ARM64 engine checks without Studio/Ubuntu kit jobs.
  Hardware/process, executable/ODBC PE, and Python wheel checks reject emulation.
- Local executable-selector regressions passed 12/12 file-path checks and
  replay offline 19/19. Selected x64 full/nested smoke passed 257/257 against
  the existing local SQL Server fixture with scale explicitly excluded.
  The x64 host refusal produced explicit failed JSON evidence.
- [Native ARM64 runner run](https://github.com/microsoft/sqlsimtools/actions/runs/47545133976)
  passed on source `8bcd2ae59b5fd369a4be7fbeda0bb0ee970d9bed` in 5m14s.
  Runner image `20261127.230.1`, VS 2026 `18.12.12412.261`, CMake 4.5.1:
  clean x64 and ARM64 builds both passed. PowerShell/OS and both native
  executables/ODBC DLL verified ARM64. Python 3.11.9 / `win-arm64` imported the
  published `mssql-python==1.19.0` ARM64 wheel; ODBC was 18.7.1.1
  (DLL file version `2018.0187.0001.01`).
- Native replay parser/storage and spool-failure checks passed. The large
  fixture parsed/sorted **396616700 bytes / 321327 events** at a 16-MiB budget:
  retained cache 8387160 bytes, process peak working set 23146496 bytes
  (22.1 MiB), parse 14.9075 s and traversal/sort 7.31755 s. These are offline
  preparation measurements, not SQL replay throughput.
- ARM64 replay CLI: **19/19**; file paths/selectors: **12/12**;
  native Python unit: **31/31**. No failed checks. Studio/Ubuntu kit jobs were
  intentionally skipped by engine-only dispatch. The downloaded
  `native-arm64-validation` artifact's JSON verifies source, architectures,
  all five completed check groups, `status=passed`, and
  `live_status=not_requested`; full runner logs were also retained locally.
- This does not complete the live ARM64 SQL/authentication gate. The ephemeral
  Azure SQL/OIDC attempt below is blocked by tenant Conditional Access;
  do not repurpose a discovered shared/demo database.
- Commands, artifact semantics, and optional dedicated-target live mode:
  [`BUILDING.md`](BUILDING.md) and
  [`scripts/README.md`](scripts/README.md#native-windows-arm64-validation).

### Ephemeral ARM64 Azure SQL / OIDC attempt (2026-12-05)

- With user authorization, the new controller provisioned dedicated Entra-only
  Azure SQL serverless targets and temporary managed identities, branch-bound
  GitHub OIDC federation, and narrowly scoped RBAC. No SQL password, client
  secret, GitHub secret/variable, or permanent runner was created.
- [First attempt](https://github.com/microsoft/sqlsimtools/actions/runs/47548323077)
  on `8525354` failed OIDC matching because this repository uses immutable
  owner/repository IDs in its subject. `95e6c0f` reads GitHub's authoritative
  `sub_claim_prefix`, preserves repository security settings, and skips
  firewall cleanup when Azure login never succeeded.
- [Corrected attempt](https://github.com/microsoft/sqlsimtools/actions/runs/47549616002)
  on `95e6c0f` clean-built x64/ARM64 with VS 2026, then Azure token issuance
  failed with **AADSTS53003 (Conditional Access)**. The immutable subject
  mismatch was resolved; tenant policy now blocks the federated identity.
  No live SQL suite ran, no runner firewall was created, and this is not
  passing ARM64 SQL/auth coverage. The earlier offline ARM64 gate remains passed.
- Both attempts completed guarded teardown with
  `teardown=verified_deleted`. Independent Azure queries confirmed each
  target/identity absent and zero remaining identity RBAC assignments; the
  corrected attempt's dedicated group was also independently confirmed absent.
  Receipts and full logs remain in private session evidence, not source control.
  Unrelated retained Azure VM/disk/IP/Blob resources were not touched.
- **Next prerequisite:** a tenant administrator must review the blocked
  workload-identity sign-in and approve a permitted identity/policy configuration
  before rerunning this Entra-only mode. Do not bypass Conditional Access,
  weaken repository OIDC, or change that target to SQL passwords/client
  secrets/stored access tokens. Separately authorized disposable SQL-auth
  fixtures below are independent coverage, not a repair of this Entra gate.
- Controller lifecycle/security regressions: **12/12**; error-level script lint
  and workflow YAML checks passed. Usage, recovery, cost, and tenant-policy
  requirements are in [`scripts/README.md`](scripts/README.md#ephemeral-arm64-live-sql--oidc).

### Windows ARM64 disposable SQL-auth fixture attempt (2026-12-05)

- `58a0d79` added `-Target SqlServerVm` to the same guarded controller: a
  fresh D16s v5 Ubuntu 24.04 fixture with SQL Server 2025 CU11, a run-only
  Actions SQL secret, and runner IPv4/source evidence. The hosted Windows
  ARM64 runner does not sign in to Azure; no Entra-only Azure SQL target or
  tenant authentication policy is modified.
- [SQL-auth attempt](https://github.com/microsoft/sqlsimtools/actions/runs/47552778103)
  ran source `58a0d793ea80321c2bbc1323157be747e03c1890`. Clean VS 2026 builds
  and native ARM64 PE/ODBC/Python proof passed, as did replay parser/storage
  checks, replay CLI 19/19, file paths 12/12, and Python unit 31/31.
  ODBC was 18.7.1.1 and `mssql-python` 1.19.0. The remote fixture independently
  bootstrapped SQL Server **17.0.5065.9 (RTM-CU11)** and its `validation` database.
- Runner SQL readiness timed out before any live full/smoke suite started.
  Inspection found an organizationally attached subnet NSG and managed
  public-SQL deny rules. This is a **network-policy blocker**, not passing
  SQL-auth coverage. Existing policies were not removed or changed to make
  the fixture reachable; no alternate-port mapping or tunnel was attempted.
- The run-only GitHub secret and controller-created runner rule were removed.
  Initial group cleanup safely refused the unexpected auto-created subnet NSG;
  ownership/reference inspection verified that it belonged exclusively to the
  dedicated fixture. Guarded recovery then deleted the whole group, including
  VM, OS disk, IP, NIC, VNet and both NSGs. Independent queries verified group
  and resource absence and no remaining run secret. Local private bootstrap/key
  files were removed; unrelated retained Azure resources were untouched.
- The controller now fails closed on existing subnet/SQL-deny policies before
  publishing credentials, never overrides higher-priority managed rules,
  surfaces readiness diagnostics, and safely includes exclusively owned
  auto-attached subnet NSGs in cleanup. Lifecycle/security regressions:
  **20/20**, with error-level lint and shell/workflow syntax checks passing.
- **Still open:** Windows ARM64 live SQL coverage requires an approved reachable
  SQL fixture. Entra authentication remains independently blocked by Conditional
  Access. macOS feedback, support documentation, version stamping and RC gates
  remain separate. Usage/cost/recovery:
  [`scripts/README.md`](scripts/README.md#disposable-windows-arm64-sql-authentication).

### Windows ARM64 disposable Azure SQL SQL-auth validation (2026-12-05)

- `be1ad83` added a fresh managed Azure SQL SQL-auth target, independently
  checked for permitted public access, TLS 1.2 and SQL authentication. Local
  Azure CLI provisioning uses a private `secureString` parameter file;
  the runner uses a run-only secret, exact IPv4 firewall and Proxy TCP 1433.
  No runner Azure sign-in, existing target, or organizational policy is changed.
- [First PaaS run](https://github.com/microsoft/sqlsimtools/actions/runs/47559331959)
  successfully connected from native Windows ARM64. Native smoke reported
  44 passed / two failed / two capability skips: an explicit connection test
  hardcoded localhost/Windows authentication, and thread-scaling failed with
  diagnostics hidden. The performance helper also omitted the selected
  database. `8b8289d` fixes target/database routing in both suite counterparts
  and reports invocation/JSON failures without changing performance thresholds.
- [Corrected-target run](https://github.com/microsoft/sqlsimtools/actions/runs/47561722448)
  passed the formerly incorrect explicit connection test but hit the 35-minute
  job deadline while executing the three-thread output test. Full suites did
  not finish; the cancelled runner artifact still says `status=running`,
  `live_status=pending`, which must not be interpreted as a passing result.
- Inspection found a native connection-startup lost-notification race:
  completion changed the condition-variable predicate outside its mutex,
  and a failed final normal connection did not notify waiting peers.
  `4aa5790` shares a mutex-protected barrier across normal/replay workers and
  releases waiters after failed connections, cancellation and startup errors.
  Offline checks cover 500 concurrent startup races, a failed final connection,
  and cancellation. Both VS 2026 architectures build; unchanged local
  full/nested smoke passes **257/257**, with scale excluded, and local P2
  passes its unchanged 2.0x floor at 2.37x.
- Both completed PaaS attempts deleted their complete dedicated groups,
  server/database/firewall, run-only secrets and private parameter files.
  Independent Azure/resource/secret/file absence checks passed.
  Controller lifecycle checks: **25/25**; target/file-path regressions:
  **14/14**.
- [Barrier-fixed run](https://github.com/microsoft/sqlsimtools/actions/runs/47566503595)
  on `4aa5790` passed native startup race/failure/cancellation checks and P2
  at **3.98x** (n=1 141.593 s; n=4 142.281 s). The three-thread case now
  terminated instead of hanging, but reported one remote TCP reset
  (**08S01**, communication link failure). Smoke: 45 passed / one failed /
  two capability skips; full and Python live suites did not proceed.
  Its target, run secret and private parameters were independently verified
  deleted. `9c98992` retains all failed smoke output and requires four
  simultaneous successful connections during the existing five-minute
  bootstrap window. Actual tests and thresholds are not retried or weakened;
  a fresh full-suite attempt was dispatched.
- [Readiness attempt](https://github.com/microsoft/sqlsimtools/actions/runs/47568345381)
  was cancelled by the controller after a GitHub status lookup returned
  HTTP 502 before publishing runner network evidence. No live-suite result
  exists for that attempt; target and credential deletion was independently
  verified. `de69ae3` adds three-attempt retries for transient read-only
  GitHub failures, bounded completion polling using the actual conclusion,
  and independent secret cleanup even if workflow inspection fails.
  Permanent permission failures still fail closed, with no broad ingress.
  Controller regressions now pass **29/29**.
- [Latest corrected run](https://github.com/microsoft/sqlsimtools/actions/runs/47569682032)
  on `de69ae37883e5ea55e2125d85f07af3bdb545f35` completed with **failure**,
  not a monitoring failure. Native ARM64 architecture/driver proof,
  startup race/failure/cancellation checks, replay parser/storage checks,
  replay CLI **19/19**, file paths/target routing **14/14**, and native Python
  unit **31/31** passed. ODBC was 18.7.1.1; Python 3.11.9 used the published
  `mssql-python==1.19.0` ARM64 wheel.
- Four-connection bootstrap recovered from one logged 08S01 connection reset.
  The previously hanging three-thread output case then passed, as did the
  unchanged P2 floor at **3.68x** (n=1 153.379 s; n=4 166.880 s).
  Native smoke finished **45 passed / one failed / two capability skips**:
  the basic workload-file case encountered another 08S01 remote TCP reset.
  The same workload with query statistics passed next. This is intermittent
  SQL/network connection failure, not proven CPU/capacity exhaustion or passing
  full validation. Native full stopped after smoke; Python live smoke/full
  did not run. The failed artifact's `live_status=pending` is not acceptance.
- **Teardown verified:** all five PaaS attempts' dedicated resource groups,
  resources, run-only GitHub SQL secrets and private parameter files are absent,
  independently checked after the final run. Unrelated retained Azure resources
  were untouched; no permanent runner, release, tag, PR or merge was created.
- **Remaining blocker:** diagnose the intermittent hosted-runner/Azure SQL TCP
  resets with focused transport/server evidence before another full live run.
  Do not retry failing tests, waive thresholds or infer a capacity cause.
  Entra/OIDC approval, real-Mac feedback, support documentation, version
  stamping and RC validation remain separate.

### Explicit Windows ARM64 ODBC recovery experiment (2026-12-06)

- `1e7242a` adds opt-in `-RetryCount 3 -RetryDelay 5` to the ephemeral
  SQL-auth controller, native ARM64 runner and Windows smoke/full suites.
  Bash counterparts use `--retry-count 3 --retry-delay 5`. Defaults, test
  counts and performance thresholds are unchanged; failed tests are not rerun.
  Controller forwarding/evidence/cleanup checks pass **31/31**, file-path
  and nested-smoke forwarding checks **14/14**, and local full/nested smoke
  with explicit recovery passes **257/257**, with scale excluded.
- [Actual recovery run](https://github.com/microsoft/sqlsimtools/actions/runs/47707120701)
  tested source `1e7242ac6b5d3433ed1fc52562d2355f5298dbac`.
  Runner JSON and native readiness JSON confirm retry count **3** and delay
  **5 seconds**; both full and nested smoke print the settings. Clean native
  architecture/driver and offline regression checks passed.
- Native smoke: **43 passed / three failed / two capability skips**.
  The failures were multi-threaded output, workload with query statistics,
  and P2 (n=1 197.675 s; n=4 invocation failed). Remote TCP resets
  (**08S01**) persisted, including connection failures despite the explicit
  ODBC settings. This experiment does not prove recovery of initial login
  failures or replay of failed commands; it does not resolve the live gate.
  Native full stopped after smoke and Python live suites did not run.
- The preceding unchanged retry
  [47703330985](https://github.com/microsoft/sqlsimtools/actions/runs/47703330985)
  had 41 passed / five failed / two skips; different fixtures/runs mean this
  comparison alone does not establish a recovery improvement.
- Complete dedicated target/resources, run SQL secret and private parameter
  file were independently verified absent after the recovery run. No permanent
  credentials or runner remain. Further work needs focused driver/connection/
  transport evidence; Entra and macOS gates remain separate.

### Same-target native x64/ARM64 connection diagnostics (2026-12-06)

- Source `4ccc337` adds `-CompareArchitectures` to the disposable
  `AzureSqlSqlAuth` controller. Native `windows-11-arm` and
  `windows-2025-vs2026` execute sequentially against the same new database.
  Both used VS 18.12.12412.261, ODBC 18.7.1.1, and retry 3 / delay 5.
  This is a bounded diagnostic experiment, not a replacement live suite.
  Controller/safety checks passed 35/35; PowerShell syntax/lint and changed
  workflow validation passed, excluding only the validator's stale catalog
  warning for the existing Ubuntu 26.04 job.
- [Run 47714509217](https://github.com/microsoft/sqlsimtools/actions/runs/47714509217)
  completed 15 trials per architecture: five rounds each at 1, 3 and 25
  connections, 10 iterations of `SELECT * FROM sys.objects` per connection.
  ARM64 failures: 0/5, 4/5 and 2/5 respectively (**6/15**).
  Native x64 failures: 0/5, 2/5 and 1/5 (**3/15**).
  No trial timed out. Every failed trial reported one failed connection,
  zero failed query executions and 08S01; connected workers completed their
  iterations. A global "Starting execution" message is not proof that every
  worker successfully logged in.
- The issue is reproducible on native x64 and therefore not ARM64-exclusive.
  This does not distinguish sqlsim/shared driver behavior from the target or
  network path. Neither NIC control-packet trace contained a RST-filter event;
  tracing did not establish the reset sender or prove an on-wire RST.
  Collected one-minute CPU/worker averages were low, but metric delay/missing
  samples and averaging do not exclude transient service/network problems.
- Complete trial output, structured evidence, abbreviated TCP control-packet
  text and Azure metrics are retained privately. No raw ETL or ODBC
  credential/API traces were uploaded. Both exact runner IPv4 firewall rules
  were removed with the owned fixture. Resource-group/resource absence,
  run-only GitHub secret absence and private parameter-file absence were
  independently verified.
- Receipt status `diagnostics_completed` means the comparison/tracing finished,
  not that all trials or the live release gate passed. Native ARM64 full and
  Python live suites remain unvalidated; Entra/OIDC and macOS gates remain
  separate. No additional full-suite rerun or release was started.

### Local Entra release validation decision (2026-12-07)

- Maintainer decision: **use local Entra validation for 1.1.0 sign-off**;
  investigate GitHub-hosted Entra/OIDC separately in the
  [backlog](BACKLOG.md#testing-and-validation). Repairing that automation is not
  a release prerequisite, and this decision does not change tenant policies.
- Subsequent maintainer decision: **defer the native local connection
  investigation beyond 1.1.0** in
  [#52](https://github.com/microsoft/sqlsimtools/issues/52). This is not a release
  blocker; native local full-suite coverage remains incomplete, not passed.
- Both engines passed the focused local Windows x64 token query recorded in
  driver validation above. Python used an isolated 1.19.0 environment, removed
  afterward; the system Python/driver and repository code were unchanged.
- Subsequent authorized suites used disposable **GP_Gen5_2 / provisioned
  2-vCore / 32-GiB** databases, not the existing application/testing database.
  Local Windows x64, signed-in user access tokens over stdin, ODBC **18.7.1.1**
  and isolated Python **3.13.17 / mssql-python 1.19.0**. Final attempt used an
  explicit TCP endpoint; the shared server retained its original **Default**
  connection policy, not a verified Redirect setting.
- **sqlpysim passed:** smoke **52 passed / zero failed / one raw-connection-string
  secret-transport skip**; full **91 passed / zero failed / two skips**
  (local-default integrated authentication and raw connection strings).
- **Native local full suite incomplete (investigation deferred):** final smoke **44 passed / two failed /
  two capability skips**. P2's single-thread run connected successfully, then
  reported **2,344 `08S01` communication-link errors**; the duration case also
  exited 1. `-StopOnError` prevented the remaining full suite from running.
  Earlier attempts passed native smoke **46/0/two skips**, including P2 at
  **3.76x** and **4.20x**, but stopped later; those are not full-suite passes.
  No 1,024-thread scale tests were run on the shared local client.
- Both final focused active-cancellation probes passed with **two active
  cancellations**, zero errors and a five-second deadline (native **5.254 s**,
  below the nine-second total bound). A prior one-second test stopped during
  Entra login without active queries. The four PowerShell/Bash counterparts now
  allow Azure five seconds for startup, retain one second elsewhere, require
  two cancellations and preserve the less-than-four-second cleanup allowance.
  **59/59 focused Pester checks**, suite parity and both Bash syntax checks pass.
- Earlier failures are retained, not reclassified as successes: split-egress
  firewall denials, an initial-login timeout, communication-link loss and the
  corrected cancellation-test assumption. Two isolated Redirect fixtures also
  failed network readiness. The exact local network failure origin is unproven;
  no tenant-policy denial was observed in these local SQL tests.
- All **four owned databases** on the shared server and **two isolated resource
  groups** were independently verified absent after testing. Shared server
  firewall rules and Default routing were independently verified unchanged.
  Added exact-IP rules were database-scoped or on owned disposable servers only;
  no shared ingress was broadened. Run receipts and transcripts remain in
  session evidence, including `local-entra-suites-explicit-tcp-20261207`.
- Coverage is local **Windows x64 user-token** authentication, not hosted OIDC
  or ARM64 Entra. Source was `b7ea818` plus the then-uncommitted test correction;
  binaries still report `1.0.0`. Native transport investigation remains open
  as deferred #52, not a 1.1.0 prerequisite. Remaining agreed final-candidate
  checks remain separate; no release was created.
- The hosted failure occurred during Azure login, before SQL access.
  A read-only Graph lookup returned `Authentication_RequestFromUnsupportedUserRole`;
  the exact blocking policy is unverified. Standard workload-identity
  Conditional Access does not cover managed identities, per
  [Microsoft guidance](https://learn.microsoft.com/entra/identity/conditional-access/workload-identity).
  An authorized tenant reader must inspect the original sign-in rather than
  infer a fix from `AADSTS53003` alone.

### Full Windows ARM64 Redirect gate (2026-12-07 UTC)

- **Passed:** [run 47891678198](https://github.com/microsoft/sqlsimtools/actions/runs/47891678198),
  source `780450d`, native Windows ARM64 with clean VS 2026 x64/ARM64 builds.
  Fresh Azure SQL **GP_Gen5_2 / provisioned 2 vCores / 32 GiB**, verified
  **Redirect**, SQL authentication, `-retry 3 -retrydelay 5`; native ODBC
  **18.7.1.1**, Python 3.11 / published `mssql-python==1.19.0`.
- Native smoke **46 passed / zero failed / two capability skips**, P2 scaling
  **3.97x >= 2.0x**. Native full reported **243 passed / zero failed**, retaining
  existing smoke accounting and capability skips. Both 1,024-thread scale cases
  remained excluded by the existing harness; canonical live status is
  **`passed_scale_excluded`**, not unrestricted full-scale validation.
- Python smoke **52 passed / zero failed / one raw-connection-string
  secret-transport skip**; full **91 passed / zero failed / two skips**
  (local-default integrated authentication and raw connection strings).
  Unit **31/31**, replay CLI **19/19**, file paths **14/14**, and native
  barrier/parser/storage checks passed. Live execution took about 22 minutes.
- Earlier failed attempts drove test-harness fixes, not weaker engine gates:
  [47879405119](https://github.com/microsoft/sqlsimtools/actions/runs/47879405119)
  exposed a transient new-run artifacts-list 404 (`0b4a4f1`, narrowly bounded
  recovery);
  [47880649587](https://github.com/microsoft/sqlsimtools/actions/runs/47880649587)
  passed native full but exposed hardcoded-localhost Python smoke probes
  (`8681a0b`, configured target/auth and secure raw-string eligibility);
  [47885455253](https://github.com/microsoft/sqlsimtools/actions/runs/47885455253)
  passed Python smoke but exposed a full-suite local-default probe (`780450d`,
  configured target and local/integrated-only guards).
  PowerShell and Bash counterparts match; **51/51** controller/routing
  regressions, suite parity and Bash syntax checks pass.
- All four attempts' resource groups, run-only secrets and private parameter
  files were independently verified deleted. No engine code or live thresholds
  changed. This closes the ARM64 Azure SQL SQL-auth gate with the stated scale
  exclusions, not Entra/OIDC (`AADSTS53003` Conditional Access remains), other
  auth/platform coverage, real-Mac feedback, documentation, version stamping or
  RC/archive validation. No release/tag was created.

### Provisioned General Purpose follow-up (2026-12-07 UTC)

- **Hosted-runner routing diagnosis:** Proxy run
  [47868090187](https://github.com/microsoft/sqlsimtools/actions/runs/47868090187)
  failed native ARM64 **5/15** and x64 **4/15** trials. Independent .NET ODBC
  controls also failed **1/125 initial connections on each architecture** with
  `08S01`/native 10054. Successful controls' SQL-observed IPs matched the
  allowlist. This rules out a sqlsim-exclusive symptom, not every possible
  client/driver/network cause.
- **Redirect passed the focused comparison:** run
  [47871120422](https://github.com/microsoft/sqlsimtools/actions/runs/47871120422),
  source `517d618`, verified actual Redirect policy and backend-port traffic.
  Native **15/15 per architecture** and independent **5/5 25-connection controls
  per architecture** passed: **540 successful connections / 5,400 metadata
  query executions**, no trial errors/timeouts. Native code and matching
  ODBC18.7.1.1/GP provisioned settings were unchanged. A new control's invalid
  timeout keyword warning was corrected before this test; this did not change
  sqlsim. Fixtures/runner instances differ, so Proxy-path causation is not proven.
  Use explicit `-ConnectionPolicy Redirect` for subsequent hosted Azure SQL
  validation; retain Proxy as an opt-in comparison/compatibility default.
- Both fixtures' complete resource/secret/private-file teardown was verified.
  **46/46** controller checks and corrected control failure-capture checks pass.
  No full native/Python live release gate has been passed by this diagnostic.
  `-retry` is ODBC idle recovery, not an initial-login retry loop.
- **Local client follow-up:** native x64 source `4cc083b` (native code unchanged
  from the runner comparison), existing ODBC **18.7.1.1**, fresh verified
  **GP_Gen5_2 / 2 vCores / 32 GiB**, same SQL-auth/Proxy/query/retry settings.
  All **15/15** trials passed: five rounds at 1, 3 and 25 connections with
  10 iterations, **145 successful connections / 1,450 successful queries**,
  no failed connections, query failures or timeouts in the measured trials.
  Initial readiness was firewall-blocked by SQL egress differing from web
  egress; two exact SQL-reported IPs were allowed before successful readiness.
  Blocked probes included `08S01` and are retained separately, not counted as
  trials. No broad Azure-services rule, local driver changes or packet tracing
  were used. All temporary resources/private parameters were independently
  verified deleted. This did not reproduce the controlled runner symptom
  locally, but does not establish its cause or pass the outstanding full gate.
- User requested General Purpose provisioned compute, not serverless.
  `-ComputeModel Provisioned` selects **GP_Gen5_2**, 2 fixed vCores, 32 GiB
  and LRS backup, without auto-pause/minimum capacity. The controller verifies
  actual SKU/tier/family/capacity/objective and retains the database response.
  Default serverless behavior and full-suite thresholds are unchanged.
- Initial verification rejected Azure's valid `GP_Gen5_2` SKU spelling before
  dispatch; both preliminary fixtures were deleted. `7a3d0fc` accepts the
  valid base/full SKU representations while requiring the exact provisioned
  objective, and retains rejected metadata for diagnosis.
  [47736194626](https://github.com/microsoft/sqlsimtools/actions/runs/47736194626)
  completed ARM64 with 3/15 failures, then hit a fresh x64 artifact-archive
  HTTP 404. The controller cancelled x64 and deleted all owned resources.
  The same archive became downloadable later. `a7b994c` adds bounded recovery
  only for the exact just-listed archive, not arbitrary 404s or SQL failures.
  Controller/safety checks pass **42/42**; lint and whitespace checks pass.
- [Final paired run 47737708319](https://github.com/microsoft/sqlsimtools/actions/runs/47737708319)
  completed on `a7b994c`. Azure metadata confirms provisioned `GP_Gen5_2`,
  2 vCores, 34359738368-byte maximum size and null auto-pause/minimum capacity.
  Matching native VS 18.12.12412.261 / ODBC 18.7.1.1 hosts used retry 3 /
  delay 5. Native source is unchanged from the serverless experiment.
- ARM64: **3/15 failed trials**, distributed 0/5 at one connection, 2/5 at
  three and 1/5 at 25. x64: **3/15 failed trials**, distributed 0/5, 0/5
  and 3/5 respectively. No timeouts. All failed trials had 08S01 connection
  failures (three ARM64 connections, four x64); connected workers had zero
  query failures. Provisioned compute does not eliminate the symptom.
  Different fixtures/timing prevent a causal comparison of failure rates.
- Both NIC control traces again contained no RST-filter event; reset sender
  remains unknown. Database configuration, complete trial output, paired JSON,
  trace text and Azure metrics are retained privately. All four fixtures
  created during this request, run-only secrets and private parameter files
  were independently verified absent. This is completed diagnostic evidence,
  not a passing full native/Python live gate or a release authorization.

Build it one platform at a time. Each step is done when it passes against
`1.1.0` and the skill can start it by name.

| Step | Client platform | SQL target | Authentication | Prerequisite |
| --- | --- | --- | --- | --- |
| 1 | Ubuntu x64 | SQL Server 2025 container on the runner | SQL authentication with a password generated for each run | None. Uses public runners and the public image, with no repository secrets. |
| 2 | Windows x64 | SQL Server 2025 installed on the runner | Windows integrated (`-E`) and SQL authentication | Confirm that an unattended install fits within the job time. This step also runs Studio's live suites; see below. |
| 3 | Ubuntu x64 and Windows x64 | Azure SQL Database free tier | Access token through GitHub OIDC federation, and SQL authentication | An Azure subscription, a free tier database that pauses at its monthly limit, an Entra app or user-assigned managed identity with a federated credential for GitHub, and firewall access for runners. The database pauses after 15 idle minutes, so the first login can be slow; warm up with a retry. |
| 4 | Azure VM with a managed identity (Windows x64, Ubuntu x64, or both) | Azure SQL Database | Managed identity (`-A ActiveDirectoryMsi`), system-assigned and user-assigned | Step 3, a VM, and a database user for each identity. Choose between an ephemeral self-hosted runner on the VM, restricted to this workflow, and a hosted job that starts the VM, runs the suites through Run Command, and deallocates it. |
| 5 | Windows ARM64, Ubuntu ARM64, macOS ARM64 | Azure SQL Database | Access token | Step 3. macOS runners cannot run Docker, and a supported ARM64 SQL Server image is not confirmed. macOS stays Private Preview. |
| 6 | Release gate | All built steps | All built steps | Require a green full run on the release-candidate commit before tagging. Update the `sqlsimtools-release` skill. |

### Step 1: Ubuntu x64

One pull request from `feat/live-validation`, branched from `main`:

1. **Workflow.** Add `.github/workflows/live-validation.yml` with only an
   Ubuntu x64 job on `ubuntu-24.04` and `contents: read` permission. The job:
   - checks out the requested ref;
   - generates an `sa` password, masks it in the log, and writes it to a file
     readable only by the job;
   - starts the pinned `mcr.microsoft.com/mssql/server:2025-CU11-ubuntu-24.04`
     image as Developer edition and waits until `SELECT 1` succeeds;
   - creates a test database;
   - installs ODBC Driver 18 the same way as sqlsim CI, builds sqlsim with
     `build-linux.sh`, and installs sqlpysim's requirements;
   - runs the requested Bash suites with `--password-file`; the full sqlsim
     suite includes the 1024-thread tests.

   Pin a CU tag rather than `2025-latest`, so a passing run records exactly
   which build it tested. Move to a newer CU deliberately.
2. **Skill.** Add `.github/skills/sqlsimtools-live-test/SKILL.md`. It maps a
   request to `gh workflow run live-validation.yml` inputs, watches the run,
   downloads the logs, and reports pass/fail counts and the tested commit.
3. **Documentation.** Add the workflow to the CI table in
   `.github/copilot-instructions.md` and describe it in `BUILDING.md`.
4. **Develop before merging.** The registered workflow can already be
   dispatched from `feat/live-validation`; keep it dispatch-only. No temporary
   push trigger or default-branch merge is needed for these validation runs.
5. **Done when.** After integration, push `1.1.0` to `origin` and ask the skill
   to "run Ubuntu x64 full" against `1.1.0`. A green run completes step 1 and
   the Ubuntu x64 driver validation item above. The current run is not green:
   smoke and sqlpysim suites pass, but the two 1024-thread sqlsim tests fail
   against the co-located container. Do not count a run using `--skip-scale` as
   full validation; resolve or explicitly rescope the scale target first.

Windows x64 follows as the next pull request: it adds a job and a platform
choice to the same workflow.

**Studio:** existing CI already runs Studio's offline checks on every Studio
change: startup and security smoke, the 75 offline validation tests, and the
Playwright interface, configuration, and responsive-layout tests. Hosted
runners have no SQL Server, so the live suites are manual today. Step 2 runs
them against the runner's SQL Server 2025:

- `smoke-test.ps1` with sqlsim and sqlpysim workloads, plus the Query Store
  before/after check against a database the job creates with Query Store
  enabled.
- `full-test-suite.ps1` with all sections, including the live connection
  failure, workload failure, and lifecycle tests.
- `gui-smoke-test.ps1`, which drives the packaged Studio in a browser through
  Playwright, including replay and Query Store. It uses Windows integrated
  authentication only, which is another reason it belongs in step 2.

These live suites are Windows-only today. Linux Studio is Private Preview, and
its `smoke-test-linux.sh` checks startup only.

**Why managed identity needs an Azure VM:** `-A ActiveDirectoryMsi` makes the
ODBC driver request a token from the Azure Instance Metadata Service, a local
endpoint that exists only on Azure resources (and, from ODBC Driver 18.3, on
Azure Arc and Cloud Shell). GitHub-hosted runners are not Azure resources and
have no such endpoint, so the login would wait until it timed out. A hosted
runner can sign in as a managed identity through OIDC and pass the token with
`-T`, but that tests the token path, not `ActiveDirectoryMsi`. GitHub warns
that self-hosted runners in public repositories can run untrusted code. If step
4 uses one, register it only for this maintainer-dispatched workflow and make
it ephemeral.

These checks stay manual: interactive Microsoft Entra (`-A`), Kerberos `-E` on
Linux, and the human acceptance checklist in
`sqlsimstudio/MANUAL-TEST.md`, which records screenshots and other evidence
against AdventureWorksLT.

## Shared examples

- [x] Establish a canonical top-level `examples/` location for reusable inputs:
  - `examples/sql/`: SQL scripts.
  - `examples/workload/`: JSON workload definitions.
  - `examples/replay/`: replay captures and related input files.
- [x] Keep PowerShell examples for invoking each engine in its respective
  folder: [sqlsim/examples/powershell/](sqlsim/examples/powershell/) and
  [sqlpysim/examples/powershell/](sqlpysim/examples/powershell/).
  These runners should reference the shared inputs rather than duplicate them.
- [x] Update affected documentation, scripts, workload-relative paths, tests,
  and release packaging when relocating inputs. Keep each released tool
  self-contained with the applicable examples, and identify engine-specific
  inputs such as native-only replay examples.

Implemented in the [shared catalog](examples/README.md). Local offline
validation passed: both native architecture builds, five shared-input/converter
tests, Windows overlay tests (14), Linux overlay tests (5), and Replay browser
preflight (1). A locally assembled and extracted Windows bundle passed package
layout validation, Studio startup, and all 90 offline Studio checks (eight
live-only skips). This is not a stamped 1.1.0 RC or a new live SQL validation.

## Tutorials

- [x] Create step-by-step tutorials for sqlsim, sqlpysim, and Studio, covering
  setup, authentication, running a first workload, and interpreting results.
- [x] Link to the shared SQL, JSON workload, and replay examples rather than
  maintain separate tutorial copies; link to tool-specific PowerShell runners
  where applicable.
- [ ] Verify tutorial steps against the final 1.1.0 candidate and link them
  from the relevant getting-started documentation.

The [tutorial index](tutorials/README.md) is linked from getting-started
documentation. The guides now include progressive workload/measurement labs,
diagnostics, cancellation, and seven real Studio screenshots with annotated
configuration, replay, and historical comparison examples. All 29 PowerShell
blocks passed offline syntax checks; 51 local links/anchors and all seven PNGs
were checked. Offline conversion preserved two groups, three connections, and
52 planned executions; the historical comparison report generated successfully.
Screenshot capture verified UI counts without running SQL. Live walkthroughs
against the final stamped candidate remain pending.

## Futures

These are future directions, not committed 1.1.0 features or release blockers:

- **TPC simulation benchmarks:** TPC-inspired transactional and analytical
  workloads using original schemas and scenarios, reporting their own measured
  results without claiming official TPC compliance or certified scores.
- **Bulk load simulation:** simulate bulk data-loading workloads and measure
  throughput and resource usage.
- **Vector search simulation:** simulate vector search workloads and measure
  query latency and throughput under concurrency.

Related workload ideas remain tracked in [BACKLOG.md](BACKLOG.md).

## From plan to release

1. **Set scope.** Pick the backward-compatible change users should upgrade
   for. Put accepted issues in a `1.1.0` milestone, give each an owner and
   acceptance check, then set a target date. Keep the CLI, JSON output, and
   existing workload files compatible with 1.0.
2. **Fix and validate #40 early.** Use a focused dependency PR. Require a
   successful transitive NuGet audit with both named advisories absent;
   confirm the patched dependency in the release build, run Studio's packaged
   startup/offline checks, and capture a real Query Store before/after result
   on an authorized test database. Proposed future policy: high/critical
   findings block a release; moderate findings require an explicit
   disposition. An unavailable audit feed is not a clean audit. The
   dependency remediation in #40 is implemented; automatic audit enforcement
   is deferred beyond 1.1.0 in [#54](https://github.com/microsoft/sqlsimtools/issues/54)
   per the 2026-12-09 maintainer decision and is not a release blocker.
   A fresh transitive NuGet audit and final packaged-dependency inspection
   remain required for the final RC; an unavailable audit feed is unresolved
   validation, not a clean audit.
3. **Validate the complete candidate.** After scoped changes land, update the
   five in-tree version declarations and release notes. Dry-run `1.1.0-rc1`,
   inspect all five public archives, run the on-demand live validation for
   every platform built so far on the release-candidate commit, and complete
   the manual checks it cannot cover. Tag the same tested commit only after the
   checks pass. Do not alter published 1.0.0 assets.
4. **Validate Homebrew release delivery.** The 2026-12-14 decision above
   removes waiting for tester replies. Require the new macOS release/bottle
   jobs to pass on the final candidate and inspect the four staged macOS
   assets. Keep human desktop/quarantine/Safari coverage explicitly unverified.
   After publication, follow the versioned public installation instructions
   without a seeded cache; do not treat an unpublished URL as tested.

**When to reconsider 1.0.1:** no affected Studio call path has been confirmed.
If new evidence shows exposure in the shipped app, or the 1.1 schedule slips
enough to leave 1.0.0 users waiting for the dependency fix, reassess a focused
security patch independently of feature scope.

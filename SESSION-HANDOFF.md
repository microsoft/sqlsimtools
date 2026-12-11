# Session handoff: 1.1.0 and sqlsim Studio

Updated: 2026-12-11 UTC (December 10 evening locally). Current work is on
`1.1.0` in `microsoft/sqlsimtools`, tracking `origin/1.1.0`.
The website and walkthrough refresh described below is being committed and
pushed with this handoff, following base commit `b49250e`.
This is a portable conversation handoff, not a full chat transcript.
Private session files, credentials, connection history, browser bootstrap
URLs, binaries, virtual environments, and local test captures are not included.

## Resume on another computer

```powershell
git fetch origin
git switch 1.1.0
git pull --ff-only origin 1.1.0
```

Ask the next agent to read this file and the repository instructions before
continuing. The user has not requested a release, tag, pull request, or merge.
Do not commit to `main`.

## Current work: 1.1.0 landing page and Studio walkthrough

The user requested saving the current conversation context and committing and
pushing the completed work so it can continue on another computer. This file is
the Git-portable continuation record. The original chat is retained by the local
chat host; Git does not transfer native chat history, session-local recordings,
settings, build outputs, or private files. A separate readable conversation
export is kept outside the repository, not published with these changes.

### Landing page decisions to preserve

- Preview [`docs/index.html`](docs/index.html) locally. The deployed
  <https://microsoft.github.io/sqlsimtools/> still reflects `main`, not this
  release branch. Do not deploy or merge automatically.
- "What's new in 1.1.0" is a compact banner with six actual circular links on
  one row, with small fonts, bevelled/raised button edges, pressed states, and
  keyboard focus indicators. There must be no horizontal scrolling.
- Final circle labels: **macOS ARM64**, **Live A/B**, **Runtime duration**,
  **Larger replays**, **New tutorials**, and **Updated driver support**.
  Tutorials and updated driver support are separate features.
- Keep the release-notes link. Do not restore "coming soon", RC labels,
  "whole-run deadlines", or "runtime limits" in this feature banner.
- The user explicitly intends macOS ARM64/Homebrew to be supported in 1.1.0.
  It is included in the landing-page platform coverage and structured metadata.
  This wording does not establish that real-Mac release acceptance has passed.
- The stable download button/version intentionally remains at **1.0.0** until
  the final release update. No 1.1.0 tag or release was created by this work.

### Refreshed media and XEvent replay

- Replaced the outdated poster and GIF with screenshots of the current
  locally built Studio 1.1.0, using isolated preferences, local integrated
  authentication, and read-only sample SQL. No reporter data or private captures
  were used.
- The walkthrough covers system light/dark appearance, an accent theme,
  runtime duration, live monitoring/results, Live A/B setup and measurements,
  and XEvent replay. Both A/B sources deliberately use the same local test
  target; the displayed differences are not a benchmark.
- The replay chapter shows loading converted XML, reviewing SQL/event/SPID
  summaries, choosing load stress or session order, enabling per-query
  diagnostics, running a replay, and viewing original-versus-replay results.
  It uses [`replay-comparison.xml`](sqlsimstudio/gui-tests/fixtures/replay-comparison.xml),
  a source-only read-only sample fixture, not a private capture.
- Studio accepts converted replay **XML**, not raw `.xel`. The page links to
  the required conversion step. Maximum runtime is cleared for replay because
  the engine does not support that option in replay mode.
- Preserve the canonical/mirrored pairs:
  [`assets/sqlsimstudio-demo.gif`](assets/sqlsimstudio-demo.gif) and
  [`docs/assets/sqlsimstudio-demo.gif`](docs/assets/sqlsimstudio-demo.gif);
  [`assets/sqlsimstudio-blog-hero.png`](assets/sqlsimstudio-blog-hero.png) and
  [`docs/assets/sqlsimstudio-blog-hero.png`](docs/assets/sqlsimstudio-blog-hero.png).
- Final GIF: **17 frames, 1440 x 900, 47.2-second loop, 1,273,288 bytes**.
  Poster: **162,124 bytes**. Mirror SHA-256 hashes match.
- [`capture-demo.cjs`](sqlsimstudio/gui-tests/capture-demo.cjs) now captures real
  current UI interactions only; the old fabricated terminal/plugin/skill
  scenes were removed. It dry-runs/asserts the scenario before recording,
  refuses a nonempty frame directory, isolates settings, and shuts down its
  owned Studio instance.
- [`assemble-demo-gif.py`](sqlsimstudio/gui-tests/assemble-demo-gif.py) reads
  frame order/timing from `frames.json` instead of assuming a fixed frame list.
  See [`assets/README.md`](assets/README.md#rebuilding-the-studio-demo-gif) for
  the current reproduction steps. Native sqlsim and Studio must be built with
  their own repository build scripts first.
- Optional WebM recording produces two chapters, each under a minute. Their
  verified durations were **55.56 seconds** (general) and **50.04 seconds**
  (replay). These recordings and the one-command recording launcher are local
  session artifacts; they are not required to preview the committed GIF.

### Validation completed for this work

- Native Windows x64/ARM64 builds and Studio win-x64 build passed. ARM64
  cross-compilation is not native execution coverage.
- Both the dry run and recorded run asserted **40 query executions**, **60 per
  Live A/B source**, and **4 replay events across 2 captured sessions**, all
  with **zero errors**. Replay produced three populated original-versus-replay
  comparison rows. This is focused media validation, not a fresh full release
  or cross-platform test matrix.
- Inspected actual replay screenshots and corrected scrolling so the mode
  selector and diagnostics checkbox are visible, not hidden under the footer.
- All 17 GIF frames decoded with the expected order, dimensions, and timings;
  both WebMs played to completion in Edge.
- Landing-page Play/Stop restored the poster correctly. Six circles stayed
  circular, on one line, without clipped text or horizontal overflow at
  1280/900/700/390-pixel widths. Light/dark bevel styles were checked; final
  replay-caption changes were rechecked at desktop and phone widths.
- Capture JavaScript syntax and `git diff --check` passed. No dependencies
  were added. Task-owned browser/Studio capture processes were cleaned up.

### Release status and next-computer continuation

[`RELEASE-PLAN-1.1.0.md`](RELEASE-PLAN-1.1.0.md#current-candidate-2026-12-09) is the
release authority. The earlier raw-temporal experiment below is historical:
its fix and regressions are already merged into `1.1.0` through PR #55
(`b8e9110`), and the reporter confirmed the expected successful replay.
Do not treat the old experiment's branch/state or waiting-on-capture notes as
current instructions.

Versions are stamped 1.1.0 and prior RC packaging evidence is recorded in the
release plan. Real-Mac acceptance, final sign-off, and an exact-final-commit RC
dry run still gate the release; this website task did not satisfy those gates.
Issues #52 and #54 remain deferred beyond 1.1.0 as recorded there. Read the
current candidate section before continuing release preparation, and do not
tag, merge, publish, or provision infrastructure without a new request.

## Historical replay investigation notes

Everything below preserves earlier investigation context and may describe
superseded branch state. Use the current section and release plan above first.

## Private raw-temporal replay experiment (2026-12-09)

### Reporter confirmation and PR preparation

- John confirmed candidate `903ec64` in
  https://github.com/microsoft/sqlsimtools/issues/53#issuecomment-7564135310.
  The privately supplied detailed JSON was independently parsed: fast mode,
  one iteration, two captured sessions, 7,372/7,372 successful events, zero
  errors/aborts/warnings. Per-query execution/failure totals reconcile, and
  all ten metadata calls are retained. SQL Server version: 17.0.5045.3.
  The JSON alone does not establish database-state equivalence.
- The candidate is now publicly available as a non-Latest experimental
  prerelease, after successful same-commit release dry run 48367561863:
  https://github.com/microsoft/sqlsimtools/releases/tag/issue53-raw-temporal-903ec64.
  Its build-time "private"/not-pushed receipt describes its original preparation
  state, not current availability. The stable release is unchanged.
- The current follow-up adds wholly synthetic temporal fixtures to both
  Windows and Linux full suites (four new checks); no reporter input is added
  to Git. The user requested a PR into `1.1.0` and will perform the merge.
  Do not merge or close #53 automatically.
- Follow-up validation: Windows full suite **261/261** with `-SkipScale`,
  including all four new checks; the new positive fixture produces four
  failures with the unchanged rollback binary. Native Ubuntu build and parser
  regressions (including the new fixture) pass, as do Bash syntax, PowerShell
  analyzer error checks and suite-inventory parity. Linux live full-suite
  execution was not performed on this host; no Linux SQL authentication was
  configured. The engine sources are unchanged from the tested candidate.

This section supersedes the older "waiting on raw capture" status below.
The user authorized a reversible fix and a private Windows test build, not a
merge, tag, public release, or public upload of the reporter's files.

- Base/rollback commit: `d59579bec33032a6fd2c8de33673a8d6071d31c8`.
  The experiment is a separate local branch; `1.1.0` is unchanged. Switch
  back with `git switch 1.1.0`; there is nothing to revert on that branch.
- The new raw capture contains 7,376 events and 7,368 RPCs with raw payloads.
  Independent inspection found 6,701 `datetime2(0)` values with zero raw
  fractions. Displayed fractions differ for 6,699; 2,841 ten-digit display
  values explain the reported conversion-error total. Successful truncation
  is not proof of faithful replay.
- The isolated fix validates the trace-RPC envelope and recovers exact
  `datetime2(0..7)` values, including NULL, by RPC argument position before
  named-argument reordering. SQL/declarations, chronological handle resolution,
  parameter lifetime and result-consumption accounting are preserved.
  Other types retain their text path; invalid raw records fail explicitly.
- Raw data participates in memory accounting and private spool serialization
  and is released after normalization. Parser checks cover exact seven-digit
  fractions, NULLs, named argument order, bad framing/scale/ranges, text-only
  compatibility and forced spill. The complete supplied input parses in RAM
  and at a 1 MiB disk-backed budget without executing its SQL.
- Windows x64 validation passed the full suite **257/257** with `-SkipScale`.
  Actual typed-RPC capture checks passed **64 fast / 88 stress**; a derived
  malformed-display fixture passed **2 fast / 4 stress**. The unchanged
  rollback build fails that same fixture with the expected conversion error.
  The original controlled capture is kept unmodified.
- This host's VS2026 has only x64 tools; installed VS2022 has x64 and ARM64.
  A separate, ignored source worktree uses a host-only build-script selection
  adjustment to select VS2022 for both architectures. The repository build
  script is not changed. Exact-base rollback binaries were built and saved.
  ARM64 cross-compilation is not native execution coverage.
- Local private delivery is staged under `release\private-issue53\`, with
  the candidate ZIP, source/base provenance, SHA-256 receipts, side-by-side
  instructions, and an exact-base x64 rollback executable. It is not an
  official version-stamped release. Consult its receipt for the exact build
  and test results. No credentials or reporter traces belong in this ZIP.
- **Still open:** full original HammerDB replay and database-effect comparison
  on an isolated restored fixture. The prior fixture/backup is on the other
  computer; no original business workload was executed on this computer.
  Give the private candidate to the reporter through an approved private
  channel, retain original raw XEL/XML, and do not close #53 on parser or
  zero-error counts alone.

## Earlier priority: replay issue #53 (2026-12-09 UTC)

This section supersedes older pending-status statements below for this issue.
The user requested committing/pushing the current work and preserving the
conversation so work can continue on another computer.

### Implemented and validated

- [Issue #53](https://github.com/microsoft/sqlsimtools/issues/53) concerns
  captured prepared RPC replay. `84c15d0` implemented prepared-handle lifecycle
  normalization; `63cda61` restores XEvent timestamp order before resolving
  handles. File-buffer order can differ from execution order within a session.
- The change saved with this handoff also routes direct `sp_executesql` RPCs
  through the shared declaration-preserving normalization in
  [`sqlsim/src/xel_replay.cpp`](sqlsim/src/xel_replay.cpp). It fixes arbitrary
  parameter names, repeated references, and reordered named assignments without
  rewriting names inside quoted SQL/comments or rounding decimal literals.
  Four isolated failures from the supplied capture now pass 4/4.
- Windows x64 and ARM64 builds passed. This is cross-compilation, not a new
  native ARM64 execution claim. Native Ubuntu build/parser checks passed.
  The complete Windows suite passed **259/259**, including a nonempty
  original/replay XEvent comparison: 14 events each, 8/8 query shapes matched.
- [`sqlsim/replay/test-prepared-xevent.ps1`](sqlsim/replay/test-prepared-xevent.ps1)
  now captures 22 actual RPC events, including direct `sp_executesql` with
  arbitrary names. Its exact-outcome checks passed **44/44 fast** and
  **56/56 stress**, with zero errors and verified owned-session cleanup.
  Synthetic parser regressions cover RAM and forced-spill storage.

### Full reporter workload is NOT green

The supplied backup was verified and restored to a new, isolated HammerDB
database using backup set 11. Both complete traces were then executed with the
corrected local build on SQL Server 2025, version 17.0.5065.9:

| Capture | Attempted | Successful | Failed |
|---|---:|---:|---:|
| Small | 16,303 | 10,555 | 5,748 |
| Large | 321,327 | 211,164 | 110,163 |

- Prepared-handle resolution succeeds for both complete inputs, including
  preparation at a 16 MiB parser budget. Small input has 16,502 total events,
  of which 199 are skipped; large input has 321,327 total/replayable events.
- Remaining failures include malformed temporal literals already present in
  the original XEvent statement rendering, not introduced by XML export.
  The small capture has 5,722 such failing events; the large diagnosis
  accounts for 110,133 temporal events plus 30 other failures.
- The restricted test login deliberately could not run server monitoring or
  capture-control SQL. Do not grant broad privileges merely to make replay
  green. The large trace also contains a syntax failure already present in
  its original results. Keep these distinctions separate from replay defects.
- Both supplied XML exports have empty `data_stream` fields for every RPC.
  The original small XEL was independently checked with the same result.
  Do not guess the original typed values or truncate fractional seconds to
  manufacture successful execution. The precise upstream source of the
  malformed rendering is not established.

### Waiting on a small raw-RPC capture

- The authoritative, updated instructions are in
  [this issue comment](https://github.com/microsoft/sqlsimtools/issues/53#issuecomment-7538092954).
  They retain login/logout, RPC, and SQL-batch events; enable
  `collect_data_stream=(1)` on `rpc_completed`; preserve sequence/causality;
  and check dropped counters before stopping and nonempty raw data afterward.
- All four events use the application name observed in the supplied capture,
  with a live-name preflight. There is no database predicate that would omit
  setup before switching to HammerDB. Fresh connections, a fresh file prefix,
  and a short one-user workload are requested. Raw XEL must be shared privately.
  No new database backup is needed.
- The revised event-file capture and verification queries were exercised
  locally: one synthetic RPC, one saved RPC with nonempty raw data, zero
  dropped events/buffers, and owned-session/file cleanup. Do not assume raw
  data text starts with `0x`; test for nonempty content.
- If an earlier diagnostic capture already exists, inspect it before asking
  for another run solely because the instructions were refined.
- Next: obtain the diagnostic privately, inspect the original typed temporal
  bytes, and choose a faithful repair with a real temporal RPC regression.
  Native replay does not yet decode this raw stream. Do not close #53 or
  describe complete HammerDB replay as fixed.

### Published build, private evidence, and local cleanup

- The earlier downloadable test executable is
  [CI artifact 16230952689](https://github.com/microsoft/sqlsimtools/actions/runs/48190541285/artifacts/16230952689),
  built from `63cda61`. It contains the ordering fix, **not** the newer named
  `sp_executesql` fix saved with this handoff. GitHub sign-in is required;
  the artifact expires December 22, 2026. A push alone does not publish an
  updated executable or an official release.
- The restored HammerDB remains ONLINE on the original computer. Temporary
  SQL user/login, encrypted replay credential, and owned backup/XEL staging
  copies were removed. All owned diagnostic XEvent sessions were removed.
  Original input files were not changed.
- Original backups, traces, detailed replay JSON, and the private conversation
  export are **not in Git** and will not appear after pulling on another
  computer. Transfer only needed private inputs through an approved private
  channel. Never commit or publicly attach them.
- Read this handoff after pulling `1.1.0`; rebuild through the tool's own
  scripts if a new executable is needed. No tag, release, merge, or PR was
  requested. Final version stamping, stamped RC validation, and human Mac
  acceptance remain separate release gates.

## Ubuntu runner and scale follow-up (2026-12-04)

- `1.1.0` includes `3498438`: native Bash/PowerShell full suites retain
  complete failed-command output instead of hiding/truncating it.
- The operational dispatch-only workflow and maintainer skill are pushed on
  `feat/live-validation` through `929393d`, not merged into `1.1.0` or `main`.
  The registered workflow can be dispatched from that branch before merging.
- [Latest all-tools validation](https://github.com/microsoft/sqlsimtools/actions/runs/47407841947)
  tested source `3498438` on Ubuntu x64 / SQL Server 2025. Native smoke:
  65 passed / one replay capability skip; native full: 208 passed / two
  1024-connection failures. Published `mssql-python==1.19.0`: unit 31 passed,
  smoke 53 passed, full 93 passed / one Kerberos capability skip.
- [Scale diagnostics](https://github.com/microsoft/sqlsimtools/actions/runs/47406798868)
  exposed pre-login TCP resets/timeouts, SQL CPU near four-core saturation,
  and substantial `THREADPOOL` waits. A
  [2048-worker experiment](https://github.com/microsoft/sqlsimtools/actions/runs/47407834589)
  still failed both 1024-connection cases; that setting was removed.
  Authentication, encryption, and test thresholds were not weakened.
- The hosted fixture did not resolve the scale gate. The subsequent authorized
  Azure VM validation below passed the unchanged gate; the hosted workflow
  still needs separate integration of a suitable target.
- Full evidence, dispatch syntax, and the corrected bootstrap guidance are in
  [RELEASE-PLAN-1.1.0.md](RELEASE-PLAN-1.1.0.md#scale-diagnostic-evidence-2026-12-04).

## On-demand Azure validation (2026-12-05 UTC)

- The user authorized a dedicated 16-vCPU / 64-GiB Ubuntu 24.04 VM after cost
  disclosure. [`scripts/azure-live-validation.ps1`](scripts/azure-live-validation.ps1)
  ran source `ba27152fd7fe88a2b8d190173b3da8129252a411` against SQL Server
  2025 CU11 using `-Action Run -Transport RunCommand`. SSH routing was unreliable;
  Run Command required no public ingress and uploaded private Blob artifacts
  through the VM's container-scoped managed identity.
- Native smoke: 65 passed / one replay capability skip. Native full: 210/210,
  no skips, including both unchanged 1024-connection direct/prepared cases.
  Python unit: 31/31; smoke: 53/53; full: 93 passed / one Kerberos capability
  skip. Published `mssql-python` was 1.19.0, Python 3.12.3, and ODBC package
  18.7.2.1-1. Automatic worker configuration was unchanged.
- All five suite exits and the guest exit were zero. Artifacts downloaded and
  VM deallocation was independently verified. Compute is stopped; retained
  disk, public IP, and Blob storage costs remain. No resources were deleted.
- Run ID: `sqlsim-0d44d9f6479f456585b9db85aabcbd59`. Local evidence is under
  `$HOME\sqlsimtools-validation-results\<run-id>` and is not transferred by Git.
  Usage/recovery and cost warnings are in [`scripts/README.md`](scripts/README.md#on-demand-azure-validation-vm).
  Controller offline regressions: 17 passed. The new controller, guest payload,
  tests, and these documentation changes are included on branch `1.1.0`.
- The native Ubuntu scale gate is resolved on this fixture, not waived.
  This was SQL authentication to a VM-local container, **not** Azure SQL Database
  or SQL managed-identity authentication validation. ARM64 execution, Azure/auth
  coverage, real-Mac feedback, support docs, version stamping, and RC validation
  remain pending. No release, tag, merge, or runner registration was performed.

## Native Windows ARM64 validation (2026-12-05)

- Fresh local VS 2026 clean x64 and ARM64 builds passed; the historical
  `VCTargetsPath` problem did not reproduce. Local builds are cross-compilation,
  not proof of native ARM64 execution.
- The registered `studio-private-preview.yml` workflow has an
  `arm64_engines_only=true` mode. It uses `windows-11-arm`, installs/verifies
  native ODBC/Python, builds clean, and executes engine offline regression
  checks via [`scripts/test-windows-arm64.ps1`](scripts/test-windows-arm64.ps1).
- Windows smoke/full/replay now take `-SqlsimExecutable`; full forwards it to
  smoke. Caller-relative paths with spaces/brackets are execution-tested.
  Local checks: file paths/selectors 12/12, offline replay 19/19, full/nested
  smoke 257/257 against the existing local SQL fixture with scale excluded.
- [Actual native ARM64 run](https://github.com/microsoft/sqlsimtools/actions/runs/47545133976)
  passed on `8bcd2ae` in 5m14s: clean VS 2026 x64/ARM64 builds, native
  PowerShell/OS/PE/ODBC proof, replay parser/storage/spool-failure checks,
  replay CLI 19/19, file paths/selectors 12/12, and Python unit 31/31.
  VS version 18.12.12412.261; Python 3.11.9; `mssql-python==1.19.0`;
  ODBC 18.7.1.1. The 396616700-byte / 321327-event offline capture passed
  at a 16-MiB budget with 22.1-MiB process peak working set.
  JSON evidence and full logs were downloaded; live status is explicitly
  `not_requested`. Detailed receipts are in
  [RELEASE-PLAN-1.1.0.md](RELEASE-PLAN-1.1.0.md#windows-arm64-engine-execution-gate-2026-12-05).
- The Entra/OIDC live path remains blocked by tenant **Conditional Access (AADSTS53003)**,
  not missing workflow plumbing. Authorized ephemeral Entra-only Azure SQL
  targets/managed identities were created and completely deleted after both
  attempts; independent resource/RBAC absence checks passed.
  [Latest attempt](https://github.com/microsoft/sqlsimtools/actions/runs/47549616002)
  on `95e6c0f` clean-built both architectures, but token issuance failed before
  any SQL suite or runner firewall creation. No SQL passwords, client secrets,
  GitHub secrets/variables, or permanent runner were created. The first
  immutable-subject mismatch was fixed using GitHub's OIDC subject-prefix API,
  without weakening repository security settings.
- A tenant administrator must review the blocked workload-identity sign-in
  and approve a permitted identity/policy configuration before retrying
  [`scripts/azure-arm64-live-validation.ps1`](scripts/azure-arm64-live-validation.ps1).
  Do not bypass Conditional Access or change that Entra-only target to accept
  SQL passwords/stored tokens. Separately authorized disposable SQL-auth
  fixtures are independent coverage, not a repair of this Entra gate.
  Controller regressions: 12/12. Receipts/logs are retained privately; detailed
  evidence is in
  [RELEASE-PLAN-1.1.0.md](RELEASE-PLAN-1.1.0.md#ephemeral-arm64-azure-sql--oidc-attempt-2026-12-05).
  Real-Mac feedback remains pending. No tag or release was requested.

## Disposable Windows ARM64 SQL authentication (2026-12-05)

- The user authorized temporary SQL authentication, with complete teardown.
  `58a0d79` added a separate SQL Server 2025 VM fixture mode; it does not
  alter the Entra-only Azure SQL target or tenant authentication policy.
- [Attempt 47552778103](https://github.com/microsoft/sqlsimtools/actions/runs/47552778103)
  clean-built x64/ARM64 with VS 2026 and passed native architecture/driver proof,
  parser/storage checks, replay 19/19, file paths 12/12 and Python unit 31/31.
  The isolated D16s v5 Ubuntu fixture bootstrapped SQL Server 2025 CU11
  (17.0.5065.9), but runner readiness timed out before any live SQL suite.
- A second blocker is **organizational network policy**: an automatically
  attached subnet NSG and public-SQL deny rules prevent the hosted runner
  reaching the fixture. Do not modify managed rules, remap SQL ports or create
  a tunnel to bypass them. Use an approved reachable target instead.
- The run-only Actions SQL secret was deleted. Cleanup initially refused the
  unexpected auto-created NSG; verified owned-subnet references permitted
  guarded recovery, after which the complete group/VM/disk/IP/network resources
  were deleted and independently verified absent. Private local bootstrap/key
  files were removed; unrelated existing resources remain untouched.
- The controller now rejects unsupported network policies before publishing
  credentials and supports safe auto-attached NSG teardown; regressions 20/20.
  Details and remaining gate status are in
  [RELEASE-PLAN-1.1.0.md](RELEASE-PLAN-1.1.0.md#windows-arm64-disposable-sql-auth-fixture-attempt-2026-12-05).
  No tag/release was created. Windows ARM64 live SQL coverage is still open.

## Windows ARM64 managed Azure SQL SQL authentication (2026-12-05)

- A separately authorized, fresh Azure SQL SQL-auth target is permitted in the
  subscription. This resolves target connectivity without changing the blocked
  Entra-only identity or the VM's managed network rules.
- [First run](https://github.com/microsoft/sqlsimtools/actions/runs/47559331959)
  connected successfully; native smoke exposed hardcoded localhost/auth and
  missing performance-database routing. `8b8289d` fixes both counterparts and
  surfaces failed invocation/JSON diagnostics; offline target checks are 14/14.
- [Second run](https://github.com/microsoft/sqlsimtools/actions/runs/47561722448)
  passed the explicit remote-target check but timed out at three-thread output.
  `4aa5790` fixes the native startup barrier's lost notifications and failed
  final-connection wakeup, including cancellation/replay paths. Its offline
  race/failure/cancellation checks pass, both architectures build, and local
  full/nested smoke remains 257/257 with scale excluded.
- [Barrier-fixed run](https://github.com/microsoft/sqlsimtools/actions/runs/47566503595)
  passed the native synchronization checks and unchanged P2 floor at 3.98x.
  The three-thread case no longer hung but reported one remote TCP reset
  (08S01); smoke was 45 passed / one failed / two skips, so full/Python live
  suites did not proceed. `9c98992` adds bounded four-connection fixture
  readiness and complete failed smoke output, without retrying actual tests.
- Completed attempts' dedicated targets/resources, run secrets and private
  files were independently verified absent.
- [Readiness attempt](https://github.com/microsoft/sqlsimtools/actions/runs/47568345381)
  was interrupted before network evidence by GitHub HTTP 502; it was cancelled
  and its target/credentials independently verified deleted. `de69ae3` adds
  bounded read-only API retries and actual-conclusion polling, without retrying
  tests; cleanup still removes secrets/cloud resources if status inspection
  fails. Lifecycle/retry checks now pass 29/29.
  [Latest run 47569682032](https://github.com/microsoft/sqlsimtools/actions/runs/47569682032)
  on `de69ae3` completed with failure, not a watcher error. All native offline
  checks passed, including the startup barrier, replay 19/19, file paths/target
  routing 14/14 and Python unit 31/31. Four-connection readiness recovered from
  one TCP reset; the previously hanging three-thread case passed, and unchanged
  P2 passed at 3.68x.
- Native smoke finished **45 passed / one failed / two skips**. The basic
  workload-file case hit another **08S01 remote TCP reset**; the same workload
  with query statistics then passed. Native full stopped after smoke; Python
  live smoke/full did not run. No passing full-suite result is claimed.
- All five PaaS attempts' dedicated groups/resources, run-only SQL secrets and
  private parameter files were independently verified absent after the last
  run. Unrelated retained resources were untouched. There is no active fixture
  or permanent runner.
- **Next:** focused SQL/network transport diagnosis of intermittent connection
  resets, rather than another blind full rerun or test/threshold relaxation.
  Entra/OIDC approval and real-Mac feedback remain separate gates; support docs,
  version stamping and RC validation are still open. No release/tag/PR/merge
  was requested or created.
  Details:
  [RELEASE-PLAN-1.1.0.md](RELEASE-PLAN-1.1.0.md#windows-arm64-disposable-azure-sql-sql-auth-validation-2026-12-05).

## Explicit Windows ARM64 connection recovery (2026-12-06)

- User requested an explicit `-retry 3 -retrydelay 5` experiment.
  `1e7242a` adds opt-in suite/controller forwarding and records actual settings
  in native ARM64 JSON; defaults and thresholds remain unchanged.
  Controller checks 31/31, offline forwarding/file paths 14/14, and local
  full/nested smoke with retries 257/257 (scale excluded) passed.
- [Recovery run 47707120701](https://github.com/microsoft/sqlsimtools/actions/runs/47707120701)
  on `1e7242a` confirms retry count 3 / delay 5 in runner and readiness JSON.
  Native offline checks passed, but smoke finished **43 passed / three failed /
  two skips**, with persistent 08S01 TCP resets. Multi-threaded output,
  workload with query statistics and P2 failed; native full stopped and Python
  live suites did not run. Explicit ODBC recovery did not resolve the live gate.
- Dedicated group/resources, run SQL secret and private credential file were
  independently verified deleted. No further rerun was launched.
  Next step is focused initial-connection/driver/transport diagnosis, not
  assuming that ODBC recovery retries every login or failed query.

## Focused native x64/ARM64 connection comparison (2026-12-06)

- User authorized the same-target comparison with tracing. `4ccc337` adds
  opt-in `-CompareArchitectures` to the existing disposable Azure SQL SQL-auth
  lifecycle. Native Windows ARM64 and x64 runners execute sequentially,
  with identical source, VS 2026 version 18.12.12412.261, ODBC 18.7.1.1 and
  `-retry 3 -retrydelay 5`. Neither runner uses architecture emulation.
  Controller/safety regressions passed 35/35; syntax, lint and workflow checks
  passed (the validator's stale pre-existing Ubuntu 26.04 label warning was
  excluded). Existing live acceptance suites and thresholds are unchanged.
- [Comparison run 47714509217](https://github.com/microsoft/sqlsimtools/actions/runs/47714509217)
  completed all five rounds of `SELECT * FROM sys.objects`, with 10 iterations
  per connection, against one fresh `validation` database:

  | Connections | ARM64 failed trials / 5 | x64 failed trials / 5 |
  | --- | --- | --- |
  | 1 | 0 | 0 |
  | 3 | 4 | 2 |
  | 25 | 2 | 1 |

- All nine failing trials reported **one failed connection, zero failed query
  executions, and 08S01**. Successful connections executed their iterations.
  A "Starting execution" message does not prove every worker connected: the
  previous answer attributing a reset to post-login execution from that message
  alone was too strong. This comparison reproduces the issue on native x64,
  so it is not exclusive to ARM64. Different runner OS/network paths and
  sequential timing remain confounders; it does not identify the cause.
- TCP SYN/FIN/RST tracing completed on both hosts. The retained abbreviated
  NIC traces contained no RST-filter events, so they did **not** identify a
  reset sender. Do not equate the ODBC error text with proof of an on-wire RST
  or blame Azure SQL's engine. Wider stack/gateway diagnostics may be needed.
  Collected one-minute Azure SQL metrics showed low CPU/worker averages and
  no recorded failed-connection metric; delayed/missing samples and averaging
  prevent using that as proof against transient service/network problems.
- Both JSON result sets, complete per-trial output, control-packet text and
  Azure metrics are retained privately. Raw ETL and ODBC API/credential traces
  were not published. The receipt is `diagnostics_completed`, **not** a
  passed live release gate. Dedicated group/resources, run-only SQL secret and
  private parameter file were independently verified absent.
- The preceding unchanged full-suite repeat
  [47709865797](https://github.com/microsoft/sqlsimtools/actions/runs/47709865797)
  on `0a1af6c` had 43 passed / three failed / two skips, with P2 passing 3.98x.
  Its complete teardown was independently verified. Native ARM64 full/Python
  live validation, Entra approval, real-Mac feedback, support docs, version
  stamping and RC remain open. No release/tag/PR/merge was created.

## GitHub runner Redirect diagnosis (2026-12-07 UTC)

- Added independent .NET ODBC controls in `ffa74bb`: five rounds of 25 fresh
  concurrent connections per native runner, ten metadata-query iterations per
  connection, SQL-observed client addresses, failure phases and native errors.
  Expanded header-only TCP control capture to all disposable-runner stack
  components. No sqlsim engine code or live test thresholds changed.
- Proxy control run
  [47868090187](https://github.com/microsoft/sqlsimtools/actions/runs/47868090187):
  native ARM64 failed **5/15** trials; native x64 failed **4/15**.
  Each independent control client also had **1/125** failed initial connections,
  reporting `08S01` / native **10054**. Successful controls' SQL-observed IPs
  matched each runner's web-discovered allowlisted IP. This is not a
  sqlsim-exclusive symptom and did not reproduce the local egress mismatch.
- The new control initially included an unsupported connection-string timeout
  keyword (`01S00` warning); `517d618` corrected it to the .NET
  `ConnectionTimeout` property before the Redirect test. This control-only
  correction did not change native sqlsim between the comparisons.
- `517d618` adds explicit `-ConnectionPolicy Redirect`, reads back/verifies the
  actual Azure SQL policy, and retains it. Proxy remains the compatibility
  default; **select Redirect explicitly for future hosted Azure SQL runs**.
  Redirect needs outbound gateway/backend SQL access; no network policies are
  bypassed, and ingress remains exactly the two runner IPs.
- Redirect run
  [47871120422](https://github.com/microsoft/sqlsimtools/actions/runs/47871120422):
  **ARM64 15/15 and x64 15/15 native trials passed**. All **5/5 independent
  25-connection controls per architecture passed**. Verified combined totals:
  **540 successful connections / 5,400 metadata query executions**, zero
  failed trial connections/queries or timeouts. Actual policy was Redirect;
  traces include backend ports in the 11000 range, confirming redirected paths.
- This implicates the tested Proxy path, not a proven fault in GitHub or Azure.
  Redirect traces contain control-packet resets even during successful tests;
  duplicate stack events must not be interpreted as failed application logins.
  Native source/driver/compute/query settings were unchanged; fixtures and runner
  instances differ. No failing SQL trial was retried to obtain this result.
- Corrected a prior interpretation: native `-retry` maps to ODBC
  `ConnectRetryCount`/`ConnectRetryInterval`, which configure **idle-connection
  recovery**, not application retries of the initial failed login.
- Controller regressions **46/46**, diagnostic lint and an offline two-worker
  connection-error capture check passed. All resources, run-only secrets and
  private parameters from both new fixtures were verified deleted.
  Full native/Python live suites remain a separate release gate; this was a
  focused diagnostic success, not full release validation.

## Local Entra sign-off path; hosted OIDC deferred (2026-12-07)

- Maintainer decision: use **local Entra validation for 1.1.0 release sign-off**.
  GitHub runner Entra/OIDC repair is recorded in [BACKLOG.md](BACKLOG.md#testing-and-validation)
  and is not a release blocker. This does not mark unexecuted tests passed.
- Subsequent maintainer decision: defer native local connection investigation
  beyond 1.1.0 in [#52](https://github.com/microsoft/sqlsimtools/issues/52).
  It is not a release blocker; native local full-suite coverage stays incomplete.
- Local Windows x64 sqlsim (ODBC 18.7.1.1) and sqlpysim (Python 3.13.17,
  published `mssql-python==1.19.0`) each passed one `SELECT 1` against an existing
  Azure SQL testing database, zero errors. Both used the signed-in user's SQL
  access token over stdin, mandatory encryption and certificate validation.
  No passwords, firewall changes or new Azure resources. The isolated Python
  environment was removed; repository code and system Python were unchanged.
- Authorized follow-up suites used disposable provisioned **GP_Gen5_2 /
  2-vCore / 32-GiB** databases. Final explicit-TCP run:
  **sqlpysim smoke 52 passed / zero failed / one skip; full 91 passed /
  zero failed / two skips**. Skips retain raw-secret-transport and
  local-default integrated-authentication limits.
- **Native local full suite incomplete; investigation deferred:** final smoke **44 passed / two failed /
  two capability skips**. The P2 single-thread connection succeeded, then
  encountered **2,344 `08S01` communication-link errors**; the duration case
  also exited 1. The full harness stopped before its remaining cases. Earlier
  smoke passes (46/0/two skips; P2 **3.76x** and **4.20x**) do not establish
  full native Entra coverage. No 1,024-thread cases ran on this shared client.
- Both final five-second active-cancellation probes passed with two cancelled
  executions and zero errors; native runtime **5.254 s**. A prior full-suite
  test incorrectly assumed a one-second deadline left time after Entra login
  for queries to start. All four PowerShell/Bash suite counterparts now use
  five seconds on Azure, one elsewhere, still require two active cancellations,
  and retain less than four seconds of cleanup headroom. **59/59 Pester checks**,
  suite parity and both Bash syntax checks passed.
- All six attempts retain their failed/successful stage evidence. Earlier
  failures included split-egress firewall denials, a prepared-query initial
  login timeout and communication-link loss; both isolated Redirect fixtures
  failed network readiness. Explicit TCP did not eliminate the failures.
  No exact network reset origin or local Entra policy denial was established.
- Cleanup independently verified: all **four owned shared-server databases**
  and **two owned isolated resource groups** are absent. Shared server firewall
  and **Default** routing remain unchanged; shared ingress was not broadened.
  Any added exact-IP rule was database-scoped or on an owned disposable server.
  Final evidence: session `files/local-entra-suites-explicit-tcp-20261207/`
  (`local-entra-validation.json`, transcript and focused result JSON).
  Overall receipt is **failed**, teardown **verified_deleted**.
- Next: remaining agreed final-candidate checks, support/driver/release documentation,
  real-Mac feedback, version stamping and RC/archive validation. Current evidence
  is Windows x64 user-token auth, not ARM64 Entra or hosted OIDC. Tested source
  was `b7ea818` plus then-uncommitted test corrections; binaries still report `1.0.0`.
  These test runs did not create a release or tag.
- The original hosted Azure login returned `AADSTS53003`; the current account
  cannot read its Entra sign-in (`Authentication_RequestFromUnsupportedUserRole`).
  Exact policy attribution remains unverified, particularly because standard
  workload-identity Conditional Access does not cover the managed identity
  used here. Inspect the actual sign-in with an authorized tenant reader;
  do not infer a policy change or bypass.

## Full Windows ARM64 Redirect validation (2026-12-07 UTC)

- [Run 47891678198](https://github.com/microsoft/sqlsimtools/actions/runs/47891678198)
  **passed** on source `780450d`: native Windows ARM64, clean VS 2026 x64/ARM64
  builds, ODBC **18.7.1.1**, native Python 3.11 / published
  `mssql-python==1.19.0`. Fresh Azure SQL General Purpose provisioned
  **GP_Gen5_2 / 2 vCores / 32 GiB**, verified **Redirect**, SQL authentication,
  `-retry 3 -retrydelay 5`. Live execution took about 22 minutes.
- Native smoke: **46 passed / zero failed / two existing capability skips**.
  P2 scaling **3.97x**, unchanged minimum **2.0x**. Native full reported
  **243 passed / zero failed**; that aggregate includes existing smoke accounting
  and capability skips, not 243 independently executed capabilities.
  The two 1,024-thread scale cases remained explicitly excluded by the existing
  harness. Canonical live status is **`passed_scale_excluded`**.
- Python smoke: **52 passed / zero failed / one explicit raw-connection-string
  secret-transport skip**. Python full: **91 passed / zero failed / two skips**
  (local-default integrated authentication and raw connection strings).
  Python unit tests **31/31**, replay CLI **19/19**, file-path checks **14/14**,
  and native barrier/parser/storage checks passed.
- Earlier attempts are retained as failed evidence:
  [47879405119](https://github.com/microsoft/sqlsimtools/actions/runs/47879405119)
  stopped before tests on a newly dispatched artifacts-list 404; `0b4a4f1`
  adds bounded recovery only for that exact run endpoint.
  [47880649587](https://github.com/microsoft/sqlsimtools/actions/runs/47880649587)
  passed native full but exposed three Python smoke probes hardcoding localhost.
  `8681a0b` routes configured-target probes correctly and explicitly skips raw
  `-c` with SQL/token secrets rather than exposing credentials in argv.
  [47885455253](https://github.com/microsoft/sqlsimtools/actions/runs/47885455253)
  then passed Python smoke but exposed a full-suite local-default probe.
  `780450d` guards local/integrated-only full checks and uses the configured
  target elsewhere. Both PowerShell/Bash counterparts were corrected;
  **51/51** controller/routing regressions, suite parity and Bash syntax pass.
  No engine code, test thresholds or initial-login retry behavior changed.
- All four attempts' dedicated resource groups, run-only secrets and private
  parameter files were **independently verified absent** after teardown.
  Results close the ARM64 Azure SQL **SQL-auth, scale-excluded** gate, not the
  entire release matrix. Entra/OIDC remains blocked by Conditional Access
  (`AADSTS53003`); real-Mac feedback, support/driver/release documentation,
  version stamping and RC/archive validation remain open. No release/tag created.

## Local x64 provisioned Azure SQL comparison (2026-12-07 UTC)

- At the user's request, built both architectures locally with the tool-owned
  build script and executed native x64 on this computer, not a GitHub runner.
  Source `4cc083b` has unchanged native code from the provisioned runner test.
- Fresh General Purpose provisioned `GP_Gen5_2`, 2 vCores, 32 GiB,
  SQL authentication and Proxy routing matched the runner target configuration.
  The existing local ODBC driver was **18.7.1.1**, matching the runners;
  no drivers or local packet-capture settings were changed.
- Same five rounds at 1, 3 and 25 connections, 10 iterations each, using
  `SELECT * FROM sys.objects` and `-retry 3 -retrydelay 5`:
  **15/15 trials passed**, **145 successful connections** and
  **1,450 successful query executions**, with zero failures or timeouts.
- Initial readiness was blocked because SQL egress used two different public
  IPs from web egress. Only those exact SQL-reported IPs were additionally
  allowed on the owned target. Readiness subsequently passed. Initial blocked
  probes included `08S01`; they are not counted as successful trial evidence.
  The broad "Allow Azure services" rule was not needed or enabled.
- All temporary target resources and the private parameter file were
  independently verified absent after completion. No GitHub jobs or secrets
  were created. Detailed logs/JSON remain private in the session workspace.
- The controlled trial symptom did not reproduce locally after ingress was
  configured. This distinguishes the tested client paths but does not establish
  a GitHub infrastructure fault or resolve the full native/Python release gate.

## Provisioned General Purpose Azure SQL comparison (2026-12-07 UTC)

- User requested provisioned compute instead of serverless. The controller now
  supports `-ComputeModel Provisioned`, selecting General Purpose Gen5,
  2 fixed vCores, 32-GiB storage and LRS backup, without auto-pause/minimum
  capacity settings. Existing defaults remain unchanged. Actual returned
  SKU/tier/family/capacity/objective are checked and retained before credentials
  are published. Controller regressions pass **42/42**, with lint/whitespace
  checks passing.
- Two preliminary fixtures were deleted before dispatch because the new
  validator initially rejected Azure's valid `GP_Gen5_2` SKU name. `7a3d0fc`
  fixes that representation check and retains metadata even on rejection.
  [Attempt 47736194626](https://github.com/microsoft/sqlsimtools/actions/runs/47736194626)
  then completed ARM64 diagnostics (three failures / 15 trials), but a
  newly listed x64 network artifact's archive returned HTTP 404. The controller
  cancelled x64 and deleted the fixture. That archive was independently
  downloadable later. `a7b994c` retries only a just-listed artifact's archive
  404, within the existing three-attempt/ten-second bound; other permanent
  errors remain immediate and SQL trials are not retried.
- [Completed provisioned comparison 47737708319](https://github.com/microsoft/sqlsimtools/actions/runs/47737708319)
  tested `a7b994c`. Actual database: `GP_Gen5_2`, capacity 2,
  34359738368-byte maximum size, Online, null auto-pause/minimum capacity.
  Both native hosts used VS 18.12.12412.261, ODBC 18.7.1.1 and retry 3 /
  delay 5. Native source is unchanged from the earlier serverless comparison.

  | Connections | ARM64 failed trials / 5 | x64 failed trials / 5 |
  | --- | --- | --- |
  | 1 | 0 | 0 |
  | 3 | 2 | 0 |
  | 25 | 1 | 3 |

- Both architectures had **3/15 failed trials**, no timeouts. The six failed
  trials reported 08S01 during connection attempts: three failed ARM64
  connections and four failed x64 connections. Connected workers completed
  queries with zero query failures. NIC traces again captured no RST-filter
  events and did not identify the sender. Provisioned compute therefore does
  not eliminate the issue; serverless is not its sole explanation.
- Complete paired JSON/log/trace/metric evidence and database configuration
  remain private. All four request-owned groups/resources, run secrets and
  private parameter files were independently verified absent. Receipt status
  is `diagnostics_completed`, not a passed live release gate. Full native/Python
  live suites were not rerun. No release/tag/PR/merge was created.

## Larger native replay enhancement for upcoming 1.1.0 (2026-12-05)

The user accepted #51 for 1.1.0 as an enhancement to documented v1.0.0 limits.
Local changes stream XML into a shared hybrid store, keep smaller captures in
RAM, and spill larger ones to private delete-on-close files with bounded shared
caching and external stress sorting. `-replaymemory` controls estimated
retained data, not whole-process RAM. Studio upload limits remain unchanged.
Windows x64/ARM64 and Ubuntu builds pass; native Windows ARM64 offline execution
now passes as recorded above. ARM64 Azure SQL SQL-auth live coverage also passes
with scale exclusions as recorded above; other authentication remains separate.
Large offline fixtures exceed both former caps, including a multi-GB capture,
without retaining the XML or full event tree. Final Windows live validation
passed smoke 47/47 and full 250/250 on an isolated SQL Server 2025 container,
with the constrained fixture's scale tests explicitly excluded. A 144.8 MB /
100,001-event capture replayed twice: fast 200,002 successes / eight connections,
stress 400,004 / two, with zero failures. Cppcheck and related offline checks
pass. The Ubuntu-built binary also passed live disk-backed fast/stress
iteration checks and the large fast capture with exact counts and no failures.
Pre-commit guard/spool-finalization corrections were rebuilt for Windows
x64/ARM64 and Ubuntu x64; final Windows full validation passed 257/257 with
`-SkipScale`.
Owned containers, generated captures and the baseline worktree were removed;
Docker Desktop was restored to its initially stopped state.
Short-run comparisons show preparation/output overhead even in RAM;
spill execution can be slower, and shared-host variability prevents a fixed
performance promise. The enhancement targets the upcoming, unreleased 1.1.0;
v1.0.0 retains its documented limits. See the current
[release-plan checks](RELEASE-PLAN-1.1.0.md#larger-replay-capture-enhancement-2026-12-05).

## Earlier work already pushed

- `7d11473`: whole-run `-maxruntime` support in sqlsim and sqlpysim, plus the
  Studio countdown and results integration.
- `3d56760`: 1.1.0 validation evidence and the real-Mac Homebrew feedback gate.

`-maxruntime` requests cancellation rather than guaranteeing an exact process
exit time. Login, rollback, and cleanup can exceed the deadline. Replay rejects
this option. It differs from graceful workload `duration_seconds` and the
per-query `-t` timeout.

## Studio work saved with this handoff

### Independent Live A/B and Compare

- Query, SQL file, workload JSON, and native Replay share one workload across
  two independently configured connections. Stop either source independently.
- Compact setup switches to monitoring after Run. Edit configuration returns
  to retained inputs after the sources stop; accepted runs clear secrets.
  Refresh reattaches running workloads but does not restore editable uploads.
- Completed successful pairs open in the existing Compare screen and its
  presentation view. Explicit pair metadata permits intentional connection
  differences without weakening ordinary independent-run comparisons.
- Overall throughput includes setup and connection time. Export/import the
  whole comparison to preserve Live A/B context and Query Store deltas.
- Per-source implementation:
  [StudioLiveComparison.cs](sqlsimstudio/server/StudioLiveComparison.cs),
  [live-ab.js](sqlsimstudio/client/live-ab.js), and
  [live-ab.spec.cjs](sqlsimstudio/gui-tests/live-ab.spec.cjs).

### Statistics and connection settings

- Shared statistics: None, Runtime messages, or Query Store.
- Shared execution controls: prepared statements, reconnect, pooling, and
  stop on error. Pooling requires reconnect.
- Each source has its own Connection options disclosure: login timeout,
  retries, application name, certificate hostname, read-only intent, and
  multi-subnet failover.
- Native sources default application name to `sqlsimstudio`, matching
  Configure. sqlpysim disables that field and uses its reserved driver name.
  Native overrides and engine switching retain the existing capability rules.
- Per-query statistics are expandable under each source. Runtime snapshots
  can be shown live; stopped runs retain partial data. Query Store compares
  independent before/after snapshots after completion and may include other
  sessions, including the peer when both sources share a database.
- Configure now labels Replay collection as **Replay performance metrics**,
  not Replay diagnostics. Certificate hostname and multi-subnet controls are
  under Connection options.
- Live telemetry and suppressed result rows remain fixed for Live A/B.

### Recent connections

- Editable Server and Database dropdown suggestions are shared across
  Configure and both Live A/B sources.
- Only successful probes or runs with confirmed connections update history.
  Database suggestions are scoped to the entered server.
- Up to 50 recent server/database pairs are persisted, most recent first,
  alongside the theme in the local per-user settings file.
- Credentials, usernames, SQL, and other connection settings are not stored.
- App Settings has Clear connection history. Clearing acts immediately,
  preserves the theme and entered values, and is not undone by Cancel.
- History read/clear APIs use Studio's existing session and Origin controls.
  Save failures are surfaced without failing an otherwise successful connection.
- Settings store: [StudioSettings.cs](sqlsimstudio/server/StudioSettings.cs).
  `SQLSIMSTUDIO_SETTINGS_DIR` isolates preferences in tests.

### Appearance and layout approved by the user

- Plain Light/System-light: blue-gray workspace `#e6edf5`, light silver fields
  `#dce0e3`, and navy field text `#041e42`.
- All themes have a subtle inset field bevel while keeping their own colors
  and focus highlights.
- Full-width connection/default selectors avoid clipped values. Default
  setup and Run fit 1280x720 and 1366x720 in all workload modes and tested
  authentication layouts. Advanced disclosures start collapsed.

## Validation completed

- Combined interface and Live A/B browser suite: 65 passed; the opt-in real SQL
  case was skipped in that fixture run.
- After the final application-name default fix: five focused browser tests
  passed, covering default request payloads, native overrides, Python exclusion,
  and compact/readable setup.
- Offline API full suite: 90 passed, eight live-only cases skipped.
- Packaged Windows x64 build and startup/security smoke passed.
- Opt-in real SQL browser test passed after the final default fix. It verified
  both native sources received `sqlsimstudio`, independent login timeouts,
  runtime statistics and Compare, stop behavior, workload modes, Python
  execution, history updates and failed-login exclusion, persistence warnings,
  and owned-process cleanup.
- Settings tests cover bounded/deduplicated history, theme preservation,
  restart persistence, extra-field exclusion, authenticated clearing, and
  explicit write failures.
- Canonical skill/plugin synchronization and validation passed.
- The updated normal Studio build was reopened on the original computer.
  Do not interrupt an active workload when rebuilding or restarting there.

## Build and test on the next computer

Use the `sqlsimtools-build` skill and each tool's own scripts. Studio embeds
its frontend, so source edits require a rebuild/restart. Studio builds require
an existing native sqlsim build; build that first if this is a fresh checkout.
Check terminal context before rerunning work the user already completed.

```powershell
cd sqlsim
.\build.ps1 -Clean -Architecture x64
cd ..\sqlsimstudio
.\build.ps1 -Runtime win-x64
.\smoke-test.ps1 -SkipBuild -StartupOnly -StudioExecutable .\build\win-x64\sqlsimstudio.exe
.\full-test-suite.ps1 -SkipBuild -OfflineOnly -StudioExecutable .\build\win-x64\sqlsimstudio.exe
npm run test:gui -- gui-tests/interface.spec.cjs gui-tests/live-ab.spec.cjs
```

Use existing dependency manifests. Restore GUI packages with `npm ci` only
when missing dependencies require it. Browser tests use installed Edge on
Windows. For the opt-in real SQL test, set `SQLSIMSTUDIO_EXE`,
`SQLSIMSTUDIO_SERVER`, and optionally `SQLSIM_STUDIO_PYTHON_PATH` to paths and a
test target available on the new computer; do not copy private machine paths.

```powershell
npm run test:gui -- gui-tests/live-ab.spec.cjs --grep 'runs two real source connections'
```

The canonical Studio skill and user manual were updated. After future skill
edits, run the root plugin sync and validation scripts; do not edit generated
plugin copies.

## Open findings and deliberately deferred work

- A real two-database A/B run showed a large runtime difference with equal
  execution counts and zero errors. Engine timings confirmed it was not a
  Studio arithmetic issue; long-tail behavior was observed. The exact SQL,
  wait, index, or cache cause has not been established. Use Runtime messages
  on the next diagnostic run; do not invent a root cause or rerun large loads
  without the user's direction.
- Query Store was OFF on one of the tested databases. Real positive Query
  Store validation remains unproven for those targets; fixture/export/import
  coverage passed, and the disabled-prerequisite error was confirmed.
  Never enable Query Store or change database settings without authorization.
- Separate databases on the same SQL instance still share CPU, I/O, memory,
  and tempdb; they are not isolated machines.
- Real-Mac Homebrew feedback remains a release gate. See the existing
  [1.1.0 release plan](RELEASE-PLAN-1.1.0.md).
- Official Python wheel validation/downloads and global driver installs
  remain deliberately deferred. Do not resume them implicitly. The original
  machine used an isolated Python environment for real tests.
- A local `sqlsimtools.code-workspace` edit was intentionally excluded from
  this commit because it is unrelated to the Studio feature work.

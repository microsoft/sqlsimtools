# sqlsimtools 1.1.0 release plan

**Status: draft.** Starting point:
[v1.0.0](https://github.com/microsoft/sqlsimtools/releases/tag/v1.0.0).
Target a backward-compatible minor release. Review all three SQL client drivers
for 1.1; the Studio dependency fix is required. The user-facing feature scope
and ship date are still open.

## Scope decisions

| Status | Work | Decision |
| --- | --- | --- |
| Include | [#40: Studio NuGet advisories](https://github.com/microsoft/sqlsimtools/issues/40) | Upgrade `Microsoft.Data.SqlClient` from 7.1.0 to 7.1.2 (or a later reviewed stable patch). Verify that the shipped Studio build resolves a version of `System.Security.Cryptography.Pkcs` patched for both advisories. Update the driver compatibility doc and Studio notices. |
| Include | [#42: ODBC and Python drivers](https://github.com/microsoft/sqlsimtools/issues/42) | Review stable updates within the supported driver families. Adopt those that pass the release checks below; keep the last validated version and record the reason if a candidate regresses. |
| Already on main | [Changes since v1.0.0](https://github.com/microsoft/sqlsimtools/compare/v1.0.0...main) | Account for packaging and CI changes when testing. The [macOS tester kits](https://github.com/microsoft/sqlsimtools/pull/44) and [Ubuntu / Windows ARM64 Studio kits](https://github.com/microsoft/sqlsimtools/pull/45) remain Private Preview. Their availability is not a public platform launch. |
| Decide during triage | [#39 replay timing and ordering](https://github.com/microsoft/sqlsimtools/issues/39), then [#36 parser evaluation](https://github.com/microsoft/sqlsimtools/issues/36), [#35 XEL ordering](https://github.com/microsoft/sqlsimtools/issues/35), [#34 path length](https://github.com/microsoft/sqlsimtools/issues/34), [#33 threaded output](https://github.com/microsoft/sqlsimtools/issues/33) | Review one at a time. For each, name the observable change and how to test it before putting it in 1.1. Treat #35's conversion-order question separately from #39's replay feature. |
| Deferred | [#46 executable signing](https://github.com/microsoft/sqlsimtools/issues/46), [#47 T-SQL testing idea](https://github.com/microsoft/sqlsimtools/issues/47) | Keep prior decisions. Neither is a prerequisite for shipping 1.1. |

## Driver decisions for 1.1

- **Native sqlsim (host ODBC Driver 18):** The
  [November 16 monitor run](https://github.com/microsoft/sqlsimtools/issues/42#issuecomment-6918091442)
  reported 18.7.1.1 on Windows, Ubuntu, and macOS. A recheck on 2026-11-23
  found the same version, which matches the tracked baseline. There is nothing
  to bundle or bump unless a newer stable 18.x ships; revalidate the host
  driver against the 1.1 build. macOS validation remains Private Preview.
- **sqlpysim (`mssql-python`):** The candidate is now **1.18.0**, the latest
  stable on PyPI (2026-11-17), which replaces the monitor's earlier 1.17.0
  suggestion. It installs `mssql-python-odbc` 18.6.2.2 and `mssql-python-rs`
  0.5.0. The 1.16–1.18 release notes show no breaking change on sqlpysim's
  path: `msodbcsql18` remains the default native provider, and sqlpysim never
  selects the opt-in `mssql-odbc` provider. The `1.1.0` branch pins 1.18.0 in
  `requirements.txt` and `setup.py`. Test the wheel, which supplies its own
  driver, independently of host ODBC.
- **Studio (`Microsoft.Data.SqlClient`):** Applied **7.1.2** for #40,
  independently of the other drivers, so an unrelated Python or ODBC
  regression does not hold up the security fix. The build resolves
  `System.Security.Cryptography.Pkcs` 9.0.21, which patches both advisories.

### Driver validation status

Branch `1.1.0`, Windows x64, 2026-11-23:

- [x] sqlsim `build.ps1 -Clean` for x64 and ARM64.
- [x] Studio `build.ps1 -Runtime win-x64`, startup smoke, and offline suite
  (75/75; 4 live-only tests skipped).
- [x] Studio transitive NuGet vulnerability audit: no vulnerable packages.
- [x] sqlpysim with 1.18.0 on Python 3.13.17: unit tests 21/21, CI
  dependency and source audit (`pip-audit`, `bandit`) clean, and `-h` /
  `--version` passed.
- [x] sqlpysim live-smoke tests that need no connection passed. The tests
  that need a connection could not run: the local SQL Server instance timed
  out on every Windows-integrated login for every client, including native
  sqlsim on host ODBC and sqlpysim on 1.15.0. The cause is the environment,
  not the candidate drivers.
- [ ] Live Windows: sqlsim smoke and full suite; sqlpysim smoke and full
  suite; Studio smoke and full suite, including a Query Store before/after
  capture on an authorized test database.
- [ ] sqlpysim under 1.18.0: confirm the smoke test's
  `Application name: MSSQL-Python` check still matches `APP_NAME()`.
- [ ] Ubuntu x64 and Windows ARM64 sqlpysim suites.
- [ ] Azure SQL Database with access-token and Microsoft Entra authentication.
- [ ] After the live gates pass, update `.github/driver-versions.json`, the
  DRIVER-COMPATIBILITY.md baseline, and RELEASE-NOTES.md.

**Feature candidate, not yet in scope:** `mssql-python` 1.18.0 accepts `APP`
(`Application Name`) in the connection string, and the server sees a custom
name as `MSSQL-Python|<name>`. sqlpysim could stop rejecting `-app`. That would
be a user-visible change, so triage it like the other candidate issues rather
than folding it into the driver update.

At release-candidate selection, review upstream release notes and freeze exact
stable versions. Follow the
[existing release matrix](DRIVER-COMPATIBILITY.md#validation-matrix-for-releases):
run the supported authentication and query checks on Windows and Ubuntu against
SQL Server and Azure SQL Database. Compare a representative workload with the
same database, client, query, and concurrency, changing only the driver.
Record versions, results, and any decision not to upgrade in #42. Update
tracked baselines, compatibility documentation, and release notes only after
validation. A later non-security driver release does not restart the cycle.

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
   disposition. An unavailable audit feed is not a clean audit.
3. **Validate the complete candidate.** After scoped changes land, update the
   five in-tree version declarations and release notes. Dry-run `1.1.0-rc1`,
   inspect all five public archives, and run the live tests relevant to the
   accepted changes. Tag the same tested commit only after the checks pass. Do
   not alter published 1.0.0 assets.

**When to reconsider 1.0.1:** no affected Studio call path has been confirmed.
If new evidence shows exposure in the shipped app, or the 1.1 schedule slips
enough to leave 1.0.0 users waiting for the dependency fix, reassess a focused
security patch independently of feature scope.

---
name: sqlsimtools-build
description: "Build and test sqlsimtools from source. USE WHEN: cloning the repository, setting up a development environment, compiling sqlsim, preparing sqlpysim, building sqlsim Studio, running smoke tests or the full test suite, checking prerequisites, or diagnosing a build or test failure on Windows or Linux. DO NOT USE FOR: running SQL workloads with the released tools (use the sqlsim or sqlpysim skills), or cutting a release (use the sqlsimtools-release skill)."
---

# Build and test sqlsimtools

Developer skill for working with this repository's source. Each tool builds and
tests independently and owns its own scripts. Always run a tool's scripts from
that tool's directory.

## Order of operations

1. Check prerequisites.
2. Build the tool.
3. Run its smoke test.
4. Run its full test suite if behavior changed.

Studio depends on step 2 for sqlsim: its build copies the compiled binary out
of `sqlsim/build/<arch>/Release/`. Build sqlsim before building Studio.

## Prerequisites

| Tool | Windows | Linux |
|------|---------|-------|
| sqlsim | `.\check-prerequisites.ps1` | `bash ./check-prerequisites-linux.sh --require-driver` |
| sqlpysim | `python --version` (3.10+), then `python -c "import mssql_python"` after installing requirements | Verify Python 3.10+, install `mssql-python`, then use the native Bash suites below |
| Studio | .NET 10 SDK | .NET 10 SDK |

All tools need Microsoft ODBC Driver 18 to reach a live SQL target. sqlsim also
needs CMake 3.15+ and a C++17 toolchain: Visual Studio 2022 or 2026 Build Tools
on Windows, `build-essential` and `unixodbc-dev` on Ubuntu.

## Build

```powershell
# sqlsim, Windows. Default builds x64 and ARM64.
cd sqlsim
.\build.ps1 -Clean -Architecture x64

# sqlsim Studio, Windows. Requires sqlsim built first.
cd sqlsimstudio
.\build.ps1 -Runtime win-x64
```

```bash
# sqlsim, Ubuntu 24.04 or 26.04 LTS x64
cd sqlsim
bash ./build-linux.sh --clean

# sqlsim Studio, Linux
cd sqlsimstudio
bash ./build-linux.sh linux-x64
```

sqlpysim has no build step:

```powershell
cd sqlpysim
python -m pip install -r requirements.txt
```

Build outputs:

| Tool | Windows | Linux |
|------|---------|-------|
| sqlsim | `build/x64/Release/sqlsim.exe`, `build/ARM64/Release/sqlsim.exe` | `build/linux-x64/sqlsim` |
| Studio | `build/win-x64/sqlsimstudio.exe` | `build/linux-x64/sqlsimstudio` |

## Install a source build into a project

To install sqlsim (and optionally sqlpysim) with its manual, examples, skill,
and Workload Builder into another project, use the wrapper from the repository
root rather than copying files:

```powershell
.\scripts\install-local.ps1 -Workspace C:\myproject -Build
.\scripts\install-local.ps1 -Workspace C:\myproject -Tool sqlsim, sqlpysim -Preview
```

It checks prerequisites, builds, installs, validates offline, and prints a
receipt. It never deletes project files and stops before writing if a file it
installs already differs; re-run with `-Force` only after the user agrees to
replace those files. On Ubuntu use
`bash sqlsim/publish-linux.sh --skip-build --release-dir <project>`, which
accepts `--preview` and `--force`. Re-check an installed project with
`release\validate-package-layout.ps1`.

## Test

Smoke tests are fast and validate core behavior. The full suites are the gate
for any behavior or CLI change.

```powershell
cd sqlsim
.\smoke-test.ps1 -SkipBuild
.\full-test-suite.ps1 -SkipBuild
```

```bash
cd sqlsim
bash ./smoke-test-linux.sh
bash ./full-test-suite-linux.sh
```

Shared parameters for sqlsim `smoke-test.ps1` and `full-test-suite.ps1`:
`-Server`, `-Database`, `-UseToken`, `-Username`, `-Password`, `-SkipBuild`,
`-Verbose`, `-OutputFile`. `full-test-suite.ps1` also accepts `-SkipScale` to
skip the 1024-thread test on constrained targets.

Windows smoke/full/replay suites accept `-SqlsimExecutable` to select the exact
binary; full forwards it to smoke. Explicit paths are caller-relative; defaults
remain x64. A cross-build does not establish native ARM64 execution. Dispatch
the registered native ARM64 / VS 2026 offline gate with:

```powershell
gh workflow run studio-private-preview.yml --repo microsoft/sqlsimtools `
  --ref 1.1.0 -f arm64_engines_only=true
```

It verifies hardware/process/PE/ODBC/Python architectures and publishes
`native-arm64-validation` evidence. Live SQL/auth remains a separate gate; use
`scripts/test-windows-arm64.ps1 -Live` only with a dedicated authorized target
and explicit authentication, as documented in `scripts/README.md`.
For hosted ARM64 live validation with no retained credentials/infrastructure,
`scripts/azure-arm64-live-validation.ps1` defaults to a read-only plan;
`-Action Run` explicitly provisions a billable Entra-only/OIDC target, runs the
suites, and verifies complete deletion. Its receipt supports `-Action Cleanup`
recovery after forced termination.
`-Action Run -Target SqlServerVm` instead creates a separate billable D16s v5
SQL Server 2025 fixture for Windows ARM64 SQL-auth execution. A run-only Actions
SQL secret and single runner IPv4/32 ingress are removed with all dedicated
VM/network/disk resources afterward. This needs repository secret-management
permission; it does not change tenant policy or validate Azure SQL/Entra auth.
Existing subnet NSGs or SQL-deny policies require an approved reachable target;
the controller fails closed without changing policies or tunneling/remapping SQL.
`-Action Run -Target AzureSqlSqlAuth` uses a fresh billable serverless Azure SQL
Database instead, with ARM secure parameter transport and the same run-only
secret/exact runner-IP handshake. It verifies permitted SQL-auth/public access
without changing Entra-only/private endpoint policies, then deletes all owned
target resources, the secret and private files. This is Azure SQL/SQL-auth
coverage only; Entra/managed-identity and macOS coverage remain separate.

For macOS Homebrew live testing, use the same controller with
`-RunnerPlatform MacOSArm64 -MacOSBuildRun <successful-source-run>` and
`-Target AzureSqlSqlAuth -ConnectionPolicy Redirect`. The source run must
match the exact ref being tested. Hosted macOS HTTPS and SQL egress IPs can
differ, and SQL egress can vary with concurrency. Use the bounded connection
bursts, first at the closed gateway and then on real redirected query paths,
and retained mandatory-TLS firewall rejections to evidence each exact
SQL egress address (at most four separate rules); never use an HTTPS
IP-discovery service, a single-connection sample, or an IP range. Fresh live runners need
GNU coreutils (`gtimeout`) and `jq`; human desktop acceptance stays separate.
Homebrew's private `python` launcher sets the trusted OpenSSL library directory
before starting its virtual-environment interpreter; use it for installed
Homebrew checks, not the raw `.venv/bin/python`. Importing `mssql_python` can
succeed while encrypted connections fail to load OpenSSL. Keep CLI, Studio,
and tester Python selection consistent, and verify real SSL library loading
plus live connection JSON rather than treating an import as live readiness.

sqlpysim Windows tests use `smoke-test.ps1` and `full-test-suite.ps1`.
Native Linux/WSL Bash suites are supported for both tools, so PowerShell is not
required. They take the target as options and work from any Linux VM,
container, or WSL distribution that can reach the server over TCP:

```bash
cd sqlpysim   # or sqlsim
bash ./smoke-test-linux.sh --server HOST --database DB \
  --username USER --password-file FILE
bash ./full-test-suite-linux.sh --server HOST --database DB \
  --username USER --password-file FILE
```

For token authentication, use `--token-file FILE` instead of the username and
password options. Secret files are read from their first line, and a Windows
CRLF ending is ignored. Every suite, PowerShell and Bash, hands the token or
password to the engine on stdin (`-T -`, `-P -`), so it never appears in a
process list. When adding a test, build its arguments from the suite's auth
array and launch the engine through the suite's launcher (`$runSqlsim`,
`$runSqlPySim`, or `with_secret`) so this stays true. All four suites support `--list-tests` and `--help`.
The sqlpysim suites also take `--python` and `--skip-install`. The sqlsim full
suite takes `--sqlsim`, `--skip-scale`, and `--stop-on-error`, and needs `jq`.
A WSL distribution in NAT mode cannot reach SQL Server on the Windows host via
`localhost`; target a reachable server name or address instead.

Studio `smoke-test.ps1` takes `-SkipBuild`, `-StartupOnly`, `-StudioExecutable`,
and `-QueryStoreDatabase`. `-StartupOnly` is what CI uses to verify a packaged
build starts without touching SQL Server. Interactive GUI coverage is manual and
tracked in `sqlsimstudio/MANUAL-TEST.md`.

Azure SQL targets are auto-detected by server name. Prefer `-UseToken` over
interactive authentication so runs stay non-interactive:

```powershell
$token = az account get-access-token --resource https://database.windows.net --query accessToken -o tsv
.\full-test-suite.ps1 -SkipBuild -Server myserver.database.windows.net -Database mydb -UseToken $token
```

## Fix validation tiers

Every bug fix goes through the tiers described in `BUILDING.md` ("Testing
tiers"). The default trigger is **"Guide me through a fix for issue #123."**
Treat that as a request to deliver the fix through Tier 1; the user should not
need to name the test tiers or separately ask for the push. Only stop earlier
if the user explicitly asks for a review, plan, local-only work, or to pause
before pushing.

1. **Scope.** Confirm the issue, intended branch and target PR, and affected
   tools. Check worktree status and leave unrelated changes out. For a
   security-sensitive fix, keep sensitive evidence out of public comments.
2. **Fix and verify.** Reproduce the report where practical, add a regression
   check that fails before the fix, and verify it passes afterward. Run the
   relevant tool builds and suites and record any coverage not run. For a live
   test failure, distinguish a product regression from a fixture mismatch
   with a control; don't lower thresholds or disable checks just to pass.
3. **Tier 0: ready to push.** Run the integrated gate (or its SQL-auth or
   token equivalent) from the repository root. Record a real security review
   when required. Verify the passing receipt against the exact commit tree
   with `.\scripts\check-fix.ps1 -VerifyReceipt -Base <tree>`. A targeted pass,
   a static-only receipt, or a receipt for a different tree is not enough to
   call a fix with live checks ready to push.
4. **Tier 1: pushed and validated.** After Tier 0 passes, commit the scoped
   fix and push it to the intended issue/release branch. Update its existing
   draft PR to `main`, or open a draft PR if there isn't one. Never push
   directly to `main` or force-push. A push that updates the PR automatically
   triggers Live CI; wait for its result and verify it is green for the pushed
   head SHA, not an earlier commit. If Tier 1 fails, diagnose and continue
   through the relevant fix and validation cycle.
5. **Release gates.** Record which Tier 2 checks apply and which are still
   pending. Tier 3 is release-candidate validation, not a per-fix push gate.
   Don't close the issue as fixed on `main`, merge, tag, or publish merely
   because the fix-branch checks passed.

At each handoff, report **branch/commit, last verified gate, next action,
and blocker (if any)**. With the default trigger, don't stop at the local
patch, after Tier 0, or while Tier 1 is merely queued. Finish by reporting
the green Tier 1 result for the exact pushed commit. Never merge, close the
issue, tag, or publish unless separately requested.

Tier 0 commands:

```powershell
.\scripts\check-fix.ps1 -Integrated          # or -Username/-PasswordFile, -TokenFile
.\scripts\check-fix.ps1 -StaticOnly          # no SQL Server available
```

The gate runs these checks for the changed tools, then writes
`.check-fix/receipt-<tree>.md` for the PR:

- gitleaks
- Cppcheck 2.13.0 (native Windows: `winget install Cppcheck.Cppcheck --version 2.13.0`; WSL is only a fallback)
- Bandit and pip-audit
- PSScriptAnalyzer
- build, unit, smoke, and full suites
- a quick `scripts/perf-ab.ps1`

It cannot review code itself. When it reports sensitive changes, run a security
review (for example the security-review agent), then rerun with
`-SecurityReview "<reviewer, date, outcome>"`. Add `-SecurityFindingsOpen`
while findings are unresolved. Open fixes as **draft** PRs to `main` so that
`Live CI (Tier 1)` and CodeQL run on every push. Never put vulnerability details
in a public PR.

## Suite parity

The PowerShell and native Bash suites are deliberate parity counterparts for
sqlsim and sqlpysim, so Linux and WSL users do not need PowerShell for the
supported test suites. Adding or changing a test in only one counterpart is a
defect. Check with:

```powershell
./scripts/check-suite-parity.ps1
```

## Plugin packages

Canonical skills live under `.github/skills/`. Plugin copies are generated.

```powershell
./scripts/sync-plugins.ps1      # after editing a canonical skill
./scripts/validate-plugins.ps1  # gate; also runs in CI
```

Never edit `plugins/<tool>/skills/` directly.

## Rules

1. Use each tool's own scripts. Do not call `cmake`, `msbuild`, or
   `dotnet publish` directly.
2. Never append `2>&1`, `> file`, or `| Select-String` to a tool invocation.
   Capture into a variable instead, or use the script's `-OutputFile`.
3. Supply exactly one authentication mode. Nothing defaults.
4. Keep credentials out of process arguments. Use `-P -` or `-T -` with
   redirected stdin where a script supports it.
5. Do not scale thread counts against a shared or production SQL instance.
6. Treat a failing test as a real defect until proven otherwise. Do not skip or
   disable tests to get a green run.

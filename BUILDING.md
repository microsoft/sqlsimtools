# Build sqlsimtools from source

Each sqlsimtools component builds independently. Use the build and publish
scripts in the component directory; they encode the supported toolchain,
architecture, output layout, and validation steps.

## Clone the repository

```powershell
git clone https://github.com/microsoft/sqlsimtools.git
cd sqlsimtools
```

For runtime installation without a source checkout, use
[INSTALL.md](INSTALL.md) instead.

## Build sqlsim

### Windows

Prerequisites:

- Visual Studio 2022 or 2026 with C++ build tools
- CMake 3.15 or later
- Windows SDK
- Microsoft ODBC Driver 18 for SQL Server

```powershell
cd sqlsim
.\check-prerequisites.ps1
.\build.ps1 -Clean -Architecture x64
.\build\x64\Release\sqlsim.exe --version
```

Use `-Architecture ARM64` to build the Windows ARM64 Public Preview binary.
See [sqlsim/BUILD.md](sqlsim/BUILD.md) for debug builds and additional options.

### Ubuntu 24.04/26.04 LTS x64

```bash
cd sqlsim
bash ./check-prerequisites-linux.sh --require-driver
bash ./build-linux.sh --clean
./build/linux-x64/sqlsim --version
```

See [sqlsim/BUILD.md](sqlsim/BUILD.md) for required packages and experimental
macOS instructions.

### Offline replay storage checks

Normal sqlsim builds also compile `replay-parser-tests`, which does not connect
to SQL Server. From the `sqlsim` directory after building:

```powershell
.\build\x64\Release\replay-parser-tests.exe
.\build\x64\Release\replay-parser-tests.exe --spool-failure
.\test-replay.ps1 -SkipOnline
```

```bash
./build/linux-x64/replay-parser-tests
./build/linux-x64/replay-parser-tests --spool-failure
```

Pass `--large` to validate 321,327 events in a roughly 397 MB generated capture,
or `--multi-gb` for a roughly 2.33 GB capture. Both force a 16 MiB retained-data
budget and check session traversal and stress ordering. The multi-GB case needs
several GB of free temporary disk space; fixtures and private spools are cleaned
up automatically. These checks do not replace live smoke/full suites or actual
ARM64 execution.

## Prepare sqlpysim

sqlpysim is Python source and does not require compilation.

Windows environments that require Microsoft's package-feed proxy should
[configure pip first](sqlpysim/BUILD.md#microsoft-package-feed-proxy-windows).

```powershell
cd sqlpysim
python -m venv .venv
.\.venv\Scripts\Activate.ps1
python -m pip install --upgrade pip
python -m pip install -r requirements.txt
python .\sqlpysim.py --version
```

On Linux, activate the environment with `. .venv/bin/activate`. See
[sqlpysim/BUILD.md](sqlpysim/BUILD.md) and
[sqlpysim/SETUP.md](sqlpysim/SETUP.md) for platform dependencies and tests.

## Build sqlsim Studio

### Windows x64

```powershell
cd sqlsimstudio
.\build.ps1
.\build\win-x64\sqlsimstudio.exe
```

### Ubuntu x64

```bash
cd sqlsimstudio
bash ./build-linux.sh
./build/linux-x64/sqlsimstudio
```

Studio builds are self-contained and include the matching native sqlsim binary.
See [sqlsimstudio/README.md](sqlsimstudio/README.md) for the supported platform
matrix and package contents.

### macOS ARM64 candidates and Homebrew releases

Starting with 1.1.0, all three tools are Public Preview on macOS 15+ Apple
Silicon via [Homebrew](INSTALL.md#install-on-macos-arm64-homebrew).
The normal release workflow calls
[`release-macos.yml`](.github/workflows/release-macos.yml), reusing the source
workflow below before building and fresh-runner testing the versioned bottle.
Both RC and tag builds validate install/offline/startup/uninstall/reinstall;
only tags create a draft release. See [release tooling](release/README.md#macos-homebrew-releases)
for public asset names and the distinction between cached candidate checks
and post-publication public-URL validation.

The [macOS preview workflow](.github/workflows/sqlsim-macos-arm64-private-preview.yml)
builds all three tools on a macOS 15 Apple Silicon runner using their existing
build and publish scripts. Its legacy filename and internal artifact names
retain `private-preview` for automation compatibility. To build a development candidate without
creating a tag or public release:

```powershell
gh workflow run sqlsim-macos-arm64-private-preview.yml --repo microsoft/sqlsimtools --ref main
```

The `sqlsimtools-macos-arm64-private-preview` Actions artifact contains:

| Archive | Intended use |
| --- | --- |
| `sqlsim-macos-arm64-private-preview.tar.gz` | Complete native CLI overlay, including its macOS preview guide |
| `sqlpysim-macos-arm64-private-preview.tar.gz` | Complete Python source overlay, including its macOS preview guide |
| `sqlsimstudio-macos-arm64-private-preview.tar.gz` | Self-contained Studio with both engines and its macOS preview guide |
| `sqlsimtools-macos-arm64-tester-kit.tar.gz` | Self-contained installation of all tools plus shared offline, smoke, and full suites, fixtures, and a JSON-reporting runner |

The artifact also contains `SHA256SUMS` and `BUILD-INFO.txt`; each archive
includes the same build receipt. Distribute packages from the same successful
run to the invited cohort. Downloading Actions artifacts requires signing in
to GitHub, and the artifacts expire according to repository retention settings.
Development artifacts in this public repository are not confidential.

The workflow extracts each archive before validation, runs CLI help/version
and layout checks, verifies Studio and its native engine are ARM64, and runs
Studio's offline startup smoke test. This does not validate live SQL
connectivity, workload execution, Finder launch, signing, or notarization.
Use public Homebrew instructions for releases and report sanitized issues.
These unversioned development candidate archives are not public release assets.

The tester kit extracts into a new folder and does not require a checkout.
Its [README](release/macos-tester-README.md) documents dependencies, offline
checks, explicit live/load-test consent, and reports. CI runs the offline tier
from the extracted kit, not from source-tree paths. Relevant pull requests also
run the macOS workflow. Prior hosted live SQL evidence and remaining human
Mac/browser gaps are recorded in [RELEASE-PLAN-1.1.0.md](RELEASE-PLAN-1.1.0.md).
See [MACOS-SUPPORT-PLAN.md](MACOS-SUPPORT-PLAN.md) for current maintenance policy
and the superseded historical promotion proposal.

### Studio Ubuntu x64 and Windows ARM64 validation

Both platforms become Public Preview in 1.1.0. The normal release workflow
publishes standalone `sqlsimstudio-<version>-linux-x64.tar.gz` and
`sqlsimstudio-<version>-win-arm64.zip` packages. It builds native Windows ARM64,
then verifies extracted public archives on fresh Windows ARM64 and Ubuntu
24.04/26.04 runners. The Linux archive is unchanged between Ubuntu targets.
See [public package validation](release/README.md#public-standalone-studio-packages).

For the **native Windows ARM64 engine gate** without building Studio kits:

```powershell
gh workflow run studio-private-preview.yml --repo microsoft/sqlsimtools `
  --ref 1.1.0 -f arm64_engines_only=true
```

This requires VS 2026 on `windows-11-arm`, performs clean x64 and ARM64 builds,
checks native ARM64 PowerShell, executable and ODBC DLL architectures, and
executes replay parser/storage/large-capture checks, offline replay/file-path
checks, and native Python 3.11 / `mssql-python==1.19.0` unit tests.
The `native-arm64-validation` artifact records the tested commit, environment,
driver versions, completed checks, and explicit live-test status.
This mode is offline: it does **not** pass the SQL connectivity/authentication
release gate. Live ARM64 clients need a dedicated remote SQL target; see
[`scripts/test-windows-arm64.ps1`](scripts/test-windows-arm64.ps1) usage in
[`scripts/README.md`](scripts/README.md#native-windows-arm64-validation).
The PowerShell smoke/full/replay suites accept `-SqlsimExecutable`; the full
suite forwards it to smoke. Explicit relative paths are caller-relative,
including paths containing spaces or literal brackets. Use `-SkipBuild` after
building; Windows smoke/full defaults remain x64.
Smoke connection and performance checks honor the supplied server, database
and authentication; remote tests do not implicitly connect to localhost or
run performance queries against Azure SQL's logical `master` database.

To execute the live ARM64 gate with a **temporary Entra-only Azure SQL target**
and automatic verified teardown, use the controller from the repository root:

```powershell
.\scripts\azure-arm64-live-validation.ps1 -Action Run -Ref 1.1.0
```

Azure CLI and GitHub CLI must be signed in with provisioning/RBAC and dispatch
permissions. The target is billable serverless compute/storage until deleted.
The controller uses GitHub OIDC (no SQL password or repository secret), restricts
the firewall to the exact runner IP, downloads evidence, and deletes its
dedicated server/database, identity/federation, firewall, and role assignments.
See [receipt recovery and safety rules](scripts/README.md#ephemeral-arm64-live-sql--oidc).

For Windows ARM64 **SQL authentication** against a separate disposable SQL Server
2025 VM fixture, use:

```powershell
.\scripts\azure-arm64-live-validation.ps1 -Action Run -Target SqlServerVm -Ref 1.1.0
```

This uses a billable D16s v5 VM, run-only GitHub SQL secret, and one runner IPv4/32
SQL rule, then deletes all owned VM/network/disk resources and the secret.
It does not alter or validate Entra/Conditional Access or the Azure SQL target.
See [credential handling, costs and recovery](scripts/README.md#disposable-windows-arm64-sql-authentication).

For a fresh **Azure SQL Database with SQL authentication**, instead of a VM:

```powershell
.\scripts\azure-arm64-live-validation.ps1 -Action Run -Target AzureSqlSqlAuth -Ref 1.1.0
```

The billable serverless target uses a run-only secret, ARM secure parameter file,
validated TLS and one exact runner-IP SQL firewall rule, then verifies complete
target/secret deletion. It stops if Azure policy requires private-only or
Entra-only access; it does not change those policies. See
[Azure SQL authentication, costs and recovery](scripts/README.md#temporary-azure-sql-database-with-sql-authentication).

The [Studio preview workflow](.github/workflows/studio-private-preview.yml)
builds with the existing sqlsim and Studio scripts on Ubuntu 24.04 x64 and a
native Windows 11 ARM64 runner. Both use native Python 3.11 and the pinned
`mssql-python` wheel, not Python emulation. It runs on relevant PR/main changes
and can also be dispatched:

```powershell
gh workflow run studio-private-preview.yml --repo microsoft/sqlsimtools --ref main
```

The final `sqlsimstudio-ubuntu-windows-arm64-private-preview` artifact is uploaded
only after native architecture/layout checks, runner refusal/failure-report
tests, and extracted-kit offline checks pass on both targets, plus an unchanged
Ubuntu 24.04-built archive passes on Ubuntu 26.04. Its platform subdirectories
contain a self-contained tester kit, `SHA256SUMS`, and `BUILD-INFO.json`.
Windows uses ZIP; Ubuntu uses tar.gz so executable permissions survive.

The [kit README](release/studio-preview-tester-README.md) covers setup, examples,
manual browser checks, explicit live/load consent, credential files, and reports.
These legacy-named development validation kits are distinct from the versioned
public packages. Actions artifacts require GitHub sign-in and expire; they are
not confidential. Use public issues for sanitized testing feedback.

Maintainers own these repeatable native build and offline package gates. Before
release sign-off, separately record available maintainer-controlled live smoke/full results,
authentication/SQL-target coverage, real browser and clean-install evidence,
and signing/distribution limitations. Public Preview was explicitly approved
without treating unperformed browser/desktop/live acceptance as passed. As with
the [macOS support plan](MACOS-SUPPORT-PLAN.md), volunteers supplement rather
than replace maintainer validation. No live backend,
credentials, or infrastructure is selected or provisioned by this workflow.

## Prepare for source testing

After building sqlsim and preparing sqlpysim, run the shared test preflight
from the repository root:

```powershell
.\scripts\check-test-prerequisites.ps1
```

The preflight verifies the native binary, Python 3.10 or later,
`mssql-python`, ODBC connectivity, and the AdventureWorksLT test fixture. When
AdventureWorksLT is missing from a local SQL Server, it downloads Microsoft's
SQL Server 2019-compatible sample backup and restores it into the instance's
default data and log directories. The operation is idempotent: an existing
database is validated rather than replaced.

Automatic `.bak` restore is deliberately limited to a local SQL Server. For a
remote server or Azure SQL target, create or import AdventureWorksLT first and
then validate it without allowing provisioning:

```powershell
.\scripts\check-test-prerequisites.ps1 `
    -Server myserver -SkipDatabaseProvisioning
```

The fixture must contain the standard 295 `SalesLT.Product` rows and 847
`SalesLT.Customer` rows. A database with the right name but different contents
fails validation rather than being overwritten.

To compare the native and Python engines after preflight:

```powershell
.\scripts\check-engine-parity.ps1
```

The parity script invokes the shared preflight itself, so missing prerequisites
or a bad fixture fail before any scenario can be counted as a match.

Before building sqlsim or running the Bash suites under WSL, include the Linux
toolchain and driver checks:

```powershell
.\scripts\check-test-prerequisites.ps1 -IncludeLinux
```

This invokes `sqlsim/check-prerequisites-linux.sh --require-driver` inside WSL.
It requires Ubuntu 24.04 or 26.04 x64, `build-essential`, CMake,
`unixodbc-dev`, and Microsoft ODBC Driver 18. The preflight reports the
repository-supported `apt-get` command when build packages are missing.

## Testing tiers

Every fix, on any branch name (including private or customer fix branches),
moves through four tiers. Security is checked at every tier, starting before
the first push.

| Tier | When | Where | What runs | Gate |
|---|---|---|---|---|
| 0: Commit gate | Before every push of a fix | Developer machine | `scripts/check-fix.ps1`: secret scan, static analysis, dependency audit, security-review acknowledgment, build, unit, smoke, and full suites, quick performance A/B | Passing receipt for the pushed tree (optional pre-push hook) |
| 1: Pull request | Every push to a pull request into `main`, including drafts | GitHub Actions | Existing offline CI, CodeQL, and `Live CI (Tier 1)`: live suites against a SQL Server 2025 container plus a coarse performance guard | Green checks; `Live CI result` always reports |
| 2: Platform and Azure | On demand before merge, when the change touches Azure, Entra, TLS, scale, or a platform | Azure or dispatched workflows | Azure SQL token suites, native ARM64, macOS Homebrew, 1024-thread scale | Results recorded in the PR |
| 3: Release candidate | Before tagging | Maintainer plus `release.yml` dispatch | Full matrix, Studio manual acceptance, precise performance A/B | [Validate a release candidate](#validate-a-release-candidate) |

The recommended flow for a patch release:

1. Create the release branch (for example `1.2.1`) from `main`.
2. Commit each fix, run Tier 0, and push. Pushing a branch alone triggers no
   workflow.
3. Open a **draft** pull request from the release branch to `main` early.
   Every later push reruns Tier 1. Do not merge until the release is ready.
4. Run Tier 2 for the areas the fixes touch, then Tier 3, then mark the pull
   request ready, merge, and tag.

### Tier 0: commit gate

```powershell
# Full gate against local SQL Server with Windows authentication
.\scripts\check-fix.ps1 -Integrated

# SQL authentication or an access token (secrets are read from files)
.\scripts\check-fix.ps1 -Username sa -PasswordFile C:\secrets\sa.txt
.\scripts\check-fix.ps1 -Server myserver.database.windows.net -Database mydb -TokenFile C:\secrets\token.txt

# Static checks, builds, and offline tests only (no SQL Server needed)
.\scripts\check-fix.ps1 -StaticOnly

# Block pushes that have no passing receipt for the pushed tree
.\scripts\check-fix.ps1 -InstallHook
```

The gate compares the working tree, including uncommitted and untracked files,
with the merge base of `-Base` (default `origin/main`) and runs only checks for
the tools that changed:

| Category | Check | Applies to |
|---|---|---|
| Security | gitleaks on changed files and branch commits | Always |
| Security | Cppcheck with the CI settings (native Windows or Linux; WSL fallback on Windows) | sqlsim |
| Security | Bandit and pip-audit in a private venv with pinned requirements | sqlpysim |
| Security | Vulnerable NuGet package scan | Studio |
| Security | PSScriptAnalyzer at Error severity | Changed PowerShell |
| Security | Security-review acknowledgment | Authentication, TLS, token, credential, or connection code |
| Tests | Build, offline unit tests, smoke suite, full suite (`-SkipScale`) | Each changed tool |
| Tests | PowerShell/Bash suite parity | Changed suites |
| Performance | `scripts/perf-ab.ps1` quick mode (5 alternating pairs, first discarded) against the latest release; a scenario that appears to regress gets a confirmation round before failing | Engine source changes |

A script cannot perform a security review. When sensitive code changes, run
one (for example the Copilot security-review agent, or a second maintainer)
and record it:

```powershell
.\scripts\check-fix.ps1 -Integrated -SecurityReview 'security-review agent 2026-12-29: no findings'
# Unresolved findings keep the gate failing until fixed or explicitly accepted
.\scripts\check-fix.ps1 -Integrated -SecurityReview 'security-review agent 2026-12-29: 1 open' -SecurityFindingsOpen
```

The gate writes `.check-fix/receipt-<tree>.json` and `.md`, keyed to the git
tree of the tested content, so the receipt still matches after you commit the
same files. Paste the Markdown receipt into the pull request. Keep
vulnerability details out of public pull requests; report them through
[SECURITY.md](SECURITY.md). `.check-fix/` also caches the Python venv and
release baselines and is ignored by git.

#### Tier 0 prerequisites

Install these once, in addition to each tool's build prerequisites. A missing
tool fails its check; the gate never skips it.

| Tool | Windows | Ubuntu |
|---|---|---|
| gitleaks | `winget install Gitleaks.Gitleaks` | Release binary from [gitleaks](https://github.com/gitleaks/gitleaks/releases) |
| Cppcheck 2.13.0 | `winget install Cppcheck.Cppcheck --version 2.13.0` | `sudo apt-get install cppcheck` (24.04) |
| PSScriptAnalyzer | `Install-Module PSScriptAnalyzer -Scope CurrentUser` | Same, in PowerShell 7 |
| Python 3.10+ | `winget install Python.Python.3.12` | `sudo apt-get install python3 python3-venv` |
| GitHub CLI (release baselines) | `winget install GitHub.cli`, then `gh auth login` | See [cli.github.com](https://cli.github.com/) |
| .NET 10 SDK (Studio changes) | `winget install Microsoft.DotNet.SDK.10` | See [Microsoft Learn](https://learn.microsoft.com/dotnet/core/install/linux-ubuntu) |

Pin Cppcheck to 2.13.0, the version CI installs on Ubuntu 24.04; other versions
can report different findings. The gate looks for Cppcheck on `PATH`, then in
`%ProgramFiles%\Cppcheck` (the Windows installer does not update `PATH`), and
finally inside the WSL distribution named by `-WslDistribution` (default
`Ubuntu`). WSL is optional. Bandit and pip-audit need no install; the gate
places them in its own venv under `.check-fix/`. Tier 0 live checks also need a
reachable SQL Server target; use `-StaticOnly` without one.

### Tier 1: pull request CI

[`live-ci.yml`](.github/workflows/live-ci.yml) runs on every pull request to
`main`, including drafts, and on demand with
`gh workflow run live-ci.yml --ref <branch> -f engines=all`, which also works
in a private fork. For each changed engine it:

1. Starts a disposable SQL Server 2025 container with Podman
   ([`scripts/ci/start-sqlserver-container.sh`](scripts/ci/start-sqlserver-container.sh))
   with a random, masked `sa` password that never appears on a command line.
   Windows developers can run the same fixture inside Ubuntu on WSL 2; see
   [the sqlsim build guide](sqlsim/BUILD.md).
2. Runs the native Linux smoke and full suites with SQL authentication.
   sqlsim uses `--skip-scale`; Azure-only and Windows-authentication tests
   skip.
3. Runs `scripts/perf-ab.ps1` against the latest release asset and fails if
   median throughput drops by more than 25% in either scenario. Hosted
   runners are noisy, so this catches gross regressions only. The JSON report
   is uploaded as a `perf-<engine>` artifact.

The `Live CI result` job always runs, so it can be marked required in branch
rules even when engine jobs are skipped. The existing path-filtered offline
workflows and GitHub's default CodeQL setup run on the same pull request;
CodeQL is the authoritative static security analysis for C++, Python, C#,
JavaScript, and workflows.

### Tier 2: platform and Azure validation

Run before merging when the change touches the relevant area:

| Area | Run |
|---|---|
| Azure SQL, Entra, access tokens, TLS to Azure | `full-test-suite.ps1 -UseToken` for sqlsim and sqlpysim against Azure SQL ([Test](#prepare-for-source-testing)); or `scripts/azure-arm64-live-validation.ps1 -Action Run -Target AzureSqlSqlAuth` |
| Native Windows ARM64 | `gh workflow run studio-private-preview.yml -f arm64_engines_only=true`, then [ARM64 live validation](scripts/README.md#native-windows-arm64-validation) |
| macOS ARM64 Homebrew | `scripts/azure-arm64-live-validation.ps1 -RunnerPlatform MacOSArm64` ([details](scripts/README.md#macos-homebrew-installed-tool-validation)) |
| 1024-thread scale | [On-demand Azure live validation](#on-demand-azure-live-validation) |
| Studio | `sqlsimstudio/smoke-test.ps1` against a live target and the relevant `MANUAL-TEST.md` sections |

### Tier 3: release candidate

Before tagging, follow [Validate a release candidate](#validate-a-release-candidate)
and add a precise performance comparison on a dedicated, idle client and
server:

```powershell
.\scripts\perf-ab.ps1 -Mode Precise -Baseline <previous-release-binary> `
    -Candidate .\sqlsim\build\x64\Release\sqlsim.exe -Integrated -TrustServerCertificate `
    -OutputFile perf-precise.json
```

Precise mode runs eight alternating pairs, discards the first, and reports the
median delta and spread for each scenario. Treat a delta smaller than the
spread as noise. In either mode, a scenario that falls past the threshold is
re-measured with `-ConfirmPairs` more pairs (default: the same number again;
`0` disables) and judged on all kept samples, so one bad sample from a busy
machine cannot fail the gate on its own.

## On-demand Azure live validation

For the 1024-connection gate that has not passed on the standard four-core
GitHub runner, [`scripts/azure-live-validation.ps1`](scripts/azure-live-validation.ps1)
provides a larger dedicated Ubuntu VM fixture. Its default action is a read-only
subscription/SKU/quota/image check. An explicit `-Action Run` provisions or
starts the VM, runs the unchanged suites, downloads logs, and deallocates it,
with an Azure auto-shutdown backstop. This does not require organization-level
GitHub runner permissions.

See [setup, cost warnings, and commands](scripts/README.md#on-demand-azure-validation-vm).
The 2026-12-05 UTC Run Command validation passed native full 210/210, including
both unchanged 1024-connection cases, and all selected Python suites.
See [source and driver evidence](RELEASE-PLAN-1.1.0.md#azure-vm-scale-validation-2026-12-05-utc).
This resolves the native Ubuntu scale gate on the larger fixture, not the
four-core hosted workflow or Azure SQL authentication coverage. Deallocation
was independently verified; disks, public IP, and Blob storage remain billable.

## Install a source build into a project

To build sqlsim from this checkout and install it, with its manual, examples,
workspace skill, and Workload Builder, into an existing project on Windows, run
one command from the repository root:

```powershell
.\scripts\install-local.ps1 -Workspace C:\myproject -Build
```

Add sqlpysim with `-Tool sqlsim, sqlpysim`, choose a build with
`-Architecture x64` or `-Architecture ARM64`, and add `-Clean` for a clean
build. The script checks prerequisites, builds, installs, validates the result
without a database, and prints a receipt with the installed version and paths.

Installing never deletes project files, and keeps any files you added under
`sqlsim/examples` or `sqlpysim/examples`. If a file the release installs
already exists with different contents, such as a skill you edited, the script
lists it and stops before writing anything. Preview first, then replace those
files deliberately:

```powershell
.\scripts\install-local.ps1 -Workspace C:\myproject -Preview
.\scripts\install-local.ps1 -Workspace C:\myproject -Force
```

VS Code usually discovers the installed skill and Workload Builder without a
reload. If either does not appear in chat, run **Developer: Reload Window**.

On Ubuntu, build with `bash sqlsim/build-linux.sh`, then install with
`bash sqlsim/publish-linux.sh --skip-build --release-dir <project>`. It follows
the same rules and accepts `--preview` and `--force`.

To re-check an installed project at any time, without a database:

```powershell
.\release\validate-package-layout.ps1 -InstallRoot C:\myproject `
    -Tool sqlsim -SqlsimExecutable sqlsim/x64/sqlsim.exe
```

It checks the package layout, skill and Workload Builder frontmatter, the
binary's architecture, `--help` and `--version`, and that every option the help
lists is documented in the manual.

## Create local release-shaped output

The root local-publish orchestrator stages sqlsim and sqlpysim into one
project-overlay tree:

```powershell
cd release
.\publish.ps1 -PublishAll
```

To reuse existing native binaries:

```powershell
.\publish.ps1 -PublishAll -SkipBuild
```

Output is staged under `release/sqlsimtools/1.0/`. That directory is ignored by
Git and can be deleted after validation. The local orchestrator does not create
a GitHub Release and does not publish Studio.

Each tool can also be staged independently:

```powershell
cd sqlsim
.\publish.ps1
```

```powershell
cd sqlpysim
.\publish.ps1
```

The publish scripts include the runtime, manual, examples, `AGENTS.md`, the
workspace skill, and the shared Workload Builder in the release-shaped layout.
The `release/sqlsimtools/` staging tree is disposable and is refreshed on every
publish. Publishing anywhere else, with `-ReleaseDir`, follows the project
install rules above: nothing is deleted, files that differ require `-Force`,
and `-Preview` lists the changes without writing. Both publishers accept
`-ReportPath` to write a JSON record of created, replaced, unchanged, and kept
files.

To test those rules offline, run `.\release\test-overlay-install.ps1` after
building sqlsim, or `bash release/test-overlay-install-linux.sh` on Ubuntu.
sqlsim CI runs both.

## Validate a release candidate

The authoritative release process is
[`.github/workflows/release.yml`](.github/workflows/release.yml). Before a real
release, run it manually with an RC version:

```powershell
gh workflow run release.yml --repo microsoft/sqlsimtools --ref main `
    -f version=1.0.0-rc1
```

A manual run builds and validates downloadable GitHub Actions artifacts. It
does not create a tag or GitHub Release.

Validate at least:

- Every expected Windows and Linux asset exists, with and without the version in its name.
- Archives extract without an extra wrapper directory.
- The workflow's `validate-package-layout.ps1` step passed for every archive.
  It checks layout, frontmatter, binary architecture, `--version`, `-h`, and
  that the help and the manual list the same options.
- `.github/skills/<tool>/SKILL.md` is present.
- The sqlsimtools package contains `sqlsimstudio/sqlsimstudio.exe`, the
  complete sqlsim x64 and sqlpysim packages, and
  `.github/skills/sqlsimstudio/SKILL.md`.
- `.github/agents/sqlsimtools-workload-builder.agent.md` is present.
- `<tool>/AGENTS.md`, manuals, examples, licenses, and notices are present.
- A smoke workload succeeds against a dedicated test database.

## Publish a version

Make each change on a branch from `main` (`fix/`, `feat/`, `chore/`, or
`docs/`) and merge it through a pull request once CI passes. Routine commits and
merges never create a release.

sqlsimtools uses semantic version tags:

- Patch: compatible bug fix, such as `v1.0.1`
- Minor: compatible feature, such as `v1.1.0`
- Major: breaking CLI or output change, such as `v2.0.0`

Bump the version in the pull request that prepares the release. It lives in
`sqlsim/include/version.h`, `sqlsim/CMakeLists.txt`, `sqlpysim/sqlpysim.py`,
`sqlpysim/setup.py`, and `sqlsimstudio/server/SqlsimStudio.csproj`. Confirm all
five match the tag you plan to push; the Release workflow refuses to build when
they differ:

```powershell
.\release\check-release-version.ps1 -Version v1.0.1
```

After the RC artifacts pass validation, tag the exact tested commit:

```powershell
git checkout main
git pull
git tag v1.0.0
git push origin v1.0.0
```

The tag starts the Release workflow. It rebuilds every public asset and creates
a draft GitHub Release with generated notes. Review the draft and its assets,
then publish it in the GitHub Releases UI.

Do not move a published tag, replace assets for an existing version, or delete
older releases. Publish a new patch version instead. GitHub Releases remains
the download and version-history page, and `main` represents the latest
released source.

See [Using sqlsimtools with agents](USING-WITH-AGENTS.md) for plugin, skill,
and Workload Builder packaging behavior.

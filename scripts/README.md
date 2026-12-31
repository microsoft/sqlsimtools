# Repository maintenance scripts

These scripts perform cross-tool repository checks and maintenance. They are
not shipped as part of sqlsim, sqlpysim, or sqlsim Studio.

Run them from the repository root:

| Script | Purpose |
| --- | --- |
| `azure-live-validation.ps1` | Previews or runs validation on a dedicated on-demand Azure VM, downloads logs, and deallocates it |
| `azure-arm64-live-validation.ps1` | Runs native ARM64 live tests with an ephemeral Azure SQL/OIDC or SQL Server 2025 VM target, then verifies resource/credential deletion |
| `check-fix.ps1` | Tier 0 commit gate: secret scan, static analysis, dependency audit, security-review acknowledgment, tests, and a quick performance A/B; writes a receipt ([testing tiers](../BUILDING.md#testing-tiers)) |
| `check-engine-parity.ps1` | Checks shared sqlsim and sqlpysim command behavior |
| `check-suite-parity.ps1` | Confirms Windows and Linux test suites cover the same tests |
| `check-test-prerequisites.ps1` | Checks prerequisites used by repository test workflows |
| `ensure-adventureworkslt.ps1` | Verifies or prepares the AdventureWorksLT test database |
| `get-project-stats.ps1` | Reports release downloads, website click-throughs, 14-day repository traffic, and stars (`-Json` for automation) |
| `install-local.ps1` | Builds and safely installs selected tools into another workspace |
| `perf-ab.ps1` | Paired baseline/candidate throughput comparison; quick mode for Tiers 0-1, precise mode for release candidates |
| `set-welcome-discussion.ps1` | Configures the repository welcome discussion |
| `sync-plugins.ps1` | Copies canonical public skills into generated plugin packages |
| `test-windows-arm64.ps1` | Verifies native ARM64 engines and runs offline checks; optional dedicated-target live suites |
| `validate-plugins.ps1` | Validates skills, plugin manifests, generated copies, and marketplaces |
| `ci/start-sqlserver-container.sh` | Starts a disposable SQL Server 2025 container with a random masked password for `live-ci.yml` |

## Native Windows ARM64 validation

### macOS Homebrew installed-tool validation

Human desktop/Gatekeeper acceptance remains a separate 1.1.0 release gate.
It does not block automated installation or live SQL testing.

First dispatch `sqlsim-macos-arm64-private-preview.yml` on the candidate ref.
After that source/tester-kit run succeeds, validate its exact package using:

```powershell
gh workflow run homebrew-macos-preview.yml --repo microsoft/sqlsimtools `
    --ref 1.1.0 -f source_run=<successful-macOS-source-run>
```

This builds a bottle and installs it on a second, fresh Apple Silicon runner.
It verifies the bottle receipt, installed CLI/driver checks, Python unit tests,
Studio startup/offline suite, and uninstall/reinstall. It retains Actions
artifacts only: the candidate URLs are placeholders backed by the runner cache,
not public downloads. No tag, release, or published preview asset is changed.

For **explicitly approved, billable** live validation, reuse the existing
ephemeral controller and its verified cleanup contract:

```powershell
.\scripts\azure-arm64-live-validation.ps1 -Action Run -Target AzureSqlSqlAuth `
    -RunnerPlatform MacOSArm64 -MacOSBuildRun <successful-macOS-source-run> `
    -ConnectionPolicy Redirect -Ref 1.1.0
```

The source run must have passed on the exact requested ref's commit before
provisioning. Only this macOS runner's evidenced IPv4 addresses are allowed; credentials
use a run-only secret and a private file, never process arguments. Installed
native/Python/Studio smoke and full suites run without test retries.
macOS runners can use different outbound addresses for HTTPS and SQL. Before
opening ingress, the workflow uses four certificate-validating `-N m` bursts
of 128 connection attempts against the closed firewall. The controller checks
the retained raw rejection JSON and allows at most four individually observed
client IPv4 addresses, with a separate exact-IP rule for each. After opening
gateway ingress, a second bounded phase exercises actual redirected queries
and evidences any additional backend-path egress before test suites start.
Closed-firewall probes cannot reach that backend path. Sampling one
connection is also insufficient: macOS SQL egress can vary under concurrency.
HTTPS IP-discovery services are not SQL egress evidence. Unrelated errors,
unverified addresses, larger sets, and Azure's broad `0.0.0.0` rule are rejected
rather than opening a range or bypassing policy.
The bottle's private `python` launcher exposes its Homebrew OpenSSL dependency
only to the Python process. Both the sqlpysim CLI and Studio use this launcher,
as does installed-package validation: a successful driver import alone does
not prove its dynamically loaded SSL libraries are reachable. The formula test
loads both OpenSSL libraries, and live readiness retains the actual Python
connection JSON before smoke/full execution.
The fresh live runner installs ODBC Driver 18, GNU coreutils (`gtimeout`),
and `jq`; these test dependencies are not added to the product formula.
Native 1024-connection scale is excluded. Readiness alone is retried for five
minutes. The controller verifies fixture/secret deletion even on failure;
`-Action Cleanup -ReceiptPath <receipt>` recovers an interrupted run.
This covers macOS/Azure SQL/SQL authentication, not SQL Server 2025 or Entra
authentication. It does not imply human acceptance or promote macOS support.

For an explicit ODBC connection-recovery experiment, pass `-RetryCount 3
-RetryDelay 5` to `azure-arm64-live-validation.ps1 -Action Run -Target
AzureSqlSqlAuth`. Defaults remain unchanged (no explicit retry override).
The settings reach native sqlsim readiness/full/nested-smoke calls and are
recorded in runner JSON. They do not rerun failed tests or configure sqlpysim.

For a focused native x64/ARM64 connection comparison rather than another full
suite, use the same disposable lifecycle:

```powershell
.\scripts\azure-arm64-live-validation.ps1 -Action Run -Target AzureSqlSqlAuth `
  -CompareArchitectures -RetryCount 3 -RetryDelay 5 -Ref 1.1.0

# Same experiment on General Purpose provisioned compute (not serverless):
.\scripts\azure-arm64-live-validation.ps1 -Action Run -Target AzureSqlSqlAuth `
  -ComputeModel Provisioned -CompareArchitectures -RetryCount 3 -RetryDelay 5 -Ref 1.1.0

# Test Azure SQL Redirect instead of the default Proxy route:
.\scripts\azure-arm64-live-validation.ps1 -Action Run -Target AzureSqlSqlAuth `
  -ComputeModel Provisioned -CompareArchitectures -ConnectionPolicy Redirect `
  -RetryCount 3 -RetryDelay 5 -Ref 1.1.0
```

`-ComputeModel Provisioned` selects **GP_Gen5_2**, 2 fixed vCores, 32-GiB
storage and LRS backup, with no serverless minimum or auto-pause setting.
The controller verifies the actual returned tier/family/capacity/service
objective and retains the database configuration before publishing credentials.
Provisioned compute is billable continuously until the fixture is deleted.
The existing serverless default and the guarded teardown contract are unchanged.
`-ConnectionPolicy Redirect` opts into Azure SQL's direct backend route instead
of Proxy. The selected policy is read back, verified and retained. Redirect
needs outbound gateway/backend access (including TCP 1433 and 11000-11999);
the controller does not change client network policies or widen SQL ingress.
See [Azure SQL connection architecture](https://learn.microsoft.com/azure/azure-sql/database/connectivity-architecture).
For hosted Azure SQL validation, explicitly select **Redirect**: the
[focused native ARM64/x64 run](https://github.com/microsoft/sqlsimtools/actions/runs/47871120422)
passed all 30 sqlsim trials and ten independent controls, while the
[Proxy control run](https://github.com/microsoft/sqlsimtools/actions/runs/47868090187)
reproduced initial connection resets in both clients. This is evidence for the
tested routing choice, not proof of the reset's source or a full-suite pass.

Two native hosted runners execute sequentially against the same new database,
using matching ODBC Driver 18.7.1.1, VS 2026 and published source. Each runs five rounds
of `SELECT * FROM sys.objects` at 1, 3 and 25 connections, 10 iterations per
connection. Every failed trial is retained; only readiness is retried. Per-process
timeouts, a five-minute readiness deadline and a ten-minute trial deadline bound execution.
Evidence records hardware/process/PE/driver architecture, OS/image/compiler
versions, hashes, per-trial exit codes, timestamps, and complete engine output.
After each round, an independent .NET ODBC client opens 25 fresh connections
using the same Driver 18, credentials, retry and default certificate settings.
Each worker records SQL's `CONNECTIONPROPERTY('client_net_address')` and drains
the same metadata query ten times. Unique application/pool keys avoid reusing
connections. Five control trials retain per-worker phase, SQLSTATE/native error,
execution counts and server-observed client IPs, including failures without retries.
ODBC `ConnectRetryCount`/`ConnectRetryInterval` (the native `-retry` flags) configure
idle-connection resiliency, not an application-level retry of an initial login.
Neither client silently retries failed initial connection trials.
This tests shared driver/network behavior independently of sqlsim's connection
code; .NET scheduling and the additional address query are explicit differences.
Different runner OS/compiler/network paths remain confounders: a difference
correlates with the host/architecture, not proof of an ARM64 engine defect.

On disposable runners only, Packet Monitor captures TCP SYN/FIN/RST packets
on port 1433 across all stack components, truncated to 64 bytes in a 32-MiB
circular buffer. Unlike the earlier NIC-only/DNS-filtered capture, this includes
stack-local events and alternate SQL destinations; repeated stack events are
not independent resets. It still cannot attribute every driver error to a sender.
Redirect captures control packets on all ports so backend traffic is included;
only control-packet headers/abbreviated text are retained, never payload dumps.
Only abbreviated text (no hex payload or raw ETL) is uploaded, with seven-day
retention. ODBC API tracing is deliberately excluded because it can expose
credentials. The controller retains both result sets and Azure SQL connection/
CPU/worker/session metrics, then verifies deletion of the entire owned fixture,
run-only secret and private files. It opens only the two evidenced runner IPv4s;
it does not enable broad Azure-service access. `diagnostics_completed` means
all 30 sqlsim trials, ten independent control trials and tracing completed,
**not** that the live release gate passed.

Live bootstrap requires four simultaneous successful SQL connections within
the existing five-minute readiness deadline, so a freshly provisioned target is
ready for concurrency before the suites start. Readiness retries are logged;
the actual smoke/full tests are not retried or weakened.
The ephemeral controller retries transient read-only GitHub API failures up to
three times and uses the actual workflow conclusion, not a watcher's exit code.
If the artifacts API has just listed the exact runner-network artifact but its
archive endpoint returns HTTP 404, that download alone gets the same bounded
retry. Other 404/permission errors still fail immediately; SQL trials are not
rerun by this recovery.
The exact newly dispatched run's artifact-list API also gets up to three
attempts for HTTP 404 while GitHub makes that endpoint visible. Persistent
404s fail explicitly and trigger cleanup; unrelated endpoints are not retried.
Completion polling is bounded to 45 minutes; persistent API or permission errors
fail explicitly. Secret/cloud cleanup still proceeds if workflow inspection fails.
Python smoke tests use the configured server/database/authentication for explicit
target and certificate-option checks. The raw `-c` live check runs only with
integrated authentication: raw connection strings have no stdin-secret transport,
so SQL/token modes explicitly skip it rather than put credentials in argv.
The Python full suite likewise confines default-localhost probes to an actual
local integrated-auth target; configured remote runs never probe a runner-local
SQL instance. Windows-auth and raw integrated connection-string checks use the
configured server and database rather than hardcoded local defaults.
Both engines' PowerShell/Bash full-suite active-cancellation checks allow a
five-second whole-run deadline on Azure, versus one second on other targets,
because login consumes that deadline too. They still require two active-query
cancellations and less than four seconds of cleanup beyond the configured
deadline; a deadline reached during login is not accepted as active cancellation.

The [registered preview workflow](../.github/workflows/studio-private-preview.yml)
has an engine-only mode. It uses actual `windows-11-arm` hardware, VS 2026,
native PowerShell/Python, and Microsoft's ARM64 ODBC Driver 18 installer:

```powershell
gh workflow run studio-private-preview.yml --repo microsoft/sqlsimtools `
  --ref 1.1.0 -f arm64_engines_only=true
```

It builds both architectures from clean directories and executes the ARM64
parser/storage (including spool-failure and large-capture), replay CLI, file-path,
and Python unit checks. PE headers and the Python wheel/platform are checked
before execution to reject x64-emulation false passes. The artifact
`native-arm64-validation` contains JSON evidence, environment metadata, and
the dependency receipt. Job logs contain the detailed offline test output.
Neither this mode nor a successful local cross-build validates live SQL/auth.

On a native Windows ARM64 computer with dependencies installed and source built,
run the same checks from the repository root:

```powershell
.\scripts\test-windows-arm64.ps1 -OutputDirectory .\arm64-evidence

# Only against a dedicated, authorized remote test database:
$token = az account get-access-token --resource https://database.windows.net --query accessToken -o tsv
.\scripts\test-windows-arm64.ps1 -OutputDirectory .\arm64-live-evidence `
  -Live -Server myserver.database.windows.net -Database validation -UseToken $token
```

Run these inside PowerShell; do not put tokens/passwords in a child PowerShell
process's command line. `-Username` and `-Password` variables are an alternative
to `-UseToken`, not an additional authentication mode. Secrets reach the engines
on stdin through the existing suite launchers. Live mode runs native full
(including smoke), Python smoke, and Python full; native 1024-connection scale
cases are explicitly excluded. The evidence distinguishes offline success from
live success with scale excluded. Do not run full suites on shared/demo databases.
The workflow itself does not provision Azure infrastructure. Use the ephemeral
controller below rather than retaining a database, identity, or SQL password.

### Ephemeral ARM64 live SQL / OIDC

From PowerShell 7.4+ with Azure CLI and `gh` signed in:

```powershell
# Read-only capacity/plan check:
.\scripts\azure-arm64-live-validation.ps1

# Explicitly create, run against the published branch, and tear everything down:
.\scripts\azure-arm64-live-validation.ps1 -Action Run -Ref 1.1.0

# Recovery after an abrupt process termination; use the printed receipt:
.\scripts\azure-arm64-live-validation.ps1 -Action Cleanup -ReceiptPath C:\results\ephemeral-target.json
```

Run creates a new ownership-tagged resource group, user-assigned managed identity,
branch-specific GitHub OIDC federation, Entra-only SQL server, and a dedicated
`validation` database. The identity is the temporary SQL administrator, with
Reader at the new group and SQL Server Contributor at the new server only.
No tenant directory role, app secret, SQL password, or GitHub secret/variable is
created. Azure generates a disabled, system-managed SQL administrator as part
of Entra-only provisioning; SQL authentication is never enabled or used.
The federation subject prefix is read from GitHub's repository OIDC API, including
immutable owner/repository IDs when enabled. Do not replace it with a legacy
name-only subject or weaken the repository's OIDC settings.
The tenant must permit this federated workload identity to obtain tokens from
the hosted runner. `AADSTS53003` means Conditional Access denied token issuance:
retain the runner log for a tenant administrator to review the blocked sign-in,
and retry only after an approved identity/policy configuration is available.
Do not bypass the policy, enable SQL authentication, or substitute stored tokens
or client secrets. The controller still deletes the temporary target on failure.

The default target is East US 2, General Purpose Gen5 serverless, 0.5-2 vCores,
32-GiB storage, LRS backup, and 15-minute auto-pause. It is **billable**, including
storage while paused. Proxy connection policy uses TCP 1433. The hosted job adds
one exact IPv4 firewall rule (not "Allow Azure services"), verifies Entra-only
policy, obtains its own SQL token through OIDC, waits up to five minutes for
readiness, and runs native/Python live suites with scale excluded.

The controller downloads sanitized logs/JSON and, in `finally`, removes scoped
RBAC and deletes the dedicated group (SQL database/server, identity/federation,
and firewall). It verifies group absence and no remaining identity assignments.
It refuses deletion for mismatched ownership or unrelated resources.
The JSON receipt records test and teardown outcomes independently. A failed
suite is not accepted because cleanup passed, and cleanup failure is fatal.
Forced process termination can bypass `finally`: use the receipt recovery
command immediately. Auto-pause reduces compute exposure but does not replace
deletion. Do not dispatch `arm64_live_config` manually without its owning
controller and teardown plan.

### Disposable Windows ARM64 SQL authentication

To validate Windows ARM64 SQL execution without using an Entra identity on the
runner, select a **separate SQL Server 2025 fixture**, not the Entra-only Azure
SQL target:

```powershell
.\scripts\azure-arm64-live-validation.ps1 -Target SqlServerVm
.\scripts\azure-arm64-live-validation.ps1 -Action Run -Target SqlServerVm -Ref 1.1.0
```

This creates a fresh East US 2 Ubuntu 24.04 D16s v5 VM (16 vCPUs / 64 GiB),
64-GiB Standard SSD, and Standard public IPv4. They are **billable until deletion**.
SQL Server Developer uses the pinned `2025-CU11-ubuntu-24.04` container image.
The signed-in local Azure CLI provisions the fixture; the GitHub ARM64 runner
never signs in to Azure. No tenant policy, Entra identity, or Azure SQL policy
is changed.

The password is generated cryptographically for the run. A uniquely named
`SQLSIM_ARM64_SQL_<run-id>` repository Actions secret carries it to the live
step; it is never a workflow input, process argument, receipt, or log.
Private local bootstrap/key files and guest password files are temporary.
SQL clients receive credentials on stdin through the existing suite launchers.
The fixture uses encrypted connections with its self-signed certificate
trusted explicitly by the existing isolated SQL-auth test convention.

There is no SSH ingress and initially no public SQL ingress. The runner uploads
its IPv4/source/run evidence; the local controller checks it and opens TCP 1433
for that **one IPv4/32 only**. Native ARM64 full/nested smoke and native Python
smoke/full run with the 1,024-connection scale gate explicitly excluded.
This is SQL-auth execution coverage, **not Azure SQL/Entra coverage or macOS**.
Existing SQL-deny rules or an additional subnet NSG cause explicit failure
before publishing the SQL secret. The run-only NIC allow rule uses priority
1000; it does not override higher-priority organizational restrictions.
No managed policy changes, alternate-port mapping, or tunnel is attempted.
Use this mode only where the dedicated fixture has an approved ingress path.

The same guarded receipt/Cleanup flow removes the run-only GitHub secret and
deletes the complete dedicated group, including VM, disk, NIC, NSG, VNet and IP.
An automatically attached subnet NSG is included only if it belongs to this
dedicated group and references exclusively the owned fixture subnet, with no
other NIC/subnet attachments. Shared or unrelated resources still block deletion.
Secret deletion failure is surfaced even when Azure deletion succeeds; Cleanup
can recover the orphaned secret after the group is gone. Local sensitive files
are removed even on failure. Forced process termination still requires immediate
receipt recovery; never dispatch `arm64_sql_config` without its owning controller.
Permission to manage repository Actions secrets is required in addition to
Azure compute/network provisioning and GitHub workflow dispatch.

### Temporary Azure SQL Database with SQL authentication

For a fresh **Azure SQL Database** target rather than a SQL Server VM:

```powershell
.\scripts\azure-arm64-live-validation.ps1 -Target AzureSqlSqlAuth
.\scripts\azure-arm64-live-validation.ps1 -Action Run -Target AzureSqlSqlAuth -Ref 1.1.0
```

This uses East US 2 General Purpose Gen5 serverless, 0.5-2 vCores, 32-GiB storage,
LRS backup and 15-minute auto-pause. Compute/storage are **billable until deletion**.
The signed-in local Azure CLI provisions a new dedicated SQL logical server and
database. No existing Entra-only server is changed, no identity/federation is
created, and the GitHub runner does not sign in to Azure.

The password is passed to an ARM `secureString` parameter through an owner-only
local parameter file, never a process argument. A run-only Actions secret
carries it to the native clients, which use the existing stdin launchers.
TLS 1.2 and normal server-certificate validation are retained. Proxy connection
policy limits traffic to TCP 1433. Verified runner IPv4/source evidence drives
one exact-IP SQL firewall rule; "Allow Azure services" is never enabled.

The controller verifies public access is permitted, Entra-only authentication
has not been imposed, and no unexpected firewall rules exist. Deployment/policy
denial fails explicitly; it does not disable Entra-only policy, reopen a
private/perimeter-only endpoint, or change existing firewall rules.
Both the run-only secret and the complete dedicated server/database group are
deleted and verified afterward, including on failure. Private parameter files
are removed. The existing receipt `-Action Cleanup` command handles interruptions.
This validates Windows ARM64 **Azure SQL/SQL-auth** execution, not Entra/managed
identity authentication, native SQL Server 2025 behavior or macOS execution.

## On-demand Azure validation VM

Use PowerShell **7.4+** on Windows with Azure CLI signed in (`az login`) and
OpenSSH client tools (`ssh`, `scp`, `ssh-keygen`). The active Azure subscription
is used unless `-SubscriptionId <guid>` is supplied; the script never changes
your CLI default subscription. You need permission to create/manage compute,
networking, and the Azure VM auto-shutdown schedule in a dedicated resource group.

The default is **read-only**: it verifies SKU restrictions, regional/family vCPU
quota, and the Ubuntu image before showing the plan.

```powershell
.\scripts\azure-live-validation.ps1
```

Default fixture: one `Standard_D16s_v5` (16 x64 vCPUs, 64 GiB RAM) in `eastus2`,
Ubuntu 24.04, a 128-GiB Standard SSD OS disk, and a Standard public IPv4 address.
The 2026-12-04 preflight passed in the maintainer's active subscription; quotas
are rechecked each time and do not guarantee physical capacity at allocation.
The observed retail Linux compute rate was USD 0.768/hour, **excluding** disks,
public IP, and outbound transfer; actual subscription prices can differ.
Check the [Azure calculator](https://azure.microsoft.com/pricing/calculator/)
before creating resources. Live validation passed on 2026-12-05 UTC using
`-Transport RunCommand`: native smoke 65 passed / one capability skip, native
full 210/210 including both unchanged 1024-connection cases, Python unit 31,
smoke 53, and full 93 / one capability skip. Deallocation was independently
verified. See the [source and driver evidence](../RELEASE-PLAN-1.1.0.md#azure-vm-scale-validation-2026-12-05-utc).

To actually create/start and run, supply your approved public **IPv4 /32**
egress address (replace the documentation address below). This opts into paid
resources; `-WhatIf` can preview the operation without creating anything.
Use the address seen by SSH, not necessarily an HTTPS IP-lookup service:
VPN/proxy routing can give those protocols different public egress addresses.

```powershell
.\scripts\azure-live-validation.ps1 -Action Run -AdminSourceCidr 203.0.113.10/32

# Shorter check, or run only the native tool while investigating scale:
.\scripts\azure-live-validation.ps1 -Action Run -AdminSourceCidr 203.0.113.10/32 -Suite smoke
.\scripts\azure-live-validation.ps1 -Action Run -AdminSourceCidr 203.0.113.10/32 -Tool sqlsim

.\scripts\azure-live-validation.ps1 -Action Status
.\scripts\azure-live-validation.ps1 -Action Deallocate
```

### Management-API transport (no SSH connection required)

When VPN/proxy routing makes SSH unreliable, use:

```powershell
.\scripts\azure-live-validation.ps1 -Action Run -Transport RunCommand
```

This runs the same payload through Azure Action Run Command. It removes the
script's SSH allow rule and leaves inbound access denied; no public SQL port is
opened. `ssh-keygen` is still needed to provision the VM's administrative key,
but `ssh`, `scp`, and `-AdminSourceCidr` are not required for this transport.

A dedicated, ownership-tagged Standard LRS StorageV2 account is created/reused
in the same resource group, with anonymous Blob access disabled and an
`artifacts` container. The VM receives a system-assigned managed identity and
`Storage Blob Data Contributor` **only at that container's scope**. Upload uses
the VM's IMDS token, not a storage key or SAS embedded in script arguments.
The controller downloads through Azure CLI's management-key authentication;
keys are retrieved internally by Azure CLI, never printed or placed in arguments.
This needs permission to assign the scoped role and list storage account keys.
Small storage/transaction charges remain after VM deallocation.

The full archive and explicit guest result manifest are downloaded. The script
checks the guest exit marker and selected-suite statuses: Run Command API
`Provisioning succeeded` alone is **not** treated as successful validation.
Run Command limits `-MaxRunMinutes` to 85, leaving cleanup time within Azure's
90-minute Action Run Command limit. The VM is deallocated on failures as usual.

`Run` does the following:

- Creates or reuses only the dedicated, ownership-tagged
  `rg-sqlsimtools-validation` / `sqlsimtools-validation` VM. An existing running
  VM is refused rather than interrupted; use one controller/run at a time.
  `-Location`, `-VmSize`, `-ResourceGroup`, and `-VmName` can be overridden.
  Use the same subscription/group/VM/location overrides for later `Status` or
  `Deallocate` calls. An existing VM is never automatically resized.
- Creates a dedicated SSH key under the user's `.ssh` directory if absent;
  existing keys are never overwritten. Reusing the VM from another computer
  requires its original key (`-SshKeyPath`). SSH accepts new host keys but rejects
  changed keys. Only TCP 22 from the supplied /32 is allowed; other inbound
  traffic is denied. Cold-start SSH readiness has a bounded five-minute window;
  this does not change SQL login timeouts. SQL Server binds to `127.0.0.1:1433`,
  never the public IP.
- Copies the companion
  [`azure-live-validation-linux.sh`](azure-live-validation-linux.sh), fetches
  the requested public source ref (`-Ref`, default `1.1.0`), and records its
  exact SHA. Builds sqlsim using its own script and installs the requested
  source's pinned Python requirements into an isolated venv. Python is the
  Ubuntu system version, recorded in the artifacts (not the hosted workflow's
  Python 3.11 fixture).
- Runs the selected tools' existing smoke/full suites against a fresh SQL Server
  2025 CU11 Developer container. Native full runs retain both unchanged
  **1024-connection** cases: no scale skips, retries added to test commands,
  weakened authentication, pooling changes, or worker tuning. Suite failures
  remain failures but do not prevent the other selected suites from running.
- Retains full suite/provisioning logs, JSON suite exit statuses, source/driver
  receipts, CPU/memory/limit information, sampled VM/container resources,
  server settings, and before/after waits. The generated SQL password is passed
  to tools via stdin; password/environment files are excluded from artifacts
  and removed during guest cleanup.
  `server-samples.log` is `podman stats`' raw terminal stream, including ANSI control
  sequences; strip those sequences before parsing its JSON records.
- Downloads `results.tar.gz` and writes `receipt.json` under
  `$HOME\sqlsimtools-validation-results\<run-id>` (override `-OutputDirectory`).
  Setup/test/download/cleanup failures are reported, not converted to success.
  If download fails, the archive/logs remain on the VM disk for recovery.
- Deallocates the VM in `finally` and verifies `VM deallocated`, including
  partially failed provisioning and failed tests. `-MaxRunMinutes` defaults to
  60 for the guest payload. Before testing, an Azure daily auto-shutdown schedule
  is set to the current UTC time plus that limit and 15 minutes as a backstop.
  It is refreshed on each run; it is **not** a hard billing cap. The VM must be
  created before the schedule can be set. Forced controller termination,
  connectivity failures, or Azure control-plane outages can prevent cleanup;
  check status in the portal and explicitly deallocate if needed.

**Deallocation stops compute billing, not disk or public-IP billing.** The
resources and logs stay available for the next run. When no longer needed,
inspect the dedicated resource group in the portal and explicitly delete it
to remove retained costs. This script never deletes a resource group.

Offline controller regression tests (no Azure resources are created):

```powershell
Invoke-Pester .\scripts\tests\azure-live-validation.Tests.ps1
```

## Plugin maintenance

Canonical public skills live under [`../.github/skills/`](../.github/skills/).
After changing the `sqlsim` or `sqlpysim` skill, run:

```powershell
.\scripts\sync-plugins.ps1
.\scripts\validate-plugins.ps1
```

Do not edit generated skill copies under [`../plugins/`](../plugins/) directly.

## Project stats

`get-project-stats.ps1` needs the GitHub CLI signed in (`gh auth login`).
Repository traffic, including click-throughs from the GitHub Pages site, is
available only to accounts with push access and covers the last 14 days.
Release download counts are running totals for uploaded release files; GitHub
does not count the automatic source-code archives.

```powershell
.\scripts\get-project-stats.ps1
.\scripts\get-project-stats.ps1 -Json | ConvertFrom-Json
```

In VS Code chat, ask for project stats or type `/sqlsimtools-project-stats`.
The [`sqlsimtools-project-stats`](../.github/skills/sqlsimtools-project-stats/SKILL.md)
skill runs this script and summarizes the results, including changes since
numbers you provide.

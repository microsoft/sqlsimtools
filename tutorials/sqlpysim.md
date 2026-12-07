# sqlpysim: workload experiments with Microsoft's Python driver

Read the [shared prerequisites and layouts](README.md) first. sqlpysim is Public
Preview and uses `mssql-python`, not the native sqlsim ODBC engine.
Manual: [sqlpysim.md](../sqlpysim/sqlpysim.md).

**Learning outcome:** run from a known Python environment, design a mixed
workload, distinguish driver/connection overhead from SQL work, and retain
results that can be interpreted without assuming native sqlsim's JSON schema.

| Lab | You will produce | Pass condition |
| --- | --- | --- |
| 1-2: environment and correctness | An isolated interpreter and SQL-file JSON | Known driver version, success, zero errors |
| 3 and 5: mixed inputs | Inline and file-backed results | Explain the 20/52 planned batch executions |
| 6: driver experiment | Persistent/reconnect/pooled trial files | Five completed executions per measured trial |
| 7: observability | Streaming output and runtime statistics | Read cumulative counters and server-cost fields correctly |
| 8: cancellation | Deadline result | Distinguish cancellation from completed work |
| 9: apply the method | Sample-data and cross-engine experiment design | Keep a hypothesis and documented controls |

## 1. Choose Python and run the SQL file

Use Python 3.10+ and the package's pinned requirements. No separate ODBC Driver 18
install is required by this engine. In a new extracted project, create `.venv`
once; if the directory already exists, use its approved interpreter instead of
overwriting or recreating it. No shell activation or execution-policy change
is needed:

```powershell
$ErrorActionPreference = 'Stop'
python --version
if ($LASTEXITCODE -ne 0) { throw 'Install a supported Python interpreter first.' }
if (Test-Path .\.venv) { throw 'A .venv already exists; select its interpreter rather than recreating it.' }
python -m venv .venv
if ($LASTEXITCODE -ne 0) { throw 'Virtual environment creation failed.' }
$python = (Resolve-Path .\.venv\Scripts\python.exe -ErrorAction Stop).Path
& $python -m pip install -r .\sqlpysim\requirements.txt
if ($LASTEXITCODE -ne 0) { throw 'Requirements installation failed; inspect the package/feed error.' }
& $python -c "from importlib.metadata import version; print(version('mssql-python'))"
if ($LASTEXITCODE -ne 0) { throw 'The selected environment cannot find mssql-python.' }
```

For an existing environment, assign `$python` to that interpreter's absolute
path and verify its installed requirements/version before continuing. This
guide uses `$python` throughout so a different `python` on `PATH` cannot
silently select a different driver. Corporate package-feed configuration is
covered by the Python manual; do not bypass certificate or organization policy.

From the checkout or extracted overlay/bundle root, in that same shell:

```powershell
$ErrorActionPreference = 'Stop'
if (-not (Test-Path .\sqlpysim\sqlpysim.py -PathType Leaf)) {
    throw 'sqlpysim.py is missing; use the checkout or extracted overlay root.'
}
$entrypoint = (Resolve-Path .\sqlpysim\sqlpysim.py -ErrorAction Stop).Path
& $python $entrypoint --version
if ($LASTEXITCODE -ne 0) { throw 'sqlpysim version check failed.' }
$server = 'localhost'
$database = 'YourTestDatabase'
& $python $entrypoint -S $server -d $database -E -N m -Q "SELECT 1" -n 1 -r 1
if ($LASTEXITCODE -ne 0) { throw 'Connection/query probe failed; fix it before running a script.' }
& $python $entrypoint -S $server -d $database -E -N m `
  -i .\examples\sql\01-simple-queries.sql -n 1 -r 1 -stoponerror
if ($LASTEXITCODE -ne 0) { throw 'SQL file run failed; inspect the error above.' }
```

Use an authorized Windows account. For a known local self-signed development
server only, explicitly add `-C`. Do not bypass certificate validation for Azure.
Expect catalog result sets and a summary; no AdventureWorks database is required.
`GO` separates batches, and one iteration runs the whole file. Metadata visibility
depends on the account's permissions.

**Checkpoint:** the probe returns `1`; the SQL file executes seven batches
through one connection. Record the tool version, Python version, and installed
`mssql-python` version. A successful import alone does not establish database
authentication, network reachability, or SQL permissions.

## 2. Add two connections and inspect JSON

```powershell
$ErrorActionPreference = 'Stop'
& $python $entrypoint -S $server -d $database -E -N m `
  -i .\examples\sql\01-simple-queries.sql -n 2 -r 2 -q `
  -stoponerror -json -o .\sqlpysim-small-results.json
if ($LASTEXITCODE -ne 0) { throw 'Small run failed; do not treat an old result file as new.' }

$result = Get-Content -Raw .\sqlpysim-small-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
$result.success
$result.metrics | Select-Object odbc_driver_version, total_runtime_seconds, `
  total_connection_time_seconds, total_query_execution_time_seconds
$result | Select-Object server_version, server_edition
$result.metrics.errors
if (-not $result.success -or $result.metrics.errors.total -gt 0) {
    throw 'Inspect the result errors before proceeding.'
}
```

Two connections each run the multi-batch file twice. `-q` suppresses returned
rows; JSON contains metrics, not result rows. Despite its historical name,
`metrics.odbc_driver_version` here identifies **mssql-python**. Do not interpret
it as an installed ODBC Driver 18 version.

For optional verbose detail, repeat this same small command with `-v` and inspect
`thread_connections` (`connect_time_ms`, status) and `thread_iterations`
(per-iteration query timing/counts). Native sqlsim's verbose
`metrics.connection_operations` and `metrics.query_execution_operations` are
not interchangeable with these arrays. Driver/client overhead differs, so a
tiny cross-engine timing difference is not a server-performance conclusion.

**Checkpoint:** this file run plans `2 x 2 x 7 = 28` batch executions.
`configuration.total_batches` is a plan, not an actual-completion counter.
Verbose iteration records let you inspect executed/failed batches; section 6
uses them explicitly instead of inventing native-style operation objects.

## 3. Use the same small workload JSON

Read [workload-basic.json](../examples/workload/workload-basic.json), then:

```powershell
$ErrorActionPreference = 'Stop'
& $python $entrypoint -S $server -d $database -E -N m `
  -workload .\examples\workload\workload-basic.json -q -stoponerror `
  -json -o .\sqlpysim-workload-results.json
if ($LASTEXITCODE -ne 0) { throw 'Mixed workload failed; inspect its errors.' }
$mixed = Get-Content -Raw .\sqlpysim-workload-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
$mixed.success
$mixed.metrics.errors
if (-not $mixed.success -or $mixed.metrics.errors.total -gt 0) {
    throw 'Inspect the mixed-workload result errors before proceeding.'
}
```

The file defines two read-only groups: three total connections, five iterations
per group, and 10 ms think time in the second group. Group labels containing
“Write” are just labels; the supplied statements are `SELECT`s. Group settings
control workload concurrency/iterations, not global `-n`/`-r`. Do not increase
them for this learning exercise.

**Work it out:** `2 x 5 x 1 + 1 x 5 x 2 = 20` planned batch executions.
Think time is per-worker pacing, not a new connection. Multiple SELECTs within
one batch and separate JSON query entries are different workload shapes.

## 4. Use an Azure SQL token instead

Assume Azure CLI is already signed in and that identity can connect to the
existing test database. Azure RBAC alone is not SQL database authorization.

```powershell
$ErrorActionPreference = 'Stop'
$null = Get-Command az -ErrorAction Stop
$azureServer = 'your-server.database.windows.net'
$azureDatabase = 'YourTestDatabase'
$token = az account get-access-token --resource https://database.windows.net --query accessToken -o tsv
if ($LASTEXITCODE -ne 0 -or -not $token) { throw 'Acquire a SQL token with the authorized Azure CLI account first.' }
$token | & $python $entrypoint -S $azureServer -d $azureDatabase -T - -N m `
  -i .\examples\sql\01-simple-queries.sql -n 1 -r 1 -stoponerror
$runExitCode = $LASTEXITCODE
Remove-Variable token
if ($runExitCode -ne 0) { throw 'Azure SQL run failed; inspect connectivity, permissions, and token expiry.' }
```

`-T -` accepts the token on standard input, keeping it off process arguments.
Do not add `-E` to token commands. To repeat earlier steps on Azure, replace
`-E` with `-T -`, pipe a fresh token to each invocation, and retain `-d`/`-N m`.
Do not print, commit, or save the token.

For SQL authentication, ask the owner for a dedicated test login. This
alternative probes one query without exposing a password in process arguments:

```powershell
$sqlUser = 'YourTestLogin'
$credential = Get-Credential -UserName $sqlUser -Message 'Dedicated SQL test login'
if ($null -eq $credential) { throw 'Credential entry was cancelled.' }
try {
    $credential.GetNetworkCredential().Password | & $python $entrypoint `
      -S $server -d $database -U $credential.UserName -P - -N m -Q "SELECT 1" -n 1 -r 1
    if ($LASTEXITCODE -ne 0) { throw 'SQL authentication probe failed.' }
} finally {
    Remove-Variable credential
}
```

The password still exists briefly in this process's memory; stdin avoids
putting it in the command line, not all memory exposure. Do not mix this mode
with `-E` or `-T`. The following local labs continue using section 1's Windows
identity; adapt every invocation if your approved mode differs.

## 5. Reuse a SQL file inside a mixed workload

Read [workload-test.json](../examples/workload/workload-test.json).
It shares the catalog file with both CLI engines. Relative `file` entries
resolve from the process working directory, so run from the engine directory:

```powershell
$ErrorActionPreference = 'Stop'
$root = (Get-Location).Path
$fileResult = Join-Path $root 'sqlpysim-file-workload-results.json'
Push-Location .\sqlpysim
try {
    & $python $entrypoint -S $server -d $database -E -N m `
      -workload ..\examples\workload\workload-test.json -q -stoponerror `
      -json -o $fileResult
    if ($LASTEXITCODE -ne 0) { throw 'File-backed workload failed.' }
} finally {
    Pop-Location
}
$fileRun = Get-Content -Raw $fileResult -ErrorAction Stop | ConvertFrom-Json -ErrorAction Stop
if (-not $fileRun.success -or $fileRun.metrics.errors.total -gt 0 -or
    $fileRun.configuration.total_batches -ne 52) {
    throw 'Inspect the workload result and verify its batch-count calculation.'
}
$fileRun.configuration | Select-Object workload_groups, total_batches
```

**Expected:** two groups, three connections, 52 planned batch executions:
`2 x 3 x 7 + 1 x 5 x 2`. The second group's session-count query can observe
other sessions and is not a measurement of this workload's own connection count.
The absolute `$python` and `$entrypoint` keep working through the directory change.

To design your own workload, copy a definition to your project, retain a small
number of read-only groups, predict the count, then change one setting.
Do not edit shared canonical files for an experiment. JSON `queries` and `file`
are alternative sources for a group; do not combine them ambiguously.

## 6. Investigate connection policy, not just query speed

**Question:** how do persistent connections, reconnecting each iteration, and
driver pooling change this tiny run? This is a deliberately different-policy
experiment, not an ordinary same-configuration regression comparison.

Apply the [shared measurement protocol](README.md#measurement-rules-used-throughout).
Each trial below has **one worker and five query iterations**. Connection
churn is real, so use only a dedicated authorized test target. Pooling requires
`-reconnect`; it does not eliminate the need for authentication.

```powershell
$ErrorActionPreference = 'Stop'
$trialDirectory = New-Item -ItemType Directory -Path (
    Join-Path $PWD ("tutorial-python-" + [guid]::NewGuid().ToString('N')))
$policies = @(
    @{ Name = 'persistent'; Flags = @() },
    @{ Name = 'reconnect'; Flags = @('-reconnect') },
    @{ Name = 'pooled'; Flags = @('-reconnect', '-usepool') }
)
$trials = @(foreach ($policy in $policies) {
    $connectionOptions = $policy.Flags
    & $python $entrypoint -S $server -d $database -E -N m `
      -Q "SELECT 1" -n 1 -r 1 -q -stoponerror @connectionOptions
    if ($LASTEXITCODE -ne 0) { throw 'Warm-up failed; stop the experiment.' }
    foreach ($trial in 1, 2, 3) {
        $output = Join-Path $trialDirectory.FullName "$($policy.Name)-trial$trial.json"
        & $python $entrypoint -S $server -d $database -E -N m `
          -Q "SELECT 1" -n 1 -r 5 -q -v -stoponerror @connectionOptions -json -o $output
        if ($LASTEXITCODE -ne 0) { throw "Trial failed: $output" }
        $run = Get-Content -Raw $output -ErrorAction Stop | ConvertFrom-Json -ErrorAction Stop
        $completed = ($run.thread_iterations | ForEach-Object { $_.iterations } |
            Measure-Object -Property queries_executed -Sum).Sum
        $seconds = $run.metrics.total_runtime_seconds
        if (-not $run.success -or $run.metrics.errors.total -gt 0 -or
            $completed -ne 5 -or $seconds -le 0) {
            throw "Incomplete or invalid trial: $output"
        }
        [pscustomobject]@{
            Policy = $policy.Name
            Trial = $trial
            CompletedBatches = $completed
            RuntimeSeconds = $seconds
            AggregateConnectionSeconds = $run.metrics.total_connection_time_seconds
            OverallBatchesPerSecond = [math]::Round($completed / $seconds, 2)
        }
    }
})
$trials | Format-Table -AutoSize
```

**Expected:** nine measured files, five completed batch executions each.
Compare the median and range within each policy before comparing policies.
Do not promise a pooling win: target latency, driver behavior, authentication,
and tiny sample sizes matter. The warm-up is excluded; each measured command
is a new client process.

The connection-time total is accumulated worker time, not an additional
wall-clock phase to add to total runtime. These are batch rates, not business
transactions/sec. Keep the driver version constant. Do not force different
connection policies through a report that requires equivalent configurations.

## 7. Stream progress and collect server statistics

**A. Streaming:** review [workload-duration.json](../examples/workload/workload-duration.json).
It runs for about ten seconds with **six total connections**. It is read-only
but can issue many requests; run only if that load is approved.

```powershell
& $python $entrypoint -S $server -d $database -E -N m `
  -workload .\examples\workload\workload-duration.json -q -stoponerror `
  -stream-json -json -o .\sqlpysim-stream-results.json
if ($LASTEXITCODE -ne 0) { throw 'Streaming run failed.' }
$streamResult = Get-Content -Raw .\sqlpysim-stream-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
if (-not $streamResult.success -or $streamResult.metrics.errors.total -gt 0) {
    throw 'Inspect the streaming run result.'
}
```

**Expected:** one JSON object per stdout line, followed over time by a
`completed` event, plus a separate canonical final JSON file. The stream is
not one JSON document. Its counters are cumulative; subtract successive
successful-execution counts and divide by their elapsed-time difference for
an interval rate. A running-average throughput value is not an instantaneous rate.
The duration stops new iterations gracefully; in-flight work may finish later.

**B. Runtime statistics:** collect a separate diagnostic sample at one connection:

```powershell
& $python $entrypoint -S $server -d $database -E -N m `
  -i .\examples\sql\01-simple-queries.sql -n 1 -r 1 -q -stoponerror `
  -querystats -json -o .\sqlpysim-diagnostic-results.json
if ($LASTEXITCODE -ne 0) { throw 'Diagnostic run failed.' }
$diagnostic = Get-Content -Raw .\sqlpysim-diagnostic-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
if (-not $diagnostic.success -or $diagnostic.metrics.errors.total -gt 0 -or
    -not $diagnostic.query_stats) { throw 'Successful query statistics are missing.' }
$diagnostic.query_stats.queries | Select-Object query, executions, failures, `
  @{Name='AverageServerCpuMs'; Expression={$_.server_cpu_ms.avg}}, `
  @{Name='AverageLogicalReads'; Expression={$_.logical_reads.avg}}
```

Interpret server CPU/reads alongside client elapsed time; tiny values can round
to zero. Collection adds overhead. Do not compare this diagnostic run against
statistics-disabled trials as if only the engine had changed.

Periodic snapshots are available with `-querystats-interval` and
`-querystats-file`; verify the file appears and advances. Snapshot-write failure
does not necessarily fail the workload, and JSON mode can suppress its warning.
These aggregates do not query DMVs or provide query/plan hashes.

## 8. Cancel a long statement with a whole-run deadline

This lab needs the **1.1.0 `-maxruntime` option** and `mssql-python` **1.19.0+**
with `Cursor.cancel()`. Check help and your recorded driver version first.
Do not upgrade a working environment blindly just to run this optional lab.

```powershell
& $python $entrypoint -S $server -d $database -E -N m `
  -Q "WAITFOR DELAY '00:00:10'; SELECT 1" -n 1 -r 1 `
  -l 10 -t 30 -maxruntime 5 -q -stoponerror -json -o .\sqlpysim-deadline-results.json
if ($LASTEXITCODE -ne 0) { throw 'Deadline exercise reported an error.' }
$deadline = Get-Content -Raw .\sqlpysim-deadline-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
$deadline | Select-Object success, stop_reason, cancelled_executions
if (-not $deadline.success -or $deadline.metrics.errors.total -gt 0 -or
    $deadline.stop_reason -ne 'maxruntime') { throw 'Inspect the deadline result.' }
```

**Expected:** `maxruntime`, with cancelled work if the statement started before
the budget expired. If login consumed the budget, zero cancelled executions
does not prove an active statement was cancelled. Cancellation is separate
from successful executions and error totals.

`duration_seconds` finishes the current iteration; `-t` limits a statement;
`-maxruntime` requests whole-run cancellation and includes connection time.
Login, driver cancellation, rollback, and cleanup can exceed five seconds.
An exit-zero deadline result does not mean the requested query completed.

## 9. Apply the experiment to sample data or another engine

If AdventureWorksLT already exists on your test server, review its
[light query](../examples/sql/adventureworkslt/light-query.sql), then run only
one connection and one iteration first:

```powershell
$sampleDatabase = 'AdventureWorksLT'
& $python $entrypoint -S $server -d $sampleDatabase -E -N m `
  -i .\examples\sql\adventureworkslt\light-query.sql -n 1 -r 1 -stoponerror
if ($LASTEXITCODE -ne 0) { throw 'Check sample schema/data and permissions before increasing load.' }
```

**Expected:** customer/address data, not catalog rows. This does not install or
modify the sample database. Retain the same data and SQL for every measured
trial; review the tier catalog before using more expensive examples.

For a native-versus-Python driver experiment:

1. Establish correctness separately with each engine.
2. Select shared supported flags, the same SQL/input, target/data, authentication,
   concurrency, iterations, result suppression, encryption, and diagnostics.
3. Use a small warm-up and at least three sequential trials per engine. Alternate
   trial order when time-dependent target activity could bias the result.
4. Compare actual completed work and the same timing basis. Do not compare
   native verbose objects with Python arrays as if their shapes were identical.
5. Record native ODBC, Python, and `mssql-python` versions. A difference measures
   the complete client/driver stack in that scenario, not Python language speed
   or SQL Server capacity in isolation.

Ordinary Compare's engine guardrail is intentional; a separately designed
cross-engine experiment does not justify disabling it. Studio Live A/B uses
one shared engine per pair, not one engine on each side.

## Know the boundaries

- Replay is native sqlsim/Studio-only; do not pass replay XML to sqlpysim.
- `-app` is rejected; the driver reserves the application name (`MSSQL-Python`).
- `-querystats` is optional diagnostic work and adds overhead. Its aggregates
  do not require DMV queries or include native query/plan hashes.
- If later consuming live JSON events, parse each event separately and compute
  deltas for current rates; counters are cumulative.

## If something fails

`ModuleNotFoundError` usually means the selected Python environment lacks the
requirements. An absent script/input means the package or working folder is
wrong. Authentication/network/TLS failures need corrected target permissions,
firewall/connectivity, certificate trust/name, or a fresh token, not more threads.
If JSON is missing or malformed, inspect the exit status and original error
before parsing or retrying; startup failures may not write a file.

## Completion challenge and cleanup

Explain why a planned batch count is not a successful-execution counter, why
pooling requires reconnect, and why server CPU, client wall time, and driver
connection time answer different questions. Show the trial files behind any
claim rather than only a console summary.

Keep the environment and sanitized evidence if you will repeat the exercise.
Delete only the result files/environment you created and no longer need;
never remove a pre-existing shared `.venv` or database. No exercise here
constitutes full release validation or a certified performance benchmark.

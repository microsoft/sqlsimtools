# sqlsim: build, measure, diagnose, and replay a workload

Start with the [prerequisites and folder layouts](README.md). Use a dedicated
test database; the examples read metadata rather than creating or loading data.
Manual: [sqlsim.md](../sqlsim/sqlsim.md).

**Learning outcome:** understand what the native engine executes, separate
connection cost from query work, and retain evidence for a repeatable experiment.
Complete sections 1-3 before the advanced labs. Sections 5-9 use the same local
Windows target; section 4 explains the Azure authentication adaptation.

| Lab | You will produce | Pass condition |
| --- | --- | --- |
| 1-2: correctness and JSON | A SQL-file result | Correct target, success, zero errors |
| 3 and 5: mixed inputs | Inline and file-backed results | Two groups, three connections, 20/52 planned executions |
| 6: measurement | Nine trial files and a small table | Actual successful execution counts match the plan |
| 7: diagnostics | Stream events and query statistics | Identify client time versus server CPU/reads |
| 8: lifecycle | A deadline-limited result | Explain `stop_reason` and cancelled work |
| 9-10: application | Sample-data or replay results | Correct schema/capture and reviewed concurrency |

## 1. Run the supplied SQL file once

Install ODBC Driver 18 and extract the matching native archive as described in
the [installation guide](https://github.com/microsoft/sqlsimtools/blob/main/INSTALL.md).
Use Windows x64 or ARM64 to match your device/package. From the extracted
overlay/bundle root:

```powershell
$ErrorActionPreference = 'Stop'
$sqlsim = '.\sqlsim\x64\sqlsim.exe'
$sqlsim = (Get-Command $sqlsim -CommandType Application -ErrorAction Stop).Source
& $sqlsim --version
if ($LASTEXITCODE -ne 0) { throw 'sqlsim version check failed.' }
$server = 'localhost'
$database = 'YourTestDatabase'
& $sqlsim -S $server -d $database -E -N m -Q "SELECT 1" -n 1 -r 1
if ($LASTEXITCODE -ne 0) { throw 'Connection/query probe failed; fix it before running a script.' }
& $sqlsim -S $server -d $database -E -N m `
  -i .\examples\sql\01-simple-queries.sql -n 1 -r 1 -stoponerror
if ($LASTEXITCODE -ne 0) { throw 'SQL file run failed; inspect the error above.' }
```

In source, first change `$sqlsim` to your already-built executable's full path
or installed `sqlsim.exe`; see the index. Windows ARM64 overlays use
`.\sqlsim\ARM64\sqlsim.exe`. No executable? Install/build first, rather than
trying to run the example files themselves.

Expect several result sets (database identity, catalog metadata, file information)
and a summary. `GO` separates batches; one iteration executes the entire file,
not just its first statement. Metadata visibility can limit returned rows.
For a known local self-signed test server only, explicitly add `-C`; otherwise
fix certificate trust/name rather than disabling validation.

**Checkpoint:** the probe returns `1`, the file returns catalog data, and both
commands exit successfully against your chosen database. Seven batches in the
file do not mean seven connections. `-i` executes every batch once per iteration.

## 2. Try two connections and keep the result

```powershell
$ErrorActionPreference = 'Stop'
& $sqlsim -S $server -d $database -E -N m `
  -i .\examples\sql\01-simple-queries.sql -n 2 -r 2 -q `
  -stoponerror -json -o .\sqlsim-small-results.json
if ($LASTEXITCODE -ne 0) { throw 'Small run failed; do not treat an old result file as new.' }

$result = Get-Content -Raw .\sqlsim-small-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
$result.success
$result.metrics | Select-Object odbc_driver_version, total_runtime_seconds, `
  total_connection_time_seconds, total_query_execution_time_seconds
$result.metrics.errors
if (-not $result.success -or $result.metrics.errors.total -gt 0) {
    throw 'Inspect the result errors before proceeding.'
}
```

`-n 2 -r 2` means two connections, each executing the file twice; each file has
multiple batches. `-q` suppresses result rows, and JSON stores metrics, not those
rows. `odbc_driver_version` identifies native ODBC. Runtime, connection time,
and query execution time measure different work; do not add them together as
a latency calculation. For detailed native timings, optionally repeat this same
small command with `-v`: inspect
`metrics.connection_operations.avg_connect_time_ms` and
`metrics.query_execution_operations.avg_elapsed_ms`. Those objects are not
guaranteed in compact output and are not the Python engine's verbose schema.

**Checkpoint:** the planned file work is `2 x 2 x 7 = 28` batch executions.
The times need not match anyone else's machine. Inspect errors and warnings;
zero rows from a metadata query can reflect visibility permissions rather than
a failed connection.

## 3. Run a small mixed workload

Review [workload-basic.json](../examples/workload/workload-basic.json), then:

```powershell
$ErrorActionPreference = 'Stop'
& $sqlsim -S $server -d $database -E -N m `
  -workload .\examples\workload\workload-basic.json -q -stoponerror `
  -json -o .\sqlsim-workload-results.json
if ($LASTEXITCODE -ne 0) { throw 'Mixed workload failed; inspect its errors.' }
$mixed = Get-Content -Raw .\sqlsim-workload-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
$mixed.success
$mixed.metrics.errors
if (-not $mixed.success -or $mixed.metrics.errors.total -gt 0) {
    throw 'Inspect the mixed-workload result errors before proceeding.'
}
```

The JSON supplies the concurrency/iterations: two groups, three total
connections, five iterations each, and 10 ms think time in the second group.
Its queries are all read-only. Workload mode uses group settings rather than
global `-n`/`-r`. Do not replace it with a heavy workload to finish this lesson.

**Work it out:** the first group plans 10 batch executions and the second 10:
`2 x 5 x 1 + 1 x 5 x 2 = 20`. The second group's "Write" aliases are names,
not write operations. Think time paces a worker; it is not additional threads.

## 4. Azure SQL instead of local Windows authentication

Use an existing, authorized database and an already-signed-in Azure CLI account.
This is an alternative single-file run, not an instruction to create resources.

```powershell
$ErrorActionPreference = 'Stop'
$null = Get-Command az -ErrorAction Stop
$azureServer = 'your-server.database.windows.net'
$azureDatabase = 'YourTestDatabase'
$token = az account get-access-token --resource https://database.windows.net --query accessToken -o tsv
if ($LASTEXITCODE -ne 0 -or -not $token) { throw 'Acquire a SQL token with the authorized Azure CLI account first.' }
$token | & $sqlsim -S $azureServer -d $azureDatabase -T - -N m `
  -i .\examples\sql\01-simple-queries.sql -n 1 -r 1 -stoponerror
$runExitCode = $LASTEXITCODE
Remove-Variable token
if ($runExitCode -ne 0) { throw 'Azure SQL run failed; inspect connectivity, permissions, and token expiry.' }
```

`-T -` reads the token from standard input, not process arguments. Do not combine
it with `-E`. For the earlier commands, replace `-E` with `-T -` and pipe a fresh
token to each invocation; keep `-d` and `-N m`. Never print or save the token.

## 5. Run a workload that references SQL files

**Question:** how does a reusable SQL script become one group of a mixed load?
Open [workload-test.json](../examples/workload/workload-test.json). Its first
group references the seven-batch catalog file; its second group is inline.
Native CLI relative `file` paths resolve from the **process working directory**.

The following changes directory deliberately, uses the absolute executable
resolved in section 1, and restores your original directory even on failure:

```powershell
$ErrorActionPreference = 'Stop'
$root = (Get-Location).Path
$fileResult = Join-Path $root 'sqlsim-file-workload-results.json'
Push-Location .\sqlsim
try {
    & $sqlsim -S $server -d $database -E -N m `
      -workload ..\examples\workload\workload-test.json -q -stoponerror `
      -json -o $fileResult
    if ($LASTEXITCODE -ne 0) { throw 'File-backed workload failed.' }
} finally {
    Pop-Location
}
$fileRun = Get-Content -Raw $fileResult -ErrorAction Stop | ConvertFrom-Json -ErrorAction Stop
if (-not $fileRun.success -or $fileRun.metrics.errors.total -gt 0) {
    throw 'Inspect the file-backed workload errors.'
}
$fileRun.configuration | Select-Object workload_groups, total_batches
if ($fileRun.configuration.total_batches -ne 52) {
    throw 'Workload shape differs from this exercise; review its groups and batches.'
}
```

**Expected:** two groups, three connections, and 52 planned batch executions:
`2 x 3 x 7 + 1 x 5 x 2`. The inline session-count query can see unrelated
sessions; its returned value is not this workload's concurrency.

**Deliberate variation:** in a *copy* of a workload in your own project, change
one group's threads or think time, predict the new count, and run at low load.
Keep canonical examples unchanged. If you move the JSON, review its `file`
paths instead of assuming they are relative to its new directory.

## 6. Measure a small concurrency curve

**Question:** does 1, 2, or 4 connections increase completed batches/sec for a
cheap query on this client/target? This is a calibration exercise, not a server
capacity benchmark. `SELECT 1` is deliberately dominated by client/network
overhead; section 9 moves to business-schema queries.

Use the [measurement protocol](README.md#measurement-rules-used-throughout).
Run only on an authorized quiet test target. This creates a unique output
directory, warms up each load level, and takes three sequential measurements:

```powershell
$ErrorActionPreference = 'Stop'
$trialDirectory = New-Item -ItemType Directory -Path (
    Join-Path $PWD ("tutorial-native-" + [guid]::NewGuid().ToString('N')))
$trials = @(foreach ($connections in 1, 2, 4) {
    & $sqlsim -S $server -d $database -E -N m -Q "SELECT 1" `
      -n $connections -r 1 -q -stoponerror
    if ($LASTEXITCODE -ne 0) { throw 'Warm-up failed; stop the experiment.' }
    foreach ($trial in 1, 2, 3) {
        $output = Join-Path $trialDirectory.FullName "n$connections-trial$trial.json"
        & $sqlsim -S $server -d $database -E -N m -Q "SELECT 1" `
          -n $connections -r 50 -q -v -stoponerror -json -o $output
        if ($LASTEXITCODE -ne 0) { throw "Trial failed: $output" }
        $run = Get-Content -Raw $output -ErrorAction Stop | ConvertFrom-Json -ErrorAction Stop
        $completed = $run.metrics.query_execution_operations.successful
        $seconds = $run.metrics.total_runtime_seconds
        if (-not $run.success -or $run.metrics.errors.total -gt 0 -or
            $completed -ne ($connections * 50) -or $seconds -le 0) {
            throw "Incomplete or invalid trial: $output"
        }
        [pscustomobject]@{
            Connections = $connections
            Trial = $trial
            CompletedBatches = $completed
            RuntimeSeconds = $seconds
            OverallBatchesPerSecond = [math]::Round($completed / $seconds, 2)
        }
    }
})
$trials | Format-Table -AutoSize
```

**Expected:** nine measured files, with 50, 100, or 200 successful executions
per trial. No particular throughput increase is promised. For each connection
count, sort the three rates: the middle is the median, and the endpoints show
the range. More connections can be slower.

The table uses **total runtime**, including connections. Do not compare it
directly with an execution-window rate in a report or the rolling rate in a
live chart. Aggregate query time sums overlapping workers; dividing it by
wall-clock time does not give a per-request latency percentile.

For a same-settings comparison, the native package includes
[comparison-report.ps1](../sqlsim/examples/reports/comparison-report.ps1).
Compare two `n2` trials, not `n1` against `n4`:

```powershell
& .\sqlsim\examples\reports\comparison-report.ps1 `
  -BaselineFile (Join-Path $trialDirectory.FullName 'n2-trial1.json') `
  -CandidateFile (Join-Path $trialDirectory.FullName 'n2-trial2.json') `
  -OutputFile (Join-Path $trialDirectory.FullName 'repeatability.html') -NoOpen
```

Open the generated HTML yourself. A delta between identical-settings trials
illustrates noise; the report's threshold is not a statistical significance
test. Keep the JSON files with the report. An intentional index/engine/server
change needs its own controlled before/after design.

## 7. Observe progress, then diagnose expensive queries

**A. Streaming:** review [workload-duration.json](../examples/workload/workload-duration.json)
first. This optional exercise runs for about ten seconds with **six total
connections**, not the earlier three. It is read-only but can generate many
requests; skip it if that load is not approved.

```powershell
& $sqlsim -S $server -d $database -E -N m `
  -workload .\examples\workload\workload-duration.json -q -stoponerror `
  -stream-json -json -o .\sqlsim-stream-results.json
if ($LASTEXITCODE -ne 0) { throw 'Streaming run failed.' }
$streamResult = Get-Content -Raw .\sqlsim-stream-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
if (-not $streamResult.success -or $streamResult.metrics.errors.total -gt 0) {
    throw 'Inspect the streaming run result.'
}
```

**Expected:** separate `started`, `progress`, and `completed` JSON event lines
on stdout and one final JSON document on disk. Do not parse the entire console
stream as one JSON document. Progress counters are cumulative; for a current
interval rate compute `(executions2 - executions1) / (elapsed2 - elapsed1)` from
two progress events with increasing elapsed time. The completed event is not
the complete final metrics document.

**B. Runtime statistics:** return to one connection and one iteration:

```powershell
& $sqlsim -S $server -d $database -E -N m `
  -i .\examples\sql\01-simple-queries.sql -n 1 -r 1 -q -stoponerror `
  -querystats -json -o .\sqlsim-diagnostic-results.json
if ($LASTEXITCODE -ne 0) { throw 'Diagnostic run failed.' }
$diagnostic = Get-Content -Raw .\sqlsim-diagnostic-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
if (-not $diagnostic.success -or $diagnostic.metrics.errors.total -gt 0 -or
    -not $diagnostic.query_stats) { throw 'Successful query statistics are missing.' }
$diagnostic.query_stats.queries | Select-Object query, executions, failures, `
  @{Name='AverageServerCpuMs'; Expression={$_.server_cpu_ms.avg}}, `
  @{Name='AverageLogicalReads'; Expression={$_.logical_reads.avg}}
```

Identify a query with more logical reads, then inspect its SQL. Server CPU
and elapsed time can round to zero for tiny queries; that does not mean no work
occurred. For multi-statement batches, distinguish the last server execution
message from the sum of messages; see the manual's query-statistics definitions.

`-querystats` adds collection/parsing overhead. Do not use this run as the
candidate against section 6's statistics-disabled trials. For live snapshots,
the manual documents `-querystats-interval` and `-querystats-file`; verify the
snapshot file actually appears, because a write failure need not fail the run.
Query Store collection is a separate Studio feature, not a native CLI flag.

## 8. Distinguish duration, query timeout, and cancellation

| Control | Scope | What happens at the limit |
| --- | --- | --- |
| JSON `duration_seconds` | Workload groups | Current iteration finishes; no new iteration starts |
| `-t` | A statement execution | Driver query timeout; an execution can fail |
| `-maxruntime` | Whole engine run, including connections | Requests cancellation of active work |
| `-l` | Login | Bounds a login attempt, not the whole process |

The streaming lesson used graceful duration. Now exercise **1.1.0 whole-run
cancellation** at one connection. Confirm your version's help includes
`-maxruntime` before continuing; it is not available in older packages.
The supplied batch waits rather than changing data:

```powershell
& $sqlsim -S $server -d $database -E -N m `
  -Q "WAITFOR DELAY '00:00:10'; SELECT 1" -n 1 -r 1 `
  -l 10 -t 30 -maxruntime 5 -q -stoponerror -json -o .\sqlsim-deadline-results.json
if ($LASTEXITCODE -ne 0) { throw 'Deadline exercise reported an error.' }
$deadline = Get-Content -Raw .\sqlsim-deadline-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
$deadline | Select-Object success, stop_reason, cancelled_executions
if (-not $deadline.success -or $deadline.metrics.errors.total -gt 0 -or
    $deadline.stop_reason -ne 'maxruntime') { throw 'Inspect the deadline result.' }
```

**Expected:** `stop_reason` is `maxruntime`, with a cancelled execution if the
wait started before the deadline. Zero cancelled executions can mean connection
setup used the budget; it is not evidence that an active query was cancelled.
Cancellation is counted separately from successful executions and SQL errors.
Exit zero does not mean the requested query completed.

The query timeout is deliberately longer than the wait, so it should not be
the limiting control. Login, driver cancellation, rollback, and cleanup can
outlast five seconds. This is a cancellation request, not a hard process kill.
Replay rejects `-maxruntime`. Do not compare this result as a completed benchmark.

## 9. Move from calibration to AdventureWorksLT

**Prerequisite:** an already-installed AdventureWorksLT sample database.
Do not run schema setup or restore a database on a shared server as part of
this lesson. Open the [light query](../examples/sql/adventureworkslt/light-query.sql)
and identify `SalesLT.Customer`, `CustomerAddress`, and `Address`.

```powershell
$sampleDatabase = 'AdventureWorksLT'
& $sqlsim -S $server -d $sampleDatabase -E -N m `
  -i .\examples\sql\adventureworkslt\light-query.sql -n 1 -r 1 -stoponerror
if ($LASTEXITCODE -ne 0) { throw 'Check the AdventureWorksLT schema and permissions first.' }
```

**Expected:** customer/address rows from the sample schema, not catalog rows.
An empty result needs a data check; a missing `SalesLT` object needs a schema
check. Neither is fixed by adding connections.

Repeat section 6's protocol with this file only after adjusting its invocation
and expected batch count deliberately. Start at one connection. Keep a written
hypothesis such as "Does connection setup still dominate this join?" Explain
which measured fields answer it. The tier catalog's suggested loads are
independent load-test scenarios, not automatic next steps; medium/heavy files
can be substantially more expensive.

## 10. Replay a captured workload and inspect fidelity

Review [catalog-replay.xml](../examples/replay/catalog-replay.xml) first. It
contains catalog reads from three captured sessions and no captured database
context; it uses your selected test database.

```powershell
$ErrorActionPreference = 'Stop'
& $sqlsim -S $server -d $database -E -N m `
  -replay fast -replayfile .\examples\replay\catalog-replay.xml -r 1 -q -stoponerror `
  -json -o .\sqlsim-replay-results.json
if ($LASTEXITCODE -ne 0) { throw 'Replay failed; review the summary and errors.' }
$replay = Get-Content -Raw .\sqlsim-replay-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
if (-not $replay.success -or $replay.metrics.errors.total -gt 0) {
    throw 'Inspect replay errors before interpreting its timings.'
}
$replay.replay_summary
```

Fast mode preserves supported statement order per session, not original timing,
transactions, or session state. Capture session count determines concurrency;
`-n 1` would not cap it. Do not select stress mode for this lesson.
[portable-replay.xml](../examples/replay/portable-replay.xml) is an alternative
only when AdventureWorksLT schema/data exists. Other captures can switch
databases using captured context: review them rather than assuming `-d` redirects
everything. sqlpysim does not support replay.

**Checkpoint:** the catalog capture has three sessions and nine events. In
this one-pass fast run, inspect original and replay event/outcome counts.
Original capture timings describe the capture environment, not a target
performance guarantee. Capture SQL, timestamps, literals, and session details
can be sensitive; do not attach an unreviewed production capture to an issue.
See the [replay guide](../sqlsim/replay/README.md) for capture/conversion and
native CLI limitations before attempting your own capture.

## If something fails

- Missing executable/ODBC driver: correct the install and architecture first.
- Missing input: return to the root containing `examples`, not `tutorials`.
- Login/network/TLS error: verify host, port/firewall, database authorization,
  certificate trust/name, and token expiry. Do not increase load or retries.
- Missing/invalid JSON: check exit status and output path; a startup failure
  may not write a result. Read the error rather than parsing a stale file.

Keep settings identical when comparing fresh runs; these tiny timings are noisy,
not performance claims. Parse JSON with `ConvertFrom-Json`, and compute deltas
between phases if later consuming cumulative live counters.

## Completion challenge

Without copying a headline throughput value, explain:

1. Why the inline and file-backed examples plan 20 and 52 executions.
2. Whether your 1/2/4-connection runs are client-, connection-, or server-limited,
   and what additional evidence would distinguish those explanations.
3. Why a statistics-enabled, cancelled, or different-concurrency run is not an
   interchangeable candidate for the baseline.
4. Which three result files and settings you would keep to reproduce your claim.

Retain your JSON/HTML in the exercise directory. Review before sharing, and
remove only your own generated files when no longer needed.

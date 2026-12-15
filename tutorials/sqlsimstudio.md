# sqlsim Studio: configure, run, monitor, compare

Start with the [shared prerequisites](README.md). Use a dedicated test database
and only the small settings below. Studio drives real SQL engines; it is not a
database emulator. The [manual](../sqlsimstudio/sqlsimstudio.md) applies in a
checkout/combined bundle; in a standalone Studio package the manual is
`sqlsimstudio.md` beside the executable, one level above `tutorials`.

**Learning outcome:** build a workload deliberately, choose useful telemetry,
explain a comparison, and retain a reproducible configuration without retaining
credentials. You do not need to increase concurrency to learn the interface.

| Lab | You will learn | Completion evidence |
| --- | --- | --- |
| 1-4 | Configure, execute, inspect, export | Successful seven-batch file run |
| 5 | Mixed workloads and historical/same-settings Compare | Two groups, three connections, 20 planned executions |
| 6 | Runtime messages versus Query Store | Explain the diagnostic source and overhead |
| 7 | Stop run versus a runtime deadline | Recognize cancelled work and cleanup |
| 8 | Save and reload a configuration | Non-secret settings restored; credentials reentered |
| 9 | Live A/B | Shared workload, explicit source differences, retained comparison |
| 10 | Native replay | Nine-event, three-session preflight reviewed |
| 11 | A realistic sample-data experiment | Written hypothesis and controlled repeat runs |

**About the screenshots:** these are real Studio screens, not mockups.
Configuration/preflight images use placeholder targets and do not show a SQL
run. Compare displays the repository's shipped historical results; those
numbers are not a new measurement or a performance promise. Images were
captured from the 1.1.0 development branch before version stamping, so the
visible version is still `1.0.0`. Click an image for a larger view.
Active Monitor/Live A/B charts are not illustrated with invented telemetry.

## 1. Open Studio from the right layout

In an extracted combined bundle:

```powershell
$ErrorActionPreference = 'Stop'
if (-not (Test-Path .\sqlsimstudio\sqlsimstudio.exe -PathType Leaf)) {
    throw 'Studio is missing; use the extracted combined-bundle root.'
}
.\sqlsimstudio\sqlsimstudio.exe
```

In a standalone Studio package, from the directory containing the executable,
`examples`, and `tutorials`:

```powershell
$ErrorActionPreference = 'Stop'
if (-not (Test-Path .\sqlsimstudio.exe -PathType Leaf)) {
    throw 'Studio is missing; use the extracted standalone-package root.'
}
.\sqlsimstudio.exe
```

In a source checkout, use the already-built executable
`.\sqlsimstudio\build\win-x64\sqlsimstudio.exe`; follow `BUILDING.md` first
if it is not built. Do not expect the packaged executable at the checkout root.

The browser opens a loopback-only session using a one-time bootstrap URL.
Treat that URL as a local credential; do not share it. Studio has no separate
desktop window. If the page does not open, confirm the application is running
and follow the manual's startup/session-URL guidance; do not reuse an old
single-use bootstrap link or expose the server remotely.

Native sqlsim needs ODBC Driver 18. Optional sqlpysim needs Python with its
requirements installed. A bundle includes both engine entry points, not a
ready-made Python environment. Keep the package layout intact; engine
availability is shown in **Execution engine**.

To enable Python in a combined package, use the isolated environment setup in
the [Python tutorial](sqlpysim.md#1-choose-python-and-run-the-sql-file).
Studio discovers a `.venv` beside its executable or in the combined package
root, as well as an explicitly configured Python path. Refresh/relaunch after
installing requirements and confirm the engine is available; merely seeing
Python on a different terminal's `PATH` is not proof Studio uses that interpreter.

**No database yet?** Skip to section 5's offline Compare exercise. You can learn
to read actual saved results without testing a connection or running SQL.

## 2. Configure and test the connection

In **Configure**, panel **Connection**:

1. Select **sqlsim** as **Execution engine** for this first run.
2. Enter your test **Server** and **Database** explicitly.
3. For an authorized local Windows account choose **Windows / Kerberos
   integrated**. No SQL password is needed.
4. Open **Connection options**. Choose **Mandatory** encryption and clear
   **Trust server certificate** for certificate validation. Studio may default
   that trust checkbox on: leave it on only as a deliberate opt-in for your
   known local self-signed development server. Keep it off for Azure SQL.
5. Select **Test connection**. Fix any reported error before continuing.

![Configure a one-connection, one-iteration query in Studio](images/studio-configure.png)

*Figure 1. Connection, Workload, and Execution are separate panels. The screenshot
uses `SELECT 1`, one connection, one iteration, and no server statistics.
`YourTestDatabase` is a placeholder, not a database the tutorial creates.*

For a minimal correctness check, select **Query**, enter `SELECT 1`, and keep
one connection/one iteration. **Console output** shows its returned row;
**Live progress** produces structured metrics instead. Choose deliberately,
then switch back to Live progress for the file/measurement labs.
Enable **Stop on first error** while developing the workload.

For Azure SQL, use **Microsoft Entra token** instead. With Azure CLI already
signed in to the account authorized in the database, obtain the token privately:

```powershell
$ErrorActionPreference = 'Stop'
$null = Get-Command az -ErrorAction Stop
$token = az account get-access-token --resource https://database.windows.net --query accessToken -o tsv
if ($LASTEXITCODE -ne 0 -or -not $token) { throw 'Acquire a SQL token with the authorized Azure CLI account first.' }
```

Transfer its value privately into **Password / token**, never into the SQL box,
chat, a screenshot, or a saved configuration; remove the shell variable when
finished (`Remove-Variable token`). Studio passes the credential to the child
engine via standard input (`-T -`), not a process-argument token. Mandatory
encryption with trust unchecked corresponds to `-N m` without `-C`.
Do not use repeated interactive sign-ins for concurrency. Expired tokens must
be reacquired; subscription permissions alone do not authorize database access.

## 3. Run the canonical SQL file with minimal load

In panel **Workload**:

1. Select **SQL file**.
2. Browse to [01-simple-queries.sql](../examples/sql/01-simple-queries.sql)
   under your root `examples\sql` folder.
3. Set **Connections** to **1** and **Iterations per connection** to **1**.
   Do not accept larger defaults blindly. The file contains several
   `GO`-separated batches and only reads catalog metadata.

In **Execution**, select **Live progress** client telemetry and **None** server
statistics. Review the target, database, SQL, counts, and command preview,
then select **Run** (also described as **Run workload** in the manual).
Private staged input paths in the preview are expected.

Studio performs a connection probe before running. A probe failure keeps you
on Configure rather than starting a useful workload.

![Studio SQL file mode showing seven batches and seven planned executions](images/studio-sql-file.png)

*Figure 2. The selected canonical file has seven batches. At one connection and
one iteration, the estimate is seven executions, not seven connections.
Read the preview before selecting Run script.*

**Checkpoint:** the file preview matches the intended SQL, the connection count
is one, and the total estimate is seven. If the estimate differs, inspect the
actual input rather than changing the settings until the number looks familiar.

## 4. Monitor, inspect, and retain the result

**Monitor** displays progress/counters with Live progress. This tiny run may
finish before a useful chart appears; do not raise load just to fill a graph.
Use **Stop run** if you need to cancel. Closing the browser does **not** stop
the workload.

After completion, use **Results** / **View results**. Check success, errors,
execution counts, and elapsed/connection timings. **Export JSON** preserves the
canonical final result. For example, after saving it as `studio-small-results.json`
in your working folder:

```powershell
$result = Get-Content -Raw .\studio-small-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
$result.success
$result.metrics.errors
$result.metrics | Select-Object odbc_driver_version, total_runtime_seconds
if (-not $result.success -or $result.metrics.errors.total -gt 0) {
    throw 'Inspect the exported result errors before comparing runs.'
}
```

For sqlsim, `odbc_driver_version` identifies ODBC; for sqlpysim the same field
identifies `mssql-python`. Verbose native timing objects differ from Python's
thread arrays; do not assume all engine-specific fields exist. **Console output**
is for returned rows/troubleshooting, not canonical metric comparisons.

## 5. Try a small mixed workload, then Compare

Return to **Configure**, select **Workload**, and use **Import JSON** with
[workload-basic.json](../examples/workload/workload-basic.json). It uses inline
queries, so Studio can import every group without resolving external SQL paths.
Review the two groups: three connections total, five iterations each, and
10 ms think time in the second group. All statements are read-only despite
the group aliases containing “Write”.

![Imported mixed workload with two groups, three connections and twenty executions](images/studio-workload.png)

*Figure 3. Group 1 has one batch, two connections, and five iterations; group 2
has two batches, one connection, five iterations, and 10 ms think time.
The estimate is `2 x 5 x 1 + 1 x 5 x 2 = 20`.*

Keep **Live progress + None**, review the preview, and run once. Run the same
configuration a second time without increasing load; reenter a token if needed.
In **Compare**, choose the first successful mixed run as **A · Baseline** and
the second as **B · Candidate**. Keep engine, target, workload, counts,
authentication, telemetry, and statistics equivalent. Do not compare the SQL-file
run against the mixed run: they measure different work.

Treat tiny-run differences as noise, not an improvement/regression claim.
Stopped, failed, and Console output runs cannot supply compatible final results.
Use Results **Export JSON** and Compare **Import JSON** to retain/reload runs
across sessions. Ordinary run history disappears when Studio exits.

For later practice, [demo-workload.json](../examples/workload/any-database/demo-workload.json)
and [AdventureWorksLT workloads](../examples/workload/adventureworkslt/) are
available, but review and reduce their load first. AdventureWorksLT requires its
sample schema/data; medium/heavy tiers are not part of this tutorial. Workload
imports skip external `file` groups: use inline-query JSON or add the referenced
scripts through the interface rather than assuming browser access to local paths.
Alternatively, review and use the converter at
`examples\convert-workload-for-studio.ps1` in a package
(`sqlsimstudio\examples\convert-workload-for-studio.ps1` in source) before
importing. This converter inlines referenced SQL; it does not execute a workload.

### Practice Compare without a database

This exercise needs the combined package or source checkout, which includes
the native package's historical results. A standalone Studio package may not
contain them; use the combined package rather than fabricating a baseline.

1. Open **Compare** in the left navigation. No SQL connection is needed.
2. Select **Import JSON** on **A · Baseline** and choose
   [index-baseline.json](../sqlsim/examples/results/index-baseline.json).
3. On **B · Candidate**, import
   [index-candidate.json](../sqlsim/examples/results/index-candidate.json).
4. Confirm **Runs are comparable**, then open **View configuration**. Check
   target, SQL, counts, engine, telemetry, and statistics before reading the
   verdict.
5. Inspect throughput, total duration, average execution, average connection,
   errors, and the per-query comparison. Higher throughput is better; lower
   duration/CPU/reads is generally better for equivalent completed work.
6. Select **Present comparison** for a larger presentation view, then leave it
   with **Escape**. Export the whole comparison if you want to reload the pair.

![Compare displaying the shipped historical index baseline and candidate](images/studio-compare.png)

*Figure 4. Real shipped results for an AdventureWorksLT customer lookup before
and after a covering index: approximately 9,412 to 19,050 executions/sec, with
logical reads falling from 36 to 2 per execution. These are historical sample
measurements, not results from your target.*

**Interpretation exercise:** explain why the connection-time change is shown
but not part of this verdict, and why the same percentage improvement cannot
be promised on another database. A compatible pair is necessary evidence,
not proof that all environmental variables were controlled.

For your own measurements, repeat the *same* successful configuration at
least three times before making a change. Retain the range and median. Do not
use the historical pair as the baseline for an unrelated new run.
Ordinary Compare rejects different workloads/load shapes/targets/engines;
use an explicit Live A/B design for intentional source differences.

### Convert file-backed JSON before importing it

To practice with [workload-test.json](../examples/workload/workload-test.json),
convert it first from the combined-package or checkout root:

```powershell
$ErrorActionPreference = 'Stop'
$converter = '.\examples\convert-workload-for-studio.ps1'
if (-not (Test-Path $converter -PathType Leaf)) {
    $converter = '.\sqlsimstudio\examples\convert-workload-for-studio.ps1'
}
if (-not (Test-Path $converter -PathType Leaf)) {
    throw 'The Studio workload converter is missing; check your package/layout.'
}
& $converter -Path .\examples\workload\workload-test.json `
  -WorkingDirectory .\sqlsim -OutputPath .\tutorial-workload-studio.json
$converted = Get-Content -Raw .\tutorial-workload-studio.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
if (@($converted.workloads).Count -ne 2) { throw 'Expected both workload groups.' }
```

This input has seven batches in the file group and two in the inline group.
Import the converted file and confirm **two groups, three connections, 52
planned executions**. If the group count dropped, do not run the incomplete
import. The converter's default is workload-relative; `-WorkingDirectory`
explicitly matches the documented CLI invocation's directory.
Studio uses iteration-based groups here; do not assume CLI duration workloads
are imported unchanged.

## 6. Diagnose a run without confusing it with a benchmark

Return to the canonical SQL-file configuration, one connection and one iteration.
Keep the same target/authentication and change only **Studio server statistics**
to **Runtime messages · per execution**:

![Studio execution panel configured for runtime query statistics](images/studio-runtime-statistics.png)

*Figure 5. Runtime messages collect server timing and I/O in addition to client
progress. The input and seven-execution load remain unchanged. This image
shows configuration, not fabricated statistics from a run.*

1. Run only on your approved test database.
2. During a long-enough run, Monitor can show per-query diagnostics. A tiny run
   may finish before a meaningful chart appears; do not increase connections
   solely to fill the chart.
3. In Results, inspect query text, executions/failures, server CPU, logical
   reads, client elapsed time, and SPIDs where reported.
4. Choose one query and explain why its client time is not necessarily equal
   to server elapsed or CPU time. Tiny values can round to zero.
5. Export the diagnostic result separately. Do not compare it as the candidate
   against a statistics-disabled benchmark.

### Choose the correct observation method

| Goal | Client telemetry | Server statistics | What to expect |
| --- | --- | --- | --- |
| Verify returned rows | Console output | None | Raw rows; not a canonical comparison result |
| Observe progress | Live progress | None | Client counters/chart; no per-query server costs |
| Investigate query cost | Live progress | Runtime messages | Client progress plus diagnostic overhead |
| Repeat a low-overhead baseline | Final results only | None | State/time during execution; final structured metrics |
| Inspect aggregate server work | Final results only | Query Store | Before/after deltas after completion |

**Optional Query Store lab:** only if the database owner already enabled
read-write Query Store and granted the required performance-state permission,
repeat the small file configuration using **Final results only + Query Store**.
Do not alter shared database settings or grant yourself permissions for this lab.

Confirm preflight succeeds. After completion, inspect captured query text and
execution counts, not only total CPU. Query Store's capture policy can omit
short/infrequent queries, and matching work from other sessions can enter the
delta. Missing statistics do not mean zero work. Query Store is collected by
Studio, not a CLI `-querystats` mode; export a comparison when you need to
preserve Studio-specific deltas as well as engine results.

## 7. Learn stopping and maximum runtime at one connection

First practice manual stopping on an approved test database:

1. Select **Query**, **one connection**, **one iteration**.
2. Enter `WAITFOR DELAY '00:00:10'; SELECT 1`, which waits without changing data.
3. Set **Query timeout** to 30 seconds; leave **Maximum runtime** blank.
4. Use **Live progress + None**, start the run, then choose **Stop run** while
   the statement is waiting.
5. Wait for cleanup to finish. Closing the tab is not cancellation. A stopped
   run is not a successful completed comparison candidate.

For a separate **1.1.0 deadline exercise**, set Maximum runtime to **5 seconds**
with the same query and one connection. Confirm your engine version supports
the option; Python additionally needs `mssql-python` 1.19.0+.

**Expected:** a countdown after engine telemetry begins, **Stopping...** at the
deadline, and structured results that distinguish maximum-runtime completion
and cancelled executions. Connection setup consumes the budget; if it uses
all five seconds, the example does not prove an active statement was cancelled.
Cleanup/login/rollback can outlast the requested limit. The limit starts in
the engine after Studio's preflight, not when you begin filling in the form.

Query timeout is per statement and can cause an error; maximum runtime requests
whole-run cancellation; CLI duration mode finishes an iteration gracefully.
Do not treat any of these as an exact process-exit stopwatch. Replay does not
support maximum runtime. Clear the deadline and restore the original workload
before the next measurement.

## 8. Save a reproducible configuration, not a secret

1. Return to the basic mixed workload and verify counts/target/options.
2. Select the **save icon** in the top bar (**Save this configuration as JSON**).
   Save the downloaded file as `tutorial-studio-configuration.json` in your
   project directory.
3. Inspect the JSON locally. It should identify
   `sqlsimstudio.configuration`, version `1`, and include the selected engine,
   connection settings, workload source, and execution settings.
4. Use the **load icon** (**Load a sqlsim Studio JSON configuration**) and select
   that file. Check the restored groups, counts, telemetry, and target.
5. Reenter a password/token if your mode needs one. Loading deliberately clears
   the secret. Review the SQL again and test the connection before running.

Configuration files store server/database names, usernames, SQL, and replay
contents in plain text. They omit passwords, access tokens, and client secrets,
but are not automatically safe to publish. Do not run a configuration from
another person merely because it parsed successfully.

See the [configuration reference](../sqlsimstudio/CONFIGURATION.md) in a combined
package/checkout; in standalone Studio it is `CONFIGURATION.md` beside the
executable. Configurations, canonical engine results, and exported comparisons
are three different artifacts: retain each when you need its distinct content.

## 9. Design a side-by-side Live A/B experiment

**Question:** how does the same workload behave against two intentionally
different test sources? This needs two authorized targets with equivalent data
when the workload reads user tables. You may point both sides at the same
database to learn the UI, but then they compete for the same resources and
cannot establish independent target performance.

![Live A/B setup with a shared query and two placeholder source connections](images/studio-live-ab-setup.png)

*Figure 6. Real Live A/B setup. The `.example.test` server names are deliberately
non-production placeholders; no run or connection test was performed.
One shared engine and workload are applied to both sources.*

1. Open **Live A/B**, choose **Query**, and start with `SELECT 1`, one connection
   and one iteration **per source**. This is two workers across the pair.
2. Choose one shared engine. This screen does not pair sqlsim on one side with
   sqlpysim on the other.
3. Replace the placeholder sources with your approved server/database pairs.
   Configure each identity, encryption, certificate trust, login timeout, and
   other connection options deliberately. Reenter credentials when required.
4. Leave statistics at **None** for the first run. Review the shared settings
   and both sources before selecting **Run**.
5. Studio validates both sources before launching either workload. Once active,
   inspect status, elapsed time, completed executions, errors, and both charts.
   A one-query run can be too short to produce a useful chart.
6. To observe a longer lifecycle *without adding concurrency*, an optional
   approved exercise uses the ten-second `WAITFOR` batch from section 7, with
   query timeout 30 and maximum runtime blank. It demonstrates monitoring,
   not a useful comparison of query-processing capacity.
7. Use **Stop source** for one side or **Stop** for both. One source's failure
   does not automatically stop the other. Stopped/deadline-limited results do
   not establish a performance verdict.
8. After both sources finish successfully, select **Compare results**.
   Review intentional source differences and use **Export comparison** to
   preserve the pair/context. **Save result** on a card saves only that
   source's canonical engine JSON.
9. Select **Edit configuration** to return to the retained setup. Reenter
   secrets before another run. **View comparison** returns to the existing
   charts without launching another workload.

**Interpretation:** Live A/B overall throughput includes setup time. Its
timeline is relative to each engine's own start, not statement-synchronized.
Saved-run Compare may use execution-window timing instead. Simultaneous
launch is not proof that one isolated setting caused a difference.

For a meaningful sample-data comparison, document schema/data equivalence,
the intended source difference, quiet-target conditions, and repeated trials.
Apply the same statistics to both sides. Query Store on a shared database
can include both sources' matching work; use independent quiet databases
when interpreting those deltas.

## 10. Preview and understand a native replay

With **sqlsim** selected, choose **Replay** and load
[catalog-replay.xml](../examples/replay/catalog-replay.xml). Review the preflight
summary and SQL: this any-database capture contains three sessions. Choose
**Session order (fast)**, one replay pass, and **Final results only**, not
**Load stress**. Run only if that captured concurrency and SQL are acceptable
for your test database.

![Replay preflight showing nine events, three captured sessions and the selected target](images/studio-replay-preflight.png)

*Figure 7. Inspect recognized/skipped events, captured SPIDs, SQL preview, and
database routing before execution. Nine events across three captured sessions
do not become one connection just because the capture has one replay pass.*

[portable-replay.xml](../examples/replay/portable-replay.xml) instead needs
AdventureWorksLT schema/data. Replay is unavailable with sqlpysim. It preserves
supported statement order, not original pacing, transactions, or session state.
Studio redirects a single captured database to the selected target, but does
not establish schema/data equivalence and rejects multi-database captures.
Review capture contents before use; they can contain sensitive SQL/literals.

**Checkpoint:** nine events, three sessions, no captured database context.
After an approved one-pass run, inspect original/replayed outcome counts;
enable per-query replay metrics only for a separate diagnostic comparison.
Original capture timings describe another environment, not expected timings
on your machine. Captured SQL, `USE`, and database-qualified names are not
automatically rewritten into schema/data equivalence.

## 11. Apply the workflow to AdventureWorksLT

If the sample database is already installed on your approved target:

1. Read the [light query](../examples/sql/adventureworkslt/light-query.sql) and
   identify its customer/address joins.
2. Select that file with one connection and one iteration, using
   AdventureWorksLT explicitly as the database.
3. Use Console output once if you need to verify returned sample rows.
   Then use structured telemetry for retained measurements.
4. Write a question, such as whether connection setup or the join dominates
   the observed run, and select measurements that can answer it.
5. Warm up separately, repeat the same small settings at least three times,
   and retain successful JSON/configurations.
6. Change only the variable under investigation. An index change, restore,
   server resize, or permission grant needs the database owner's own change
   process; none is part of this tutorial.

The [tier guide](../examples/sql/adventureworkslt/README.md) contains substantially
larger scenarios. Its medium/heavy recommendations are not automatic next
steps after this exercise.

## Completion challenge

Use your own successful exports to explain:

- Why the file run estimates seven executions and the inline workload 20.
- Why Console output, Live progress, Runtime messages, and Query Store serve
  different purposes.
- Which settings make two saved runs comparable, and what Live A/B changes.
- What you must export to preserve Query Store deltas and explicit A/B context.
- How a loaded configuration can omit credentials but still contain sensitive SQL.

## Finish or troubleshoot

- Missing engine/Python module: repair prerequisites/layout, then refresh Studio.
- Connection failure: inspect the Configure error, certificate settings,
  authorized identity, database, firewall, and token expiry.
- Missing metrics/comparison disabled: use two successful, compatible structured
  final results, not Console output, failed, or stopped runs.
- Use the **power button** at the top right to stop Studio and any active run.
  Closing the tab alone leaves the application running.

These labs do not enable Query Store, provision resources, or constitute full
acceptance/release validation. Keep or remove only your own generated evidence
and configurations; do not stop another user's Studio instance.

# sqlsim Studio: configure, run, monitor, compare

Start with the [shared prerequisites](README.md). Use a dedicated test database
and only the small settings below. Studio drives real SQL engines; it is not a
database emulator. The [manual](../sqlsimstudio/sqlsimstudio.md) applies in a
checkout/combined bundle; in a standalone Studio package the manual is
`sqlsimstudio.md` beside the executable, one level above `tutorials`.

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

## Optional: preview a native replay

With **sqlsim** selected, choose **Replay** and load
[catalog-replay.xml](../examples/replay/catalog-replay.xml). Review the preflight
summary and SQL: this any-database capture contains three sessions. Choose
**Session order (fast)**, one replay pass, and **Final results only**, not
**Load stress**. Run only if that captured concurrency and SQL are acceptable
for your test database.

[portable-replay.xml](../examples/replay/portable-replay.xml) instead needs
AdventureWorksLT schema/data. Replay is unavailable with sqlpysim. It preserves
supported statement order, not original pacing, transactions, or session state.
Studio redirects a single captured database to the selected target, but does
not establish schema/data equivalence and rejects multi-database captures.
Review capture contents before use; they can contain sensitive SQL/literals.

## Finish or troubleshoot

- Missing engine/Python module: repair prerequisites/layout, then refresh Studio.
- Connection failure: inspect the Configure error, certificate settings,
  authorized identity, database, firewall, and token expiry.
- Missing metrics/comparison disabled: use two successful, compatible structured
  final results, not Console output, failed, or stopped runs.
- Use the **power button** at the top right to stop Studio and any active run.
  Closing the tab alone leaves the application running.

This exercise does not enable Query Store, generate significant load, or
constitute full acceptance/release validation.

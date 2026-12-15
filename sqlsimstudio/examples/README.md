# sqlsim Studio examples

These files exercise sqlsim Studio's query, SQL file, workload, Replay, live
monitoring, and Compare features. Inputs are now centralized in
[`../../examples/`](../../examples/README.md), at the extracted project root.
Standalone Studio builds carry `examples/` beside the executable.
The [tutorials](../../tutorials/README.md) link the same inputs.

| Folder or file | Requires | Use it for |
| --- | --- | --- |
| [`sql/any-database/`](../../examples/sql/any-database/) | Any SQL Server, Azure SQL, or Fabric SQL database | Connection checks and query mode, with no sample data |
| [`sql/adventureworkslt/`](../../examples/sql/adventureworkslt/README.md) | AdventureWorksLT | Guide to light, medium, and heavy query, SQL file, workload, and Replay tiers |
| [`sql/live-progress-monitor-lt.sql`](../../examples/sql/live-progress-monitor-lt.sql) | AdventureWorksLT at compatibility level 160 or later | A slow query for live monitoring and per-query statistics |
| [`sql/live-progress-monitor.sql`](../../examples/sql/live-progress-monitor.sql) | AdventureWorks | A slow query for live monitoring on the full sample database |
| [`convert-workload-for-studio.ps1`](convert-workload-for-studio.ps1) | PowerShell | Convert sqlsim workload groups that use `file` into inline `queries` that Studio can import |

## Any database

These create no objects and read only catalog views, so they run against any
database.

| File | Studio mode | Notes |
| --- | --- | --- |
| [`sql/any-database/light-query.sql`](../../examples/sql/any-database/light-query.sql) | Query or SQL file | Reads `sys.objects`; fast connection and Results check |
| [`sql/any-database/medium-query.sql`](../../examples/sql/any-database/medium-query.sql) | Query or SQL file | More work without user tables |
| [`sql/any-database/heavy-query.sql`](../../examples/sql/any-database/heavy-query.sql) | Query or SQL file | Longer-running catalog work for cancellation and timeouts |
| [`workload/any-database/demo-workload.json`](../../examples/workload/any-database/demo-workload.json) | Workload | Three inline groups with think time; load with **Import JSON** |
| [`replay/catalog-replay.xml`](../../examples/replay/catalog-replay.xml) | Replay | Nine genuine `sql_batch_completed` events from three concurrent sessions |

`catalog-replay.xml` was captured with Extended Events and converted with
[`convert-xel.ps1`](../../sqlsim/replay/convert-xel.ps1). It records no database action, so
Replay runs in the database you select in Configure. Fast mode replays the nine
events per captured session; stress mode flattens them across the connections
you choose. Enable **Collect per-query performance** to compare each statement's
original capture metrics with the Replay results. The original timings describe
one local capture; use them to learn the workflow, not as a baseline.

## AdventureWorksLT

[`sql/adventureworkslt/README.md`](../../examples/sql/adventureworkslt/README.md) describes the light,
medium, and heavy tiers for every Studio mode, the AdventureWorksLT Replay
capture `replay/portable-replay.xml`, and the settings to use for each.
AdventureWorksLT is the sample database Azure SQL Database offers at creation;
for SQL Server, install it from the Microsoft sample databases.

## Compare

The measured before-and-after pair for Compare ships with sqlsim in
[`../../sqlsim/examples/results/`](../../sqlsim/examples/results/README.md):
`index-baseline.json` and `index-candidate.json`. They are real `sqlsim -json`
results for one AdventureWorksLT customer lookup before and after adding a
covering index, and comparing them needs no database:

1. Open **Compare**.
2. Select **Import JSON** above **A · Baseline** and choose
   `index-baseline.json`.
3. Select **Import JSON** above **B · Candidate** and choose
   `index-candidate.json`.

Studio reports that the runs are comparable and that the candidate roughly
doubles throughput. See [Comparing Runs](../sqlsimstudio.md#comparing-runs) for
the full Compare workflow.
## Convert a sqlsim workload for Studio

Studio imports workload JSON in the browser and cannot read SQL files referenced
by a workload group's `file` property. Convert those groups before importing.
By default the converter resolves `file` paths relative to the workload JSON
file and writes `<name>-studio.json` beside it. CLI engines instead resolve
relative paths from their process working directory: supply `-WorkingDirectory`
to match that directory when converting a CLI workload. From the repository root:

```powershell
.\sqlsimstudio\examples\convert-workload-for-studio.ps1 `
  -Path .\examples\workload\workload-test.json -WorkingDirectory .\sqlsim
```

For a duration-mode sqlsim workload, supply `-Iterations` because Studio runs a
fixed iteration count.

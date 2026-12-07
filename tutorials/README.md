# sqlsimtools hands-on learning paths

Learn to build a workload, establish that it is correct, measure it, diagnose
it, and compare repeatable runs. The first lessons use tiny catalog queries;
later lessons introduce controlled concurrency, realistic sample data,
cancellation, and server-side diagnostics.

Use only a database you own or have permission to test, preferably a disposable
development target. Do not use production. Stop if client or server resource
use becomes abnormal. These are guided experiments, not capacity certifications.

| Start here | What you will learn |
| --- | --- |
| [sqlsim](sqlsim.md) | Native ODBC: SQL batches, mixed workloads, repeatable measurements, statistics, deadlines, and replay |
| [sqlpysim](sqlpysim.md) | Python environment setup, workload design, driver experiments, streaming, statistics, and cancellation |
| [sqlsim Studio](sqlsimstudio.md) | Browser workflow, offline Compare, diagnostics, saved configurations, replay, and side-by-side Live A/B |

## Plan your session

Choose **one engine path** first; you do not need to complete both CLI guides.
Allow about 20-30 minutes for the foundation and another 30-60 minutes for
selected advanced labs, excluding installation and database preparation.

| Stage | CLI path | Studio path | Completion evidence |
| --- | --- | --- | --- |
| Prepare | Install prerequisites; select an explicit executable/Python | Launch the correct package; verify engine availability | Tool/driver versions and an authorized target |
| Establish correctness | Sections 1-3 | Sections 2-5 | Successful SQL file and mixed workload; zero errors |
| Understand the workload | File-backed JSON and execution-count exercise | Import/convert a workload; verify group counts | Explain 20 versus 52 batch executions |
| Measure | Repeat small runs and distinguish wall-clock from execution time | Repeat a configuration and use Compare | Comparable result files, not a single headline number |
| Diagnose | Streaming and runtime statistics | Runtime messages and optional Query Store | Explain what each timing/rate includes |
| Control lifecycle | Duration, query timeout, and whole-run deadline | Stop run, maximum runtime, save/load configuration | Recognize cancellation without misclassifying it as a benchmark |
| Apply | AdventureWorksLT and optional native replay | Live A/B and optional replay | A written hypothesis, controlled settings, and retained evidence |

The Studio guide also includes a **no-database Compare exercise** using shipped
results. It is a useful first activity while database access is being arranged.
It is not a substitute for completing the live labs yourself.

## Before starting

- Executable snippets use **PowerShell 7 on Windows**. Replace server/database
  placeholders; do not paste angle-bracket placeholders into commands.
- Have a reachable SQL Server or Azure SQL database and an identity already
  authorized **inside that database**. Azure subscription permissions alone
  do not grant SQL access. No tutorial provisions a server, user, or database.
- For local SQL Server, explicitly use Windows authentication (`-E`) with an
  authorized Windows account. Azure examples assume Azure CLI is installed
  and already signed in to the correct tenant/account.
- Native sqlsim requires ODBC Driver 18 for SQL Server and a matching-architecture
  executable. sqlpysim requires Python 3.10+ and its installed requirements.
  Studio requires its packaged engines and a supported browser.
- Use Mandatory encryption (`-N m`) with certificate validation. Only for a
  known local test server with a self-signed certificate, deliberately opt in
  to `-C` (Studio: **Trust server certificate**). Do not use this bypass to
  solve Azure SQL certificate errors.
- Never publish tokens, credentials, bootstrap URLs, result files, or logs
  without review. Results can contain server names and SQL text.

### Installation is part of the exercise

1. Select the matching archive in the
   [installation guide](https://github.com/microsoft/sqlsimtools/blob/main/INSTALL.md).
   For Studio on Windows x64, choose the combined sqlsimtools package; the
   separate sqlsim archive does not contain Studio.
2. Extract into a new project directory. Keep the engine, shared examples,
   tutorials, and agent files together. Do not flatten nested folders or
   overwrite a working project's edited examples.
3. Install native ODBC prerequisites for sqlsim. For sqlpysim, complete the
   isolated Python setup in its tutorial; extracting a ZIP does not install
   Python dependencies. Studio's optional Python engine needs those too.
4. Record the package version and read its version-matched manual. The linked
   installation page tracks the public release; these tutorials describe the
   layout shipped alongside them, including changes under development.
5. Confirm the database name, authentication, and certificate policy with the
   owner. Neither tool creates a database or installs AdventureWorksLT.

**Ready to continue:** the chosen entry point exists, help/version work, and
you know which identity is allowed inside which database. Do not troubleshoot a
missing Python package by increasing retries or changing SQL credentials.

### Choose authentication deliberately

| Target/environment | CLI choice | Studio choice | Important boundary |
| --- | --- | --- | --- |
| SQL Server on Windows, authorized Windows identity | `-E` | Windows / Kerberos integrated | Uses your current Windows identity |
| Azure SQL, signed-in Azure CLI identity | Fresh token on stdin with `-T -` | Microsoft Entra token | Azure RBAC does not grant SQL database access |
| SQL login authorized by the database owner | Username plus password on stdin with `-P -` | SQL authentication | Never paste a password into command arguments |
| Managed identity / service principal / Kerberos | Follow the engine manual | Select only an available, configured mode | Requires infrastructure/identity setup; not an automatic fallback |

The advanced CLI snippets continue with the local Windows connection from
section 1. For Azure, adapt **each** engine invocation using section 4's token
pattern, including loops; do not leave `-E` in a token command. Keep encryption
and certificate policy unchanged between trials.

### Other platforms

Workload inputs are shared across platforms, but these executable labs are not
Bash scripts. On Ubuntu, native sqlsim is `./sqlsim/x64/sqlsim`; Python commonly
uses `python3` and `.venv/bin/python`. Windows `-E` is not portable Windows
authentication on Linux: it requires configured Kerberos there. Use the
platform-specific installation/authentication instructions in the manuals,
and translate shell syntax deliberately rather than pasting PowerShell into Bash.
Studio preview-platform availability is governed by the package's release notes.

## Choose your working folder

Keep the supplied layout intact. Run command-line snippets from the directory
containing **both `examples` and `tutorials`**, not from inside `tutorials`.
Paths below are relative to that directory.

Exception for later CLI exercises: shared **file-based workload JSON** uses
`../examples/sql` references and must run with `sqlsim` or `sqlpysim` as the
working directory. The tutorials use inline `workload-basic.json`, which needs
no such directory change. Relative `file` entries resolve from the process
working directory, not the JSON file's directory.

| Layout | Engine/startup path from that directory |
| --- | --- |
| Extracted sqlsim overlay or combined bundle | `.\sqlsim\x64\sqlsim.exe` (or `.\sqlsim\ARM64\sqlsim.exe`) |
| Extracted sqlpysim overlay or combined bundle | `python .\sqlpysim\sqlpysim.py` |
| Combined bundle | `.\sqlsimstudio\sqlsimstudio.exe` |
| Standalone Studio package | `.\sqlsimstudio.exe`; `examples` and `tutorials` are beside the executable |
| Source checkout | Root `examples` and `tutorials` use the same paths; obtain/build the engines separately |

A checkout is **not** an extracted binary package. For source prerequisites and
builds, follow the checkout's `BUILDING.md`. In the sqlsim tutorial set `$sqlsim`
to your already-built executable's full path, or to an installed `sqlsim.exe`
on `PATH`; do not assume `sqlsim\x64` exists in source. For source Studio,
launch the already-built `.\sqlsimstudio\build\win-x64\sqlsimstudio.exe` from
the checkout root. The Python entry point exists directly in the checkout.

Tutorials describe the shared-example layout accompanying these documents.
Use version-matched packages/manuals; older archives can have different example
locations or capabilities. This is not a claim that unreleased features are
available in a current public download.

## Reuse the canonical examples

No separate SQL, JSON, or XML copies live in these tutorials.

- [Basic SQL file](../examples/sql/01-simple-queries.sql): catalog queries,
  no AdventureWorks database required; visible metadata depends on permissions.
- [Basic mixed workload](../examples/workload/workload-basic.json):
  read-only inline queries, three connections total, five iterations per group.
  Group labels containing “Write” do not turn these `SELECT` statements into writes.
- [Catalog replay](../examples/replay/catalog-replay.xml): any-database sample,
  native sqlsim/Studio only.
- [AdventureWorksLT replay](../examples/replay/portable-replay.xml):
  requires AdventureWorksLT schema/data, native sqlsim/Studio only.
- [Any-database SQL](../examples/sql/any-database/) and
  [workload](../examples/workload/any-database/demo-workload.json).
- [AdventureWorksLT SQL](../examples/sql/adventureworkslt/) and
  [workloads](../examples/workload/adventureworkslt/): optional later reading,
  not a request to run medium/heavy tiers.

PowerShell runners remain tool-specific at `sqlsim\examples\powershell`
and `sqlpysim\examples\powershell`; review their parameters and load before use.
The short exercises below do not need them.
The Studio workload converter stays at
`sqlsimstudio\examples\convert-workload-for-studio.ps1` in source and is packaged
at `examples\convert-workload-for-studio.ps1`.

## Measurement rules used throughout

### Count work before interpreting a rate

For finite, error-free work:

- Single query/file: connections x iterations x batches per iteration.
- Mixed workload: sum that expression across the groups.
- `GO` separates batches. Multiple statements inside one batch are not
  independent batch executions, and neither count is automatically a business
  transaction or TPC metric.
- Planned configuration counts are not proof of completed work. Check success,
  actual execution counters where available, errors, and cancellation first.

For the supplied inputs, the basic inline workload plans **20 batch executions**:
`2 x 5 x 1 + 1 x 5 x 2`. The file-backed workload plans **52**:
`2 x 3 x 7 + 1 x 5 x 2`. The SQL file currently contains seven batches.
Changing a shared example changes the calculation; review it before running.

### A small experimental protocol

1. Write a question: for example, "Does additional concurrency complete more
   work here, or only increase connection cost?"
2. Prove correctness at one connection. Use a disposable or read-only workload.
3. Run a small warm-up; do not mix it into measured results. Do not clear shared
   server caches to manufacture a cold run.
4. Keep target/data, engine/driver, authentication, SQL, iteration counts,
   result suppression, timeouts, telemetry, and statistics fixed. Change only
   the variable under investigation.
5. Repeat each setting at least three times, sequentially. Review the median
   and range, not just the fastest run. If the spread is as large as the
   claimed improvement, collect more evidence before drawing a conclusion.
6. Observe client CPU/memory and server CPU, waits, blocking, and connection
   usage with your existing monitoring. A saturated client can hide server
   capacity; a shared database can include unrelated work.
7. Retain the successful JSON files, the exact settings, versions, and a short
   explanation of what did and did not remain constant.

Different concurrency levels are intentionally different load shapes; use the
CLI lab's table to describe that experiment. Ordinary Studio Compare and the
HTML comparison report reject incompatible configurations rather than treating
them as a controlled same-workload regression test. Live A/B explicitly models
intentional target differences, but does not remove other confounders.

### Read time and throughput correctly

| Measurement | What it answers | What it does not prove |
| --- | --- | --- |
| Total runtime | How long this client run took, including setup | Server-only query latency |
| Aggregate connection/query time | Sum of work reported across workers | A duration to add to total runtime; workers overlap |
| Completed batches / total runtime | End-to-end batch throughput for this run | Business transactions/sec or maximum server capacity |
| Execution-window rate | Work rate excluding the connection phase | The same basis as an end-to-end rate |
| Runtime query CPU/reads | Cost reported by statistics messages | Zero-overhead benchmarking |
| Query Store delta | Aggregate matching server work between snapshots | Work attributable exclusively to one client |

## What completion means

You should be able to explain your execution counts, produce successful
structured results, repeat a measurement, distinguish client/server timings,
diagnose a failure without increasing load, and stop a run deliberately.
Optional labs add realistic sample-data work and comparison evidence.

Keep generated results/configurations in your own project directory and review
them before sharing. Delete only the exercise files you created when finished;
do not remove a shared database or another user's Studio process. No lab
requires schema changes, disabling security policy, or provisioning cloud
resources. These tutorials are not full test suites or release certification;
no live execution is asserted by the documentation itself.

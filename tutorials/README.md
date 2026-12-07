# Learn sqlsimtools with small runs

These tutorials teach the workflow, not capacity testing. Use only a database
you own or have permission to test, preferably a disposable development target.
Do not use production. Stop if client or server resource use becomes abnormal.

| Start here | What you will learn |
| --- | --- |
| [sqlsim](sqlsim.md) | Run a SQL file with native ODBC, add two connections, read JSON, optionally replay |
| [sqlpysim](sqlpysim.md) | Do the same small exercise with Python and `mssql-python` |
| [sqlsim Studio](sqlsimstudio.md) | Configure, run, monitor, export, and compare in the browser |

## Before starting

- Examples below use **PowerShell on Windows**. Replace server/database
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

## What completion means

Expect a successful tiny run, a JSON file you can parse, and familiarity with
the controls. These are learning/smoke steps, not full test suites, benchmarks,
or release validation. No live execution is asserted by these documents.

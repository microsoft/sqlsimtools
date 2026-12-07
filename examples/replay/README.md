# Replay examples

For native sqlsim or Studio's native-engine Replay mode only. sqlpysim does not
support replay. These are example inputs, not the database-switching fixtures
used by the repository's internal tests.

| Input | Target | Contents |
| --- | --- | --- |
| [catalog-replay.xml](catalog-replay.xml) | Any authorized test database | Nine completed batch events from three captured sessions |
| [portable-replay.xml](portable-replay.xml) | AdventureWorksLT | Nine completed batch events from three captured sessions |

Neither portable capture records a database action. Select the intended
database explicitly; replay does not restore a schema, data, or connection
state. Captured timings describe one original run, not a portable benchmark.

The [native tutorial](../../tutorials/sqlsim.md) and
[Studio tutorial](../../tutorials/sqlsimstudio.md) show how to load the captures.

The SQL scripts in this folder set up, stop, or exercise Extended Events
captures on SQL Server or Azure SQL. Read their prerequisites and placeholders
before execution: they can create objects and require elevated permissions.
Conversion and diagnostic PowerShell scripts remain in `sqlsim/replay/` in
source and native release overlays. See its README for the capture workflow.

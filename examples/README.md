# Shared examples

One canonical set of SQL scripts, JSON workloads, and replay inputs for the
command-line engines and sqlsim Studio. The same layout ships at the project
root in each engine overlay and the combined sqlsimtools package; standalone
Studio builds carry it beside the executable.

| Location | Contents |
| --- | --- |
| [sql/](sql/README.md) | Catalog queries, AdventureWorksLT scripts, and Studio query/file tiers |
| [workload/](workload/README.md) | JSON workloads, with inline or file-based query groups |
| [replay/](replay/README.md) | Portable converted captures and capture-setup SQL |

Start with the [tutorials](../tutorials/README.md). Use only an authorized test
database, start with a single connection, and read each input before running it.
Some AdventureWorksLT workloads are intentionally expensive; the error workload
intentionally fails, and capture/setup scripts require elevated permissions.

## What stays with each tool

PowerShell runners remain in `sqlsim/examples/powershell/` and
`sqlpysim/examples/powershell/`. Native reporting scripts and saved results remain
in `sqlsim/examples/reports/` and `sqlsim/examples/results/`. Native replay
conversion and diagnostic PowerShell tools remain in `sqlsim/replay/`.
These tool-specific files ship only with the applicable tool.

## Compatibility and paths

- Both CLI engines accept SQL files and the documented shared workload format;
  JSON result schemas and supported options still differ.
- Studio imports inline workload groups. Convert file-based groups before
  importing them. In source, the converter remains
  `sqlsimstudio/examples/convert-workload-for-studio.ps1`; Studio packages carry
  it as `examples/convert-workload-for-studio.ps1`. For the file-based examples,
  pass `-WorkingDirectory` pointing to the `sqlsim` or `sqlpysim` directory used
  for the CLI run; default conversion retains workload-directory resolution.
- Replay is supported by native sqlsim and Studio with the native engine, not
  sqlpysim. Captures without database actions run in the selected database;
  AdventureWorksLT captures still require its schema.
- CLI workload `file` properties resolve against the process working directory,
  not the JSON file's directory. The two file-based examples document running
  from the `sqlsim` or `sqlpysim` folder. Inline workloads such as
  `workload-basic.json` have no working-directory dependency.

## Upgrading from 1.0 examples

SQL and workload inputs previously under each tool's `examples/sql` and
`examples/workload` now live here. Studio tier inputs are grouped under
`sql/any-database`, `sql/adventureworkslt`, and corresponding `workload`
subfolders. Portable XML captures and native capture-setup SQL are in `replay/`.
Update saved commands and user scripts to the new paths. Overlay installation
does not delete previously installed or user-created files; old example copies
can remain, but are no longer maintained.

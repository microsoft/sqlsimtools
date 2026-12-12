# Start here: original TPCE SQL implementation

This is a **procedure-free source scaffold**, not a working benchmark release.
Its purpose is to let a new chat on another computer implement original SQL
Server transaction procedures from the official specification and EGen interfaces.

## Context to give the new chat

> Read only tpcesimtools\FRESH-START.md and the source/tool guidance it identifies.
> Implement original SQL Server transaction procedures from the official TPC-E
> 1.14.0 specification and separately licensed EGen contracts. Do not retrieve,
> read, copy, translate, or reconstruct the imported Microsoft Benchmark Kit SQL.
> Do not use CHAT-TRANSCRIPT.md or SESSION-HANDOFF.md as implementation inputs.
> Keep changes isolated from the existing public tools and release assets.
> Start by building both tools and running offline tests. Establish an explicitly
> authorized disposable SQL target before any live testing.

A fresh chat and restricted inputs improve separation; they are not a claim of
legal clearance or a formally audited clean-room process. Existing schema and
adapter contracts are useful compatibility targets, not proof of conformance.
Correct them if the authoritative specification requires different behavior.

## What is and is not included

Included: C++ schema definitions, EGen loader/bindings, ODBC transport, EGen
transaction harness integration, result mappings, whole-transaction ownership,
metrics, cancellation, run coordination, scripts, and offline regression tests.

**Not included:** the imported `tpcesimbuild\sql` and
`tpcesimbuild\sql-readcommitted` folders, the external EGen kit or its generated
data, compiled binaries, local databases, or the inactive legacy transaction
implementation/generator `.cpp` files. Ignore rules keep those local files out
of normal staging. Do not force-add them.

The historical transcript and handoff remain in Git for reference, but are not
inputs for writing replacement SQL. Historical manuals also describe an earlier
complete local deployment; their live examples are NOT usable from this checkout
until the missing procedures have been implemented.

The original files have not been deleted from the original computer. Use a
fresh clone on the other computer rather than copying that working folder.

## Authoritative inputs

- [Official TPC-E 1.14.0 specification](https://www.tpc.org/tpc_documents_current_versions/pdf/tpc-e_v1.14.0.pdf).
  Consult its transaction/frame requirements; do not copy published vendor SQL.
- [TPC specifications and tools](https://www.tpc.org/tpc_documents_current_versions/current_specifications5.asp).
  Obtain EGen 1.14.0 separately and follow its applicable license terms.
- The downloaded kit's `inc\TxnHarnessDBInterface.h`, `inc\TxnHarness*.h`,
  transaction input/output structures, and related interfaces. These remain
  external dependencies, not files to vendor into this repository.
- `tpcesimbuild\src\tpce_tables.cpp`: schema, indexes, and foreign keys.
- `tpcesimbuild\include\egen_row_binding.h`: EGen-to-column mappings.
- `tpcesim\include\egen_sql_adapter.h` and `src\egen_sql_adapter.cpp`: current
  parameter and result-set contracts, strict validation, and transaction wrapper.
- `tpcesim\src\egen_runtime.cpp`: customer/market/maintenance integration.
- Each tool's `.github\copilot-instructions.md`, build scripts, and tests.

## Build without the missing procedures

Prerequisites: Windows x64, PowerShell 7, CMake, Visual Studio 2026 or 2022 C++
build tools, Microsoft ODBC Driver 18 plus its x64 SDK, and the external final
EGen 1.14.0 kit including `flat_in`.
Use a short checkout path such as `C:\src\sqlsimtools`; deeply nested paths can
exceed MSBuild's Windows path limits during compiler detection.

Run each tool's own scripts from its own directory:

```powershell
# From tpcesimtools; set the actual external kit location.
$kit = 'C:\TPC-E'
Push-Location .\tpcesimbuild
.\build.ps1 -EGenRoot $kit -Test
Pop-Location
Push-Location .\tpcesim
.\build.ps1 -EGenRoot $kit -Test
Pop-Location
```

Both offline builds are intended to work with NO SQL procedure directory.
The loader mapping and normalization tests use self-authored synthetic fixtures,
not the omitted procedure bodies. Missing procedure scripts are rejected before
the builder connects to SQL or creates/drops a database. Offline schema-script
generation remains available; it is not a substitute for transaction procedures.

## Replacement SQL scope

Implement all customer, market, and administrative transaction behavior required
by the selected EGen interfaces: Broker-Volume, Customer-Position, Market-Watch,
Security-Detail, Trade-Lookup, Trade-Order, Trade-Status, Trade-Update, Market-Feed,
Trade-Result, Data-Maintenance, and Trade-Cleanup. The current builder also expects
a trade-ID helper. File names and call/result contracts can be found in
`SchemaBuilder::createStoredProcedures()` and the adapter; these are interfaces,
not replacement implementations.

Write originals in a new tracked folder such as
`tpcesimbuild\sql-original`. Do not reuse the ignored import folders.
The builder's `-buildscripts <path>` accepts an explicit script directory.
Keep business transactions atomic across frame calls; do not accidentally
introduce independent commits inside frames. Add focused SQL behavior tests
alongside the C++ contract tests, including failure/rollback and concurrent
Trade-Result eligibility/duplicate protection.

The agreed startup behavior is **clean up unfinished committed work before
measurement, then run**, without requiring users to resume it explicitly.
Implement the appropriate Trade-Cleanup behavior consistently and idempotently.
Do not delete completed trades, reset account/holding state, or force unfinished
trades to execute. The current `--recover-pending` path is an earlier explicit
resume implementation, NOT the desired ordinary-rerun experience.

Primary throughput is committed Trade-Result/sec, not total transactions/sec.
Initialization and cleanup completions must not inflate the measured numerator.
Do not claim official TPC-E conformance from successful builds or functional runs.

## Scope and safety

Do not assume the new computer has an authorized SQL target. Always specify an
authentication mode; do not commit credentials. New live fixtures must be
explicitly disposable. Use 1,000 customers, EGen scale 500, and 300 initial history
days for the currently validated mixed-workload contract; a full fixture can take
substantial time/disk. Do not stress a shared host without authorization.

This scaffold does not enable any release or Studio integration. All existing
publish scripts remain blocked. Complete the original SQL implementation,
correctness checks, applicable dependency/notice review, and documentation before
considering distribution as a runnable package.

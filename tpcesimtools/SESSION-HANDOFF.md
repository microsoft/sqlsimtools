# TPCE session handoff

Saved 2026-12-12. For original SQL authoring, read [FRESH-START.md](FRESH-START.md) instead of this
historical record or the transcript.
The accompanying [CHAT-TRANSCRIPT.md](CHAT-TRANSCRIPT.md) contains the exported
user/assistant conversation, without hidden instructions, tool payloads, or
nested-agent traffic.

## Latest decision: cleanup, then run

**The current restart implementation is not the desired final user experience.**
It refuses pending/submitted work unless `--recover-pending` is supplied.
After this was explained, the user asked:

> If we have a failure why can't a new run just cleanup and run clean?

Agreed direction: normal startup should perform consistent **Trade-Cleanup
before measurement**, then run. Do not require `--recover-pending` for ordinary
reruns. Failed uncommitted transactions already roll back; previously committed
unfinished orders need appropriate cancellation and outstanding-request cleanup,
not blind deletion or forced execution.

**Automatic Trade-Cleanup has NOT been implemented.** The current adapter still
does not support Trade-Cleanup. The last completed coding task implemented
explicit recovery and cancellation, and the latest exchange changed the intended
default afterward. Do not confuse passing recovery tests with completion of this
new cleanup requirement.

Cleanup means a consistent dataset without unfinished orders. It does NOT mean
restoring initial balances, holdings, completed trades, or the originally loaded
database. Do not drop/rebuild an existing database or undo completed transactions
without explicit authorization.

## Workspace and portability

- Original checkout: `C:\sqlsimtools`, branch `1.1.0`.
- All TPCE work lives in `tpcesimtools`. The source scaffold is now being
  committed WITHOUT imported procedure folders, EGen source, generated binaries,
  or inactive legacy transaction implementation/generator source files.
- A git clone/pull brings the C++ scaffold and offline tests, NOT a runnable
  workload. Use a fresh clone for original SQL authoring; do not copy the
  original computer's working directory, which still contains ignored imports.
- The user authorized publishing the procedure-free scaffold for continuation.
  No tags or release packages were requested.
- The tools are an isolated invitation-only Windows x64 preview candidate, NOT
  part of the existing five public sqlsimtools release assets.
- Existing local SQL databases and the separately downloaded EGen kit do not
  travel with this folder. Cached build paths refer to the original machine.
- Original imported backup was left untouched. Continue on this working copy,
  never overwrite or modify that backup.

## Architecture and implementation already present

- `tpcesimbuild`: C++ database/schema/data/procedure setup utility.
- `tpcesim`: C++ concurrent transaction workload runner.
- Both use official, separately obtained/licensed **TPC-E EGen 1.14.0**, compiled
  into static `tpce_egen.lib`. The kit is not vendored.
- Database transport remains Microsoft ODBC Driver 18; builder data loads use
  BCP. Runtime uses official EGen CCE/CMEE/CDM and transaction harnesses with the
  SQL Server adapter.
- EGen data replaces the old synthetic generator. Old synthetic datasets are
  incompatible. `TPCESIM_EGEN_METADATA` format 2 identifies the current loader /
  whole-business-transaction contract.
- Builder deploys normalized procedure bodies: removes narrowly supported
  standalone transaction wrappers so the adapter owns each whole transaction.
  Original imported SQL files and notices are preserved.
- Deployment also strips exactly the imported 65 `TRADE_TYPE` physical-index
  hints absent from this schema; original SQL is not rewritten in place.
- Runtime fixes include nullable Customer-Position strings and SQL NULL for the
  Trade-Order company-name lookup's absent symbol.
- Primary nonofficial metric is committed Trade-Result/sec:
  `completed_trade_results`, `trade_results_per_second`; `tpsE` is a legacy alias.
  Aggregate successful transactions/sec is separate. Measurement boundaries
  exclude initialization and shutdown. Expected Trade-Order rollbacks are not
  committed successes or SQL errors.
- Data-Maintenance is available every 100 customer requests in administrative
  mode. Trade-Cleanup remains unsupported and is the next implementation gap.
- Legitimate untriggered limits are not fabricated into completions.
- Tools are TPC-E-inspired/derived, not certified or official TPC-E results.

## Current recovery and cancellation code

- CLI `--recover-pending`, config `recoverPending=false`.
- Worker 0 invokes `EGenRuntime::prepareRestart(bool)` before releasing the
  measured workload start gate.
- Default startup rejects existing PNDG/SBMT/TRADE_REQUEST work. Explicit recovery
  validates database-backed requests, seeds the shared ledger and fresh MEE,
  drains submitted executions before measurement, and restores pending limits.
- Recovery does not replay completed trade IDs. It generates fresh market prices
  rather than reconstructing the lost emulator's random state. Recovery
  completions do not inflate measured throughput.
- Exclusive cooperating-runner lease:
  `sp_getapplock`, resource `tpcesim:EGen:run`, principal `public`, owner `Session`,
  mode `Exclusive`, timeout 0, scoped to the target database. A retained
  coordinator connection holds it through worker shutdown.
- This is advisory coordination, NOT continuous fencing after forced coordinator
  session loss or protection against unrelated SQL writers.
- Console Ctrl+C/Ctrl+Break handler signals cancellation only. A 50 ms observer
  requests a nonjoining stop. Workers coordinate shutdown; cancelled runs return
  nonzero and JSON `success=false` with `tool_error: cancelled`.
- EGen SQL operations use a default 30-second query timeout; recovery/submitted
  drain is bounded. An in-flight SQL operation can delay cooperative shutdown.
- Live smoke/full scripts accept `-RecoverPending` to forward current explicit
  recovery between invocations. These scripts/docs must change with the new
  automatic-cleanup default.

Key source files:

```text
cmake\EGen.cmake
tpcesimbuild\src\egen_loader.cpp
tpcesimbuild\include\procedure_normalization.h
tpcesimbuild\src\egen_loader_test.cpp
tpcesim\src\main.cpp
tpcesim\include\workload_simulator.h
tpcesim\src\workload_simulator.cpp
tpcesim\include\egen_runtime.h
tpcesim\src\egen_runtime.cpp
tpcesim\include\egen_sql_adapter.h
tpcesim\src\egen_sql_adapter.cpp
tpcesim\testing\egen-runtime-tests.cpp
tpcesim\offline-tests.ps1
tpcesim\smoke-test.ps1
tpcesim\full-test-suite.ps1
```

## Build and test on the other computer

Read each tool's `.github\copilot-instructions.md`, build guide, and scripts
before modifying/running it. Use each tool's own scripts from its own directory;
do not bypass them with direct compiler/CMake/MSBuild commands.

Prerequisites: Windows x64, Visual Studio 2026 or 2022 C++ build tools, CMake,
PowerShell 7, Microsoft ODBC Driver 18 including its SDK, and the separately
licensed official EGen 1.14.0 kit including `flat_in`.

```powershell
# From the copied tpcesimtools folder. Set the actual new-machine kit path.
$kit = 'C:\TPC-E'
Push-Location .\tpcesimbuild
.\build.ps1 -Clean -EGenRoot $kit -Test
Pop-Location
Push-Location .\tpcesim
.\build.ps1 -Clean -EGenRoot $kit -Test
Pop-Location
```

Clean rebuilds avoid cached original-machine paths. `cmake\EGen.cmake` explicitly
defines `WIN32`: this is required because the simulator overrides CMake flags.
Build-local EGen compatibility shims preserve the original kit unchanged.

Live execution needs an explicitly authorized disposable SQL fixture and an
explicit authentication mode. Match EGen customer count, customers-per-tpsE, and
history days to its stored metadata. Minimum/default customers: 1,000 in
multiples of 1,000; default scale: 500; default history: 300 days.
The one-day history shortcut failed the complete mixed-workload contract:
Trade-Status expects enough history per account. Use the validated 300-day
history for the current full mixed workload, and allow time/disk for the load.

Do not run high-thread-count/stress matrices on a shared machine merely to
complete a checklist. Do not assume the other computer has an authorized
localhost SQL target.

## Completed local evidence, original computer only

User explicitly authorized the original machine's local default SQL Server 2025
instance using Windows authentication. All live work was confined to newly
created, owned disposable fixtures:

- `tpce_egen_validation_48e34ae59c`: one-day history diagnostic, retained.
- `tpce_egen_validation_48e34ae59c_300d`: standard-history fixture used for passing
  mixed-workload/recovery/cancellation tests, retained.

The standard fixture has 1,000 customers, scale 500, 300 history days,
17,280,000 initially completed trades. Builder load/finalization succeeded with
trusted foreign keys and 26 procedures. Its database-scoped MAXDOP was set to 1;
no server-wide setting changes. Both fixtures together were about 14.5 GB
allocated. Do not delete them without authorization.

Latest simulator build with `.\build.ps1 -Test` passed both offline CTest gates:
`offline-output` and `egen-runtime`. Recovery/CLI/script parsing passed.
Focused live tests confirmed:

1. Default dirty-start refusal before customer work and exclusive-lease conflict.
2. Injected SQL failure on one old SBMT trade transitioning to CMPT rolled back
   the complete business transaction. Exact before/after comparison included the
   trade, account/broker balances, 200 holding rows, holding summary, settlement,
   and trade history. The uniquely owned test trigger was removed in `finally`.
3. Explicit recovery then completed that old trade exactly once, with one
   settlement/history entry and no contribution to the measured numerator.
4. Repeated recovery with two workers did not duplicate the old completion.
5. Real isolated-console Ctrl+Break during startup, active measurement, and SQL
   blocked by an owned CUSTOMER table lock returned nonzero/unsuccessful JSON.
   The blocked request hit its 30-second timeout; the owned lock was rolled back.
6. A subsequent two-worker, 100-requests-each run completed 16 measured
   Trade-Results matching the durable delta, with zero SQL errors and one
   expected Trade-Order rollback.
7. Final durable checks: 50 newly completed trades above the initial ID range,
   **27 legitimate PNDG orders/TRADE_REQUEST rows, zero SBMT**, unique settlement
   and completion history, trusted FKs, no open fixture transactions, no leaked
   injection trigger, and the run lease reacquirable.

These are functional checks, not performance, power-loss, exhaustive failure, or
TPC-E compliance validation. The 27 pending limits are exactly why the newly
agreed automatic-cleanup behavior matters: even successful finite runs can leave
legitimate unfinished orders.

Optional raw test JSON and the isolated-console Python helper were saved only in
the original computer's Copilot session folder. They are NOT prerequisites for
continuation and are not included in this folder:
`C:\Users\bobward\.copilot\session-state\cdacb28c-aa5d-4114-987f-e7a4ed22dc32\files`.
This handoff records their relevant outcomes.

## Distribution and scope safeguards

- Imported Microsoft Benchmark Kit SQL retains its original notices.
  Redistribution permission for that separately imported SQL remains unresolved;
  root MIT is not assumed to cover it.
- The supplied TPC EULA conditionally permits distribution under its terms; this
  is distinct from resolving the imported Microsoft SQL's provenance.
- All three existing publish scripts remain blocked. Do not remove those gates,
  publish packages, or integrate these tools into public release assets.
- Do not modify the downloaded EGen source in place or the original backup.
- No Studio integration, public-release blocker, or new public asset was
  authorized. Existing public-release work is separate.

## Next implementation objective

Implement and validate **automatic startup Trade-Cleanup under the existing
exclusive run lease, outside measurement**. Inspect the actual licensed EGen
interfaces and current SQL/schema contracts before deciding the adapter shape;
do not assume an existing working cleanup implementation.

Handle committed unfinished orders consistently and transactionally. Preserve
completed trades and account/holding state, avoid blind deletion, handle
cleanup failure/cancellation safely, and make repeated cleanup idempotent.
Update focused regression tests, CLI/help, smoke/full-suite forwarding, and
related Markdown/HTML docs. Decide deliberately whether explicit resume recovery
remains an advanced option; ordinary reruns should not need it.

Suggested prompt on the other computer:

> Read tpcesimtools\SESSION-HANDOFF.md and the relevant tool guidance. Continue
> the agreed change from mandatory explicit recovery to automatic startup
> Trade-Cleanup, then run. Preserve completed business state and keep all work
> isolated from public release assets. Establish an authorized disposable SQL
> target on this computer before any live testing.

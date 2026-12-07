# sqlsim: a SQL file, a little concurrency, and JSON

Start with the [prerequisites and folder layouts](README.md). Use a dedicated
test database; the examples read metadata rather than creating or loading data.
Manual: [sqlsim.md](../sqlsim/sqlsim.md).

## 1. Run the supplied SQL file once

From the extracted overlay/bundle root:

```powershell
$ErrorActionPreference = 'Stop'
$sqlsim = '.\sqlsim\x64\sqlsim.exe'
$null = Get-Command $sqlsim -CommandType Application -ErrorAction Stop
$server = 'localhost'
$database = 'YourTestDatabase'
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

## Optional: one native replay pass

Review [catalog-replay.xml](../examples/replay/catalog-replay.xml) first. It
contains catalog reads from three captured sessions and no captured database
context; it uses your selected test database.

```powershell
$ErrorActionPreference = 'Stop'
& $sqlsim -S $server -d $database -E -N m `
  -replay fast -replayfile .\examples\replay\catalog-replay.xml -r 1 -q -stoponerror
if ($LASTEXITCODE -ne 0) { throw 'Replay failed; review the summary and errors.' }
```

Fast mode preserves supported statement order per session, not original timing,
transactions, or session state. Capture session count determines concurrency;
`-n 1` would not cap it. Do not select stress mode for this lesson.
[portable-replay.xml](../examples/replay/portable-replay.xml) is an alternative
only when AdventureWorksLT schema/data exists. Other captures can switch
databases using captured context: review them rather than assuming `-d` redirects
everything. sqlpysim does not support replay.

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

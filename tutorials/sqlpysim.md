# sqlpysim: the small-file workflow in Python

Read the [shared prerequisites and layouts](README.md) first. sqlpysim is Public
Preview and uses `mssql-python`, not the native sqlsim ODBC engine.
Manual: [sqlpysim.md](../sqlpysim/sqlpysim.md).

## 1. Choose Python and run the SQL file

Use Python 3.10+ with `sqlpysim\requirements.txt` already installed in that
environment (see the manual for setup). Activate that environment or substitute
its Python executable for `python` below. No separate ODBC Driver 18 install is
required by this engine.

From the checkout or extracted overlay/bundle root:

```powershell
$ErrorActionPreference = 'Stop'
$null = Get-Command python -CommandType Application -ErrorAction Stop
if (-not (Test-Path .\sqlpysim\sqlpysim.py -PathType Leaf)) {
    throw 'sqlpysim.py is missing; use the checkout or extracted overlay root.'
}
$server = 'localhost'
$database = 'YourTestDatabase'
python .\sqlpysim\sqlpysim.py -S $server -d $database -E -N m `
  -i .\examples\sql\01-simple-queries.sql -n 1 -r 1 -stoponerror
if ($LASTEXITCODE -ne 0) { throw 'SQL file run failed; inspect the error above.' }
```

Use an authorized Windows account. For a known local self-signed development
server only, explicitly add `-C`. Do not bypass certificate validation for Azure.
Expect catalog result sets and a summary; no AdventureWorks database is required.
`GO` separates batches, and one iteration runs the whole file. Metadata visibility
depends on the account's permissions.

## 2. Add two connections and inspect JSON

```powershell
$ErrorActionPreference = 'Stop'
python .\sqlpysim\sqlpysim.py -S $server -d $database -E -N m `
  -i .\examples\sql\01-simple-queries.sql -n 2 -r 2 -q `
  -stoponerror -json -o .\sqlpysim-small-results.json
if ($LASTEXITCODE -ne 0) { throw 'Small run failed; do not treat an old result file as new.' }

$result = Get-Content -Raw .\sqlpysim-small-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
$result.success
$result.metrics | Select-Object odbc_driver_version, total_runtime_seconds, `
  total_connection_time_seconds, total_query_execution_time_seconds
$result | Select-Object server_version, server_edition
$result.metrics.errors
if (-not $result.success -or $result.metrics.errors.total -gt 0) {
    throw 'Inspect the result errors before proceeding.'
}
```

Two connections each run the multi-batch file twice. `-q` suppresses returned
rows; JSON contains metrics, not result rows. Despite its historical name,
`metrics.odbc_driver_version` here identifies **mssql-python**. Do not interpret
it as an installed ODBC Driver 18 version.

For optional verbose detail, repeat this same small command with `-v` and inspect
`thread_connections` (`connect_time_ms`, status) and `thread_iterations`
(per-iteration query timing/counts). Native sqlsim's verbose
`metrics.connection_operations` and `metrics.query_execution_operations` are
not interchangeable with these arrays. Driver/client overhead differs, so a
tiny cross-engine timing difference is not a server-performance conclusion.

## 3. Use the same small workload JSON

Read [workload-basic.json](../examples/workload/workload-basic.json), then:

```powershell
$ErrorActionPreference = 'Stop'
python .\sqlpysim\sqlpysim.py -S $server -d $database -E -N m `
  -workload .\examples\workload\workload-basic.json -q -stoponerror `
  -json -o .\sqlpysim-workload-results.json
if ($LASTEXITCODE -ne 0) { throw 'Mixed workload failed; inspect its errors.' }
$mixed = Get-Content -Raw .\sqlpysim-workload-results.json -ErrorAction Stop |
    ConvertFrom-Json -ErrorAction Stop
$mixed.success
$mixed.metrics.errors
if (-not $mixed.success -or $mixed.metrics.errors.total -gt 0) {
    throw 'Inspect the mixed-workload result errors before proceeding.'
}
```

The file defines two read-only groups: three total connections, five iterations
per group, and 10 ms think time in the second group. Group labels containing
“Write” are just labels; the supplied statements are `SELECT`s. Group settings
control workload concurrency/iterations, not global `-n`/`-r`. Do not increase
them for this learning exercise.

## 4. Use an Azure SQL token instead

Assume Azure CLI is already signed in and that identity can connect to the
existing test database. Azure RBAC alone is not SQL database authorization.

```powershell
$ErrorActionPreference = 'Stop'
$null = Get-Command az -ErrorAction Stop
$azureServer = 'your-server.database.windows.net'
$azureDatabase = 'YourTestDatabase'
$token = az account get-access-token --resource https://database.windows.net --query accessToken -o tsv
if ($LASTEXITCODE -ne 0 -or -not $token) { throw 'Acquire a SQL token with the authorized Azure CLI account first.' }
$token | python .\sqlpysim\sqlpysim.py -S $azureServer -d $azureDatabase -T - -N m `
  -i .\examples\sql\01-simple-queries.sql -n 1 -r 1 -stoponerror
$runExitCode = $LASTEXITCODE
Remove-Variable token
if ($runExitCode -ne 0) { throw 'Azure SQL run failed; inspect connectivity, permissions, and token expiry.' }
```

`-T -` accepts the token on standard input, keeping it off process arguments.
Do not add `-E` to token commands. To repeat earlier steps on Azure, replace
`-E` with `-T -`, pipe a fresh token to each invocation, and retain `-d`/`-N m`.
Do not print, commit, or save the token.

## Know the boundaries

- Replay is native sqlsim/Studio-only; do not pass replay XML to sqlpysim.
- `-app` is rejected; the driver reserves the application name (`MSSQL-Python`).
- `-querystats` is optional diagnostic work and adds overhead. Its aggregates
  do not require DMV queries or include native query/plan hashes.
- If later consuming live JSON events, parse each event separately and compute
  deltas for current rates; counters are cumulative.

## If something fails

`ModuleNotFoundError` usually means the selected Python environment lacks the
requirements. An absent script/input means the package or working folder is
wrong. Authentication/network/TLS failures need corrected target permissions,
firewall/connectivity, certificate trust/name, or a fresh token, not more threads.
If JSON is missing or malformed, inspect the exit status and original error
before parsing or retrying; startup failures may not write a file. These steps
are smoke learning, not a full test or release-validation run.

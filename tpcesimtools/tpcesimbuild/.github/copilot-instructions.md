# Copilot Instructions for tpcesimbuild

## Procedure-free scaffold

Start with `..\FRESH-START.md` for original SQL authoring. Imported procedure
folders are ignored and not tracked. Do not fetch them or use the historical
transcript/handoff as implementation inputs. Offline builds/tests must not
depend on them. Missing scripts must fail before any connection or database
changes. Put original replacements in a new tracked folder, not the import paths.

## Project Overview
tpcesimbuild is a C++ command-line tool that generates and populates TPC-E benchmark databases on SQL Server, Azure SQL Database, and Microsoft Fabric.

## Building
**Build**: `.\build.ps1 -EGenRoot 'C:\TPC-E' -Test` (requires CMake, MSVC,
ODBC Driver 18 x64 SDK, PowerShell 7, and separately licensed EGen 1.14.0).
Never modify the downloaded EGen kit or fall back to synthetic data.

## Key Parameters
- `-S <server>` - Server name (required)
- `-d <database>` - Database name (default: TPCE)
- `-s <customers>` - EGen customers (minimum/default 1000; multiples of 1000)
- `-egen-input <path>` - EGen 1.14.0 `flat_in` directory; alternatively `TPC_EGEN_INPUT`
- `-egen-scale <number>` - Customers per tpsE (default 500); match runner
- `-egen-days <number>` - Initial-history workdays (default 300); match runner
- Authentication:
  - `-E` - Windows Integrated (SQL Server only)
  - `-A` - Entra Interactive (Azure/Fabric)
  - `-T <token>` - Access token (Azure/Fabric with `-use-existing`)
  - `-U/-P` - SQL authentication
- Build options:
  - `-drop -d <name>` - Explicitly destroy and recreate the named disposable database; the default refuses an existing name
  - `-use-existing` - Use an empty pre-created database without deleting objects (required for `-T`)
  - `-v` - Verbose output
  - `-json` - Output results as JSON

## Code Style
- C++ uses ODBC for database connectivity
- Exit code 0 = success, non-zero = failure

## Terminal Commands
- **Do NOT use shell redirects** (like `2>&1` or `>`) when running commands
- Run commands directly without output redirection
- The terminal will capture both stdout and stderr automatically

## Important Notes
- Token auth (`-T`) requires `-use-existing` because Azure tokens can't create databases
- Error handling outputs JSON in `-json` mode with errors collected in the `errors` array
- Use `.\build.ps1 -Test` for offline regression checks; live tests need an authorized disposable fixture.
- Imported Benchmark Kit SQL redistribution permission is unresolved; all publish scripts are blocked. See the suite README.

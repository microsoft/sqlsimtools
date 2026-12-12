# Copilot Instructions for tpcesim

## Procedure-free scaffold

Start with `..\FRESH-START.md` for original SQL authoring. Imported procedure
folders and inactive legacy implementation `.cpp` files are not tracked.
Offline builds must work without them. Do not fetch imported procedures or use
the historical transcript/handoff as SQL implementation inputs. Live examples
require an original replacement implementation and an authorized fixture.

## Building the Code

Always use the build script to compile:
```powershell
.\build.ps1
```
Do NOT use cmake, msbuild, or other build commands directly.

After a successful build, ask the user whether to run:
- `.\smoke-test.ps1 -SkipBuild` (quick validation, ~10-30 seconds)
- `.\full-test-suite.ps1 -SkipBuild` (comprehensive validation, ~30-120 seconds)
- `.\publish.ps1` (create release package for distribution)

**Note:** Always use `-SkipBuild` when running tests immediately after `.\build.ps1` to avoid redundant rebuilds.

## Checking Terminal Output Before Acting

**CRITICAL**: Before running any command (build, test, or tpcesim.exe), ALWAYS check the VS Code terminal context first:
- Look at `Last Command:` to see what the user already ran
- Look at `Exit Code:` to see if it succeeded (0) or failed (non-zero)
- Do NOT re-run commands the user has already executed successfully
- If the user just ran a command, ask about the results or wait for them to share output instead of running it again

## Running tpcesim for Testing/Debugging

**CRITICAL**: Always use valid syntax when running tpcesim. Authentication is REQUIRED.

### Valid Command Patterns

```powershell
# Minimal TPC-E benchmark (Windows Auth)
.\build\Release\tpcesim.exe -S localhost -d tpce -E

# Specify threads and iterations
.\build\Release\tpcesim.exe -S localhost -d tpce -E -n 4 -r 1000

# With scale factor
.\build\Release\tpcesim.exe -S localhost -d tpce -E -n 4 -r 1000 -s 5000

# Verbose mode (per-thread progress)
.\build\Release\tpcesim.exe -S localhost -d tpce -E -n 4 -r 100 -v

# JSON output
.\build\Release\tpcesim.exe -S localhost -d tpce -E -n 4 -r 100 -json

# With approximate workload think times
.\build\Release\tpcesim.exe -S localhost -d tpce -E -n 4 -r 100 --tpce-think-times

# With administrative transactions
.\build\Release\tpcesim.exe -S localhost -d tpce -E -n 4 -r 100 --admin-txns

# Azure SQL with Entra Interactive
.\build\Release\tpcesim.exe -S myserver.database.windows.net -d tpce -A -n 4 -r 100
```

### Authentication Options (one REQUIRED)

| Option | Description |
|--------|-------------|
| `-E` | Windows Authentication |
| `-A` | Microsoft Entra (interactive) |
| `-A ActiveDirectoryMsi` | Managed Identity |
| `-T <token>` | Access token |
| `-U <user> -P <pass>` | SQL Authentication |

### Common Invalid Patterns (DO NOT USE)

```powershell
# WRONG: Missing authentication
.\build\Release\tpcesim.exe -S localhost -d tpce

# WRONG: Missing database (required for TPC-E)
.\build\Release\tpcesim.exe -S localhost -E

# WRONG: Long option names not supported (except --tpce-think-times, --admin-txns)
.\build\Release\tpcesim.exe --server localhost
```

### Getting Help

```powershell
# Any of these show help:
.\build\Release\tpcesim.exe
.\build\Release\tpcesim.exe -h
.\build\Release\tpcesim.exe -?
.\build\Release\tpcesim.exe --help
```

### Key Parameters

| Parameter | Description |
|-----------|-------------|
| `-S <server>` | Server name (defaults to localhost if omitted) |
| `-d <database>` | Database name (REQUIRED for TPC-E) |
| `-n <threads>` | Number of concurrent threads (default: 1) |
| `-r <iterations>` | Iterations per thread (default: 100) |
| `-s <customers>` | EGen customer count (default/minimum: 1000, multiples of 1000); match database |
| `-egen-input <path>` | Separately licensed EGen 1.14.0 `flat_in`; alternatively `TPC_EGEN_INPUT` |
| `-egen-scale <number>` | Customers per tpsE (default: 500); match database |
| `-egen-days <number>` | Initial trade-history workdays (default: 300); match database |
| `--recover-pending` | Explicitly restore committed prior-run market requests before measurement; not exact market-price replay |
| `-w <ms>` | Uniform think time in milliseconds |
| `--tpce-think-times` | Use approximate per-transaction think times |
| `--admin-txns` | Include administrative transactions |
| `-v [seconds]` | Verbose mode with optional interval (echoes command line) |
| `-json` | JSON output |
| `-h` | Show help |

## CRITICAL: Code Change Workflow (Follow This Order!)

**⚠️ MANDATORY: Before ANY code change, say aloud:**

> "This change affects **[type]**. Per the dependency table, I must also update **[list of files]**."

If Copilot skips this step, stop it immediately and ask: "What does your copilot-instructions say about this type of change?"

---

### BEFORE Editing Any Code:

1. **STOP: Search for ALL related occurrences FIRST** - Use grep/search to find everywhere the string or pattern appears:
   - Source files (src/*.cpp, include/*.h)
   - Tests (smoke-test.ps1, full-test-suite.ps1)
   - Documentation (tpcesim.md, BUILD.md, README.md, SETUP.md)
   - Examples (examples/*.ps1)
   
   **List all files that will need changes BEFORE proceeding.**

2. **STOP: Read documentation FIRST** - Check tpcesim.md BEFORE making changes to understand:
   - Current sample outputs that may need updating
   - Feature descriptions that may need updating
   - Parameter tables that may need changes
   - Behavioral descriptions that may conflict with your changes

### DURING Code Changes:

3. **Update ALL affected files in a SINGLE response** (not separately):
   - Source code (src/*.cpp, include/*.h)
   - Tests (smoke-test.ps1, full-test-suite.ps1)
   - Documentation (tpcesim.md, BUILD.md, README.md, SETUP.md)
   - Examples (examples/*.ps1)
   
   **Do NOT wait for user to ask "what about docs?" - include them proactively.**

### AFTER Editing Code:

4. **Build and evaluate tpcesim.md**:
   ```powershell
   .\build.ps1
   ```
   After ANY code change, you MUST:
   - Build with `.\build.ps1`
   - Evaluate whether tpcesim.md needs updates (sample outputs, parameter docs, behavior descriptions)
   - Ask the user: "Should I run smoke-test.ps1 (quick) or full-test-suite.ps1 (comprehensive)?"

5. **Run the chosen test suite** - Do NOT consider a change complete until all tests pass.

6. **Verify test counts** - If you add or remove tests, update the test counts in:
   - smoke-test.ps1 (header comment and output message)
   - BUILD.md (smoke test and full test suite counts)
   - README.md (test counts)

### BEFORE Saying "Done":

7. **Review the dependency table below** - For each type of change made, verify all dependent files were updated.

8. **Ask about publishing** - If you changed tpcesim.exe behavior OR tpcesim.md, ask the user:
   "Would you like to publish? Run `.\publish.ps1` to create a release package."

## Key Dependencies (If X changes, update Y)

| If you change... | You MUST also update... |
|------------------|------------------------|
| Output format/text | Tests that validate output, tpcesim.md sample outputs |
| Command-line parameters | Help text in main.cpp, tpcesim.md parameter tables, tests |
| JSON output fields | JSON schema docs in tpcesim.md, JSON validation tests |
| Error messages | Tests that expect specific error text |
| Transaction types | Transaction mix percentages, stored procedure names |
| TPC-E stored procedures | sql/ folder scripts, documentation |
| Examples in -? help text | tpcesim.md, full-test-suite.ps1 example validation tests |
| Examples in tpcesim.md | full-test-suite.ps1 example validation tests |
| Examples folder (add/remove/rename) | tpcesim.md "Example Files" section, examples/README.md |
| Test count (add/remove tests) | smoke-test.ps1 header, BUILD.md test counts, README.md |
| Version number | include/version.h (TPCESIM_VERSION), src/version.rc, tpcesim.md, README.md |
| Verbose vs non-verbose behavior | Both text and JSON output paths, related tests |

## Security and Performance Review Threshold

**After significant code changes, ask the user whether to run a security and performance review.**

### What triggers this prompt:
- **3+ source files modified** in a single session (src/*.cpp, include/*.h)
- **New feature added** that involves user input, network, or file I/O
- **Authentication or connection handling** changes
- **Memory management** changes (allocations, buffers, string handling)
- **Concurrency/threading** changes
- **Any change to ODBC calls** or SQL execution paths

### When threshold is met, ask:
> "This session involved significant code changes ([list types: e.g., 'memory handling, threading, user input']). Would you like me to perform a security and performance review before we finalize?"

### Reference materials:
- Previous security audits in `chatsessions/SECURITY_*.md`
- Performance analysis in `chatsessions/PERFORMANCE_*.md`

## Timestamp Output Guidelines

- Use `TS_OUT` macro for timestamped output (format: "YYYY-MM-DD HH:MM:SS.mmm | ")
- Use `TS_ERR` macro for timestamped error output
- Use raw `std::cout` for JSON output (no timestamps)
- Use raw `std::cout` for help text (no timestamps)
- When building multi-part output, use `std::ostringstream` then single `TS_OUT` call
- Protect multi-threaded output with `outputMutex_` lock

## Verbose Mode (-v) Behavior

- **Without -v**: Clean output with periodic summaries every 30 seconds
- **With -v**: Detailed per-thread progress (24%, 48%, 72%, 96%, completed, disconnecting)
- **With -v**: Echoes the exact command line for troubleshooting
- **With -v**: Shows server edition in summary
- Per-thread progress messages require `config_.verboseIntervalSeconds > 0` check

## Before Saying "Done"

- [ ] All related source files updated
- [ ] All related tests updated  
- [ ] All related documentation updated
- [ ] Full test suite passes
- [ ] No stale test counts in docs

## Version Number Updates

If changing the version number, update ALL of these:
- include/version.h (TPCESIM_VERSION constant - single source of truth for code)
- src/version.rc (VER_FILEVERSION and VER_PRODUCTVERSION - Windows file properties)
- tpcesim.md (title and any version references)
- README.md (if version is mentioned)

## Do NOT

- Modify **existing** files in chatsessions/ folder (these are historical records)
- Use cmake/msbuild directly (always use build.ps1)
- Skip running full-test-suite.ps1 after code changes

## Session Documentation

When asked to create a session summary, save it in `chatsessions/` folder:
- Naming: `SESSION-YYYY-MM-DD-Brief-Description.md`
- Include: What was changed, why, files modified, any gotchas for future sessions
- Purpose: Provides context for future chat sessions about past work

## TPC-E Specific Notes

- Scale factor is measured in customers (minimum 500, increments of 500)
- Transaction mix percentages must match TPC-E specification
- Think times follow TPC-E spec when `--tpce-think-times` is used
- Administrative transactions (Data-Maintenance, Trade-Cleanup) are optional via `--admin-txns`
- Database must have READ_COMMITTED_SNAPSHOT and SNAPSHOT isolation enabled

## Useful Grep Patterns

```powershell
# Find all occurrences of a string across source, tests, and docs
Get-ChildItem -Recurse -Include *.cpp,*.h,*.ps1,*.md | Select-String "pattern" | Where-Object { $_.Path -notmatch "chatsessions" }

# Find output format strings
Get-ChildItem -Recurse -Include *.cpp | Select-String "TS_OUT|std::cout"

# Find test expectations
Get-ChildItem -Include *.ps1 | Select-String "ExpectedOutput"

# Find transaction type references
Get-ChildItem -Recurse -Include *.cpp,*.h | Select-String "TPCETransactionType"
```

# sqlsim Studio macOS ARM64 Public Preview

Starting with 1.1.0, all three tools are Public Preview on Apple Silicon
running macOS 15 or later through a versioned Homebrew bottle. This filename
is retained for compatibility. See the canonical
[macOS Homebrew installation guide](../INSTALL.md#install-on-macos-arm64-homebrew).
Public availability is not evidence that human Mac or Safari acceptance has
passed. Live connections, browser integration, and workload execution still
need validation on users' Macs. Ubuntu 24.04/26.04 LTS x64 and Windows ARM64
Studio are also Public Preview in 1.1.0, using standalone release archives;
their native browser, clean-desktop, and live SQL evidence must likewise be
recorded separately.

The macOS ARM64 build uses macOS's system ICU globalization libraries rather
than the app-local ICU pinned in Windows and Linux builds. Culture-sensitive
sorting and comparisons may differ across platforms; include unexpected
differences in your feedback.

## Requirements and launch

- Apple Silicon Mac running macOS 15 or later.
- Homebrew and Microsoft ODBC Driver 18 for the sqlsim engine.
- A current Safari, Microsoft Edge, Google Chrome, or Firefox browser.
Install the ODBC prerequisite manually, then install and launch:

```bash
brew tap microsoft/mssql-release https://github.com/Microsoft/homebrew-mssql-release
brew trust microsoft/mssql-release
HOMEBREW_ACCEPT_EULA=Y brew install msodbcsql18
brew tap-new --no-git microsoft/sqlsimtools
curl -fL https://github.com/microsoft/sqlsimtools/releases/download/v1.1.0/sqlsimtools.rb \
  -o "$(brew --repository microsoft/sqlsimtools)/Formula/sqlsimtools.rb"
brew trust microsoft/sqlsimtools
brew install --force-bottle microsoft/sqlsimtools/sqlsimtools
sqlsimstudio
```

Skip `brew tap-new` if the local tap already exists. The formula is named
`sqlsimtools`; its public commands are `sqlsim`, `sqlpysim`, and `sqlsimstudio`.
It installs isolated Python 3.11 plus wheels and the OpenSSL-aware
`libexec/python` launcher used by CLI and Studio. Both engines are included;
no user-created Python venv or pip setup is required.

The public release assets are `sqlsimtools-<version>-macos-arm64.tar.gz`
(binary source payload for the formula), `sqlsimtools.rb`,
`sqlsimtools-<version>.arm64_sequoia.bottle.tar.gz`, and `SHA256SUMS-macos.txt`.
Use the formula/bottle, not manual extraction, as the normal install path.

Studio is self-contained; no .NET installation is required. Signing and
notarization are not provided. If macOS blocks it, report the exact message
and stop; never bypass Gatekeeper or remove quarantine.

## First test

Use a non-production database you have permission to load test.

1. Record `sw_vers`, `uname -m`, and the installed Studio/formula version.
2. Confirm that Studio opens in your browser and detects the sqlsim engine.
3. Choose a server, database, and authentication mode. For Azure SQL, start
   with an access token; Entra interactive authentication is Windows-only.
   Never post a token or other credential in an issue.
4. Test the connection and run `SELECT 1` with one thread and one iteration.
5. Confirm results and console output appear. Then try a small repeated
   workload and cancellation before increasing concurrency.
6. Repeat with sqlpysim and compare the experience, not just
   raw timing numbers.
7. Shut down through Studio's shutdown control.

Report feedback in a repository issue or discussion. Include the
build commit, chip, macOS version, browser, engine, target SQL product,
authentication mode, and sanitized reproduction steps. Include no passwords,
tokens, customer data, or credential-bearing connection strings.

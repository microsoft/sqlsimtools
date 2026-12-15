# sqlsimtools for macOS ARM64

Starting with 1.1.0, sqlsim, sqlpysim, and sqlsim Studio are Public Preview on
Apple Silicon running macOS 15 or later through Homebrew. Intel Macs are not
supported. Studio is self-contained; no .NET installation is needed.

Use the versioned Homebrew bottle, not manual execution from this source
payload. The payload is prebuilt software plus Python wheels, documentation,
and optional validation suites; it is not a source-build distribution.

## Install and launch

Follow the [versioned installation guide](https://github.com/microsoft/sqlsimtools/blob/v1.1.0/INSTALL.md#install-on-macos-arm64-homebrew).
Install the formula from the same GitHub Release as this archive; it records
the payload and bottle SHA-256 digests and exact source commit.

Homebrew supplies Python 3.11, OpenSSL, and unixODBC. Install Microsoft's ODBC
Driver 18 separately, accepting its license. Then use:

```bash
sqlsim --version
sqlpysim --version
sqlsimstudio
```

The Python CLI and Studio use the same isolated interpreter and OpenSSL
launcher. Do not replace it with a system Python or activate another virtual
environment to launch the installed tools.

Developer ID signing and Apple notarization are not provided. Human desktop,
quarantine, and Safari acceptance was not obtained before promotion; automated
build/install/startup checks are not that evidence. If macOS blocks execution,
stop and [report the exact message](https://github.com/microsoft/sqlsimtools/issues/new/choose).
Do not disable Gatekeeper or remove quarantine attributes.

Only run workloads against databases you are authorized to test. No live or
load tests run during installation. The optional `run-tests.ps1` defaults to
offline checks; it requires PowerShell and separate explicit consent and
authentication for live/load testing. Keep credentials and customer data out
of issue reports. See `BUILD-INFO.txt` for build provenance.

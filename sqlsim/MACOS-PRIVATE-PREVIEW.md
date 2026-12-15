# sqlsim macOS ARM64 Public Preview

Starting with 1.1.0, all three tools are Public Preview on Apple Silicon
running macOS 15 or later, distributed through a versioned Homebrew bottle.
This filename is retained for compatibility. See the canonical
[macOS Homebrew installation guide](../INSTALL.md#install-on-macos-arm64-homebrew).
Use a dedicated test database, never a production workload.

## Requirements

- Apple Silicon Mac running macOS 15 or later
- Homebrew
- Microsoft ODBC Driver 18 for SQL Server

Install Microsoft's ODBC prerequisite manually, then install the bottle:

```bash
brew tap microsoft/mssql-release https://github.com/Microsoft/homebrew-mssql-release
brew trust microsoft/mssql-release
HOMEBREW_ACCEPT_EULA=Y brew install msodbcsql18
brew tap-new --no-git microsoft/sqlsimtools
curl -fL https://github.com/microsoft/sqlsimtools/releases/download/v1.1.0/sqlsimtools.rb \
  -o "$(brew --repository microsoft/sqlsimtools)/Formula/sqlsimtools.rb"
brew trust microsoft/sqlsimtools
brew install --force-bottle microsoft/sqlsimtools/sqlsimtools
```

For an existing local tap, skip `brew tap-new`. The formula is named
`sqlsimtools`; it installs the public commands `sqlsim`, `sqlpysim`, and
`sqlsimstudio`. No user-created Python virtual environment is needed: the
formula installs isolated Python 3.11 and wheels, with the OpenSSL-aware
`libexec/python` launcher used by both sqlpysim CLI and Studio.

The public release assets are `sqlsimtools-<version>-macos-arm64.tar.gz`
(binary source payload for the formula), `sqlsimtools.rb`,
`sqlsimtools-<version>.arm64_sequoia.bottle.tar.gz`, and `SHA256SUMS-macos.txt`.
Use the formula/bottle installation rather than extracting the payload as
the normal install path.

Signing and notarization are not provided. If macOS blocks execution, stop
and report the exact message; never disable Gatekeeper or remove quarantine
to bypass it. Public Preview does not mean human Mac or Safari acceptance
has passed.

Verify the driver and package:

```bash
odbcinst -q -d
sqlsim --version
sqlsim --help
```

## First live test

Prefer an access token for Azure SQL and pass it through standard input:

```bash
az account get-access-token \
  --resource https://database.windows.net \
  --query accessToken -o tsv |
  sqlsim -S <server>.database.windows.net -d <database> \
    -T - -N m -Q "SELECT @@VERSION"
```

For SQL authentication, pass the password through standard input:

```bash
printf '%s\n' "$SQLSIM_PASSWORD" |
  sqlsim -S <server> -d <database> -U <user> -P - \
    -N m -Q "SELECT @@VERSION"
```

Do not use Microsoft Entra interactive authentication on macOS. Use an access
token, managed identity, service principal, Kerberos integrated
authentication, or SQL authentication.

## What to validate

1. Record the macOS version and `uname -m` output.
2. Record the ODBC Driver 18 version from `brew list --versions msodbcsql18`.
3. Run `--version` and `--help`.
4. Run a single query against a non-production SQL Server or Azure SQL target.
5. Run a small workload before increasing concurrency.
6. Capture JSON with `-json -q -o result.json`.
7. Stop if authentication, TLS, stability, or data-integrity behavior is
   unexpected.

## Feedback

Report non-sensitive results through repository issues or the welcome discussion:
<https://github.com/microsoft/sqlsimtools/discussions/11>.

Include the tool version, macOS version, architecture, ODBC driver version,
target SQL product/version, authentication mode, sanitized command, and JSON
result. Never include passwords, access tokens, connection strings containing
credentials, customer data, or other secrets. Report security vulnerabilities
privately by following
<https://github.com/microsoft/sqlsimtools/security/policy>.

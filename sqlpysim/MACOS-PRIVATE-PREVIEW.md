# sqlpysim macOS ARM64 Public Preview

Starting with 1.1.0, all three tools are Public Preview on Apple Silicon
running macOS 15 or later through a versioned Homebrew bottle. This filename
is retained for compatibility. See the canonical
[macOS Homebrew installation guide](../INSTALL.md#install-on-macos-arm64-homebrew).
Use a dedicated test database, never a production workload.

## Requirements

- Apple Silicon Mac running macOS 15 or later
- Homebrew
- Microsoft ODBC Driver 18 for the sqlsim engine included in the formula

Install the ODBC prerequisite manually, then install the formula:

```bash
brew tap microsoft/mssql-release https://github.com/Microsoft/homebrew-mssql-release
brew trust microsoft/mssql-release
HOMEBREW_ACCEPT_EULA=Y brew install msodbcsql18
brew tap-new --no-git microsoft/sqlsimtools
curl -fL https://github.com/microsoft/sqlsimtools/releases/download/v1.1.0/sqlsimtools.rb \
  -o "$(brew --repository microsoft/sqlsimtools)/Formula/sqlsimtools.rb"
brew trust microsoft/sqlsimtools
brew install --force-bottle microsoft/sqlsimtools/sqlsimtools
sqlpysim --version
sqlpysim --help
```

Skip `brew tap-new` if the local tap already exists. The `sqlsimtools`
formula installs `sqlsim`, `sqlpysim`, and `sqlsimstudio` on PATH. It supplies
isolated Python 3.11, wheels, and the OpenSSL-aware `libexec/python` launcher
for both CLI and Studio; do not create your own venv or install requirements
for this Homebrew path. The mssql-python wheel supplies its own connectivity
layer; the separate ODBC prerequisite is for sqlsim.

Public assets are `sqlsimtools-<version>-macos-arm64.tar.gz` (binary source
payload for the formula), `sqlsimtools.rb`,
`sqlsimtools-<version>.arm64_sequoia.bottle.tar.gz`, and `SHA256SUMS-macos.txt`.
Install the bottle rather than treating the source payload as the normal
extracted-package installation.

Signing and notarization are not provided. If macOS blocks execution, stop
and report the exact message; never bypass Gatekeeper or remove quarantine.
Human Mac and Safari acceptance must not be inferred from Public Preview status.

## First live test

Prefer an access token for Azure SQL and pass it through standard input:

```bash
az account get-access-token \
  --resource https://database.windows.net \
  --query accessToken -o tsv |
  sqlpysim \
    -S <server>.database.windows.net -d <database> \
    -T - -N m -Q "SELECT @@VERSION"
```

For SQL authentication, pass the password through standard input:

```bash
printf '%s\n' "$SQLPYSIM_PASSWORD" |
  sqlpysim \
    -S <server> -d <database> -U <user> -P - \
    -N m -Q "SELECT @@VERSION"
```

Do not use Microsoft Entra interactive authentication on macOS. Use an access
token, managed identity, service principal, Kerberos integrated
authentication, or SQL authentication.

## What to validate

1. Record the macOS version, `uname -m`, and
   `"$(brew --prefix sqlsimtools)/libexec/python" --version`.
2. Record the installed driver with
   `"$(brew --prefix sqlsimtools)/libexec/python" -c "from importlib.metadata import version; print(version('mssql-python'))"`.
3. Run `--version` and `--help`.
4. Run a single query against a non-production SQL Server or Azure SQL target.
5. Run a small workload before increasing concurrency.
6. Capture JSON with `-json -q -o result.json`.
7. Stop if authentication, TLS, stability, or data-integrity behavior is
   unexpected.

## Feedback

Report non-sensitive results through repository issues or the welcome discussion:
<https://github.com/microsoft/sqlsimtools/discussions/11>.

Include the tool version, macOS version, architecture, Python version,
`mssql-python` version, target SQL product/version, authentication mode,
sanitized command, and JSON result. Never include passwords, access tokens,
connection strings containing credentials, customer data, or other secrets.
Report security vulnerabilities privately by following
<https://github.com/microsoft/sqlsimtools/security/policy>.

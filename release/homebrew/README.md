# sqlsimtools 1.1.0 development preview for Homebrew

This pilot packages **sqlsim, sqlpysim, and sqlsim Studio together** for Apple
Silicon running macOS 15 or later, using Homebrew's default `/opt/homebrew`
prefix. It is not a supported macOS release or an Apple-notarized download.
This explicitly authorized package-manager experiment is separate from the
proposed Developer ID signing path for browser-downloaded ZIPs.

The native binaries come from macOS preview run
[47125496426](https://github.com/microsoft/sqlsimtools/actions/runs/47125496426),
source commit `460fdb3aa1d405078a5a905c095e59713362eb9d` on `1.1.0`.
Packaging requires that run to succeed. This candidate includes Studio Live
A/B comparisons, per-query diagnostics, recent connections, the updated
colors/compact layouts, the Studio dependency fix, and whole-run
`-maxruntime` support with Studio's countdown.

The Homebrew package version is **1.1.0-preview20261203.1**. Tool version
output still says **1.0.0** because final release version stamping has not
happened; use `brew list --versions sqlsimtools-preview` and `BUILD-INFO.txt`
to identify this candidate. This is not the final 1.1.0 release.
The isolated Python environment uses **`mssql-python==1.19.0`**. The workflow
downloads official Python wheels with `--only-binary=:all:`. Missing wheels
fail the build; the driver's source is never compiled.

## What CI checks

The workflow builds a Homebrew bottle from the newly validated tester kit and
the published Python wheels. Homebrew's `post_install` hook creates an isolated
Python environment from those bundled wheels, without network downloads or
compilation. This leaves the wheel's native libraries intact instead of asking
Homebrew to rewrite their Mach-O library IDs, which lack sufficient header
padding. A separate, fresh macOS runner installs the
completed bottle, checks Homebrew's `poured_from_bottle` receipt, tests both
engines, and runs the existing authenticated Studio startup smoke test.
It uninstalls/reinstalls the bottle and repeats the checks. Dependencies
are installed from Homebrew bottles, not compiled locally.

Only a successful validation permits creation of the GitHub prerelease.
The release is **public**, experimental, and not marked latest. Its assets
include the formula, bottle, package input archive, checksum manifest, these
instructions, and GitHub build attestations. The recipe input archive exists
for reproducibility; **do not browser-download/extract it to install**.

## Install the experiment

Homebrew must already be installed. This pilot uses a local, non-updating tap;
it does not create another GitHub repository or change the stable release.
Do not use it alongside another installation providing the same command names.
Do not force link over an existing installation.

```bash
brew tap-new --no-git microsoft/sqlsimtools-preview
curl --fail --location \
  https://github.com/microsoft/sqlsimtools/releases/download/homebrew-macos-preview-20261203.1/sqlsimtools-preview.rb \
  --output "$(brew --repository microsoft/sqlsimtools-preview)/Formula/sqlsimtools-preview.rb"
brew trust microsoft/sqlsimtools-preview
brew install --force-bottle microsoft/sqlsimtools-preview/sqlsimtools-preview
brew test microsoft/sqlsimtools-preview/sqlsimtools-preview
```

Stop on any error. The tap creation intentionally fails if it already exists;
do not overwrite an existing tap without reviewing its contents. Homebrew
verifies the bottle against the formula's SHA-256. GitHub attestations can be
checked separately with `gh attestation verify <downloaded-asset> --repo
microsoft/sqlsimtools`. A matching bottle is required: `--force-bottle`
prevents the normal source-build fallback. Do not replace it with a
`--build-from-source` installation.

The Python environment is inside the Homebrew package; no activation, global
pip configuration, or system-Python modification is required.

### Replacing the November 30 Homebrew preview

The experimental tap does not update automatically. If you installed the
previous preview using its local-tap instructions, shut down Studio and run:

```bash
brew list --versions sqlsimtools-preview
brew uninstall sqlsimtools-preview
brew untap microsoft/sqlsimtools-preview
```

Stop on an error, then follow the fresh installation commands above. Only
remove this dedicated preview tap; do not remove another installation or
force-link command names. Studio's saved settings are not deleted.

## Optional live database setup

For native SQL connectivity, install Microsoft's ODBC Driver 18 using the
commands in `brew info microsoft/sqlsimtools-preview/sqlsimtools-preview`.
That is a separate Microsoft license acceptance, not a paid signing service.
Never put credentials in the formula, shell history, reports, or issue comments.

## Real Mac acceptance (still required)

CI is not evidence that Gatekeeper or an organization's endpoint controls will
permit execution on a tester's Mac. Keep normal security protections enabled.
If macOS blocks a launch, stop and report the exact message: do not remove
quarantine attributes or disable Gatekeeper.

1. Record macOS version, chip, and `brew list --versions sqlsimtools-preview`.
2. Run `sqlsim --version`, `sqlpysim --version`, and the `brew test` above.
3. Run `sqlsimstudio`; confirm the browser opens and both engines are detected.
4. On an authorized non-production database, run `SELECT 1` with one thread and
   one iteration using **each engine**. Check results and console output.
5. Test cancellation on a small workload, then Studio's shutdown control.
6. Try Light and Dark themes, recent server/database suggestions, and Live
   A/B with a small query on authorized test targets. Test an optional
   maximum-runtime limit and confirm that the countdown and stopped result
   appear. Login, rollback, and cleanup can exceed the requested deadline.
7. Report sanitized feedback in your existing Private Preview request, or
   [open a Private Preview request](https://github.com/microsoft/sqlsimtools/issues/new?template=private-preview.yml)
   if you are a new tester. Include the package version, chip, macOS/browser
   versions, tool/engine, target/authentication mode, and what passed or failed.
   The original tester can continue in
   [#25](https://github.com/microsoft/sqlsimtools/issues/25). Do not share
   bootstrap URLs/cookies, credentials, private hostnames, SQL data, or tokens.

The original tester kit and maintained suites remain under
`$(brew --prefix sqlsimtools-preview)/libexec`; its legacy ZIP setup instructions
are not the installation procedure for this Homebrew pilot.

## Remove

Shut down Studio first, then:

```bash
brew uninstall sqlsimtools-preview
brew untap microsoft/sqlsimtools-preview
```

Do not delete Studio's user settings to uninstall the application. This pilot
has no automatic update channel; future candidates need explicit instructions.

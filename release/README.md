# Release tooling

This directory contains the repository-level packaging, bundle assembly, and
release validation tools. The authoritative release pipeline is
[`../.github/workflows/release.yml`](../.github/workflows/release.yml); these
scripts support that workflow and equivalent local validation.

## Common commands

Run commands from the repository root:

```powershell
# Stage the independently published tools locally
.\release\publish.ps1 -PublishAll

# Reuse existing binaries
.\release\publish.ps1 -PublishAll -SkipBuild

# Verify that source versions match a proposed release
.\release\check-release-version.ps1 -Version v1.0.0
```

A real release or release-candidate dry run should use the GitHub Actions
workflow described in [`../PROJECT-GUIDE.md`](../PROJECT-GUIDE.md). Local
staging output under `release/sqlsimtools/` can be stale and must not be used
as evidence that a release artifact is correct.

## Files

| File | Purpose |
| --- | --- |
| `publish.ps1` | Runs the sqlsim and sqlpysim publishers for local staging |
| `build-sqlsimtools-bundle.ps1` | Assembles the Windows sqlsimtools bundle containing Studio and both engines |
| `build-macos-tester-kit.ps1` | Assembles a self-contained macOS test installation from validated candidate packages and canonical suites |
| `run-macos-tests.ps1` | Tester-kit runner; defaults to offline checks, gates live/load testing, and writes JSON plus logs |
| `macos-tester-README.md` | Instructions shipped as the tester kit's README |
| `build-studio-preview-kit.ps1` | Stages Ubuntu x64/Windows ARM64 Studio validation kits from existing publisher output and canonical Studio suites; legacy filename retained |
| `run-studio-preview-tests.ps1` | Native-platform Studio tester runner with offline defaults, live/load consent, credential files, and JSON/log reports |
| `test-studio-preview-kit.ps1` | Validates extracted Studio preview kit architecture, safety gates, failure reports, and complete offline results |
| `studio-preview-tester-README.md` | Public Preview validation/feedback instructions shipped in development kits |
| `validate-package-layout.ps1` | Validates an extracted tool package and its documented entry points |
| `check-release-version.ps1` | Confirms version parity across every shipped tool |
| `new-winget-manifest.ps1` | Generates the sqlsim WinGet manifests from existing Windows x64 and ARM64 release ZIPs |
| `test-winget-install.ps1` | Validates a local-manifest WinGet install, command alias, ODBC dependency, and uninstall on a native Windows runner |
| `stage-release-assets.ps1` | Stages seven Windows/Linux/Python packages plus four macOS Homebrew assets; rejects missing/duplicate assets and invalid macOS checksums |
| `check-driver-updates.ps1` | Checks pinned and documented SQL driver versions |
| `OverlayInstall.psm1` | Shared safe overlay-install implementation |
| `test-overlay-install.ps1` | Windows overlay-install behavior tests |
| `test-overlay-install-linux.sh` | Linux overlay-install behavior tests |
| `sqlsimtools-bundle-README.md` | README placed in the assembled bundle |
| `homebrew/sqlsimtools-preview.rb.in` | Shared formula template for stable `sqlsimtools` and the separate legacy preview experiment |
| `homebrew/README.md` | Public macOS payload README |
| `studio-release-README.md` | README for public standalone Ubuntu x64/Windows ARM64 Studio archives |

## Public standalone Studio packages

Starting with 1.1.0, `sqlsimstudio-<version>-linux-x64.tar.gz` and
`sqlsimstudio-<version>-win-arm64.zip` are public release assets. Studio is at
the archive root, beside its native engine, optional Python source/requirements,
documentation, examples, licenses, and commit-linked `BUILD-INFO.json`.
Windows x64 continues to use the complete sqlsimtools bundle.

The normal release workflow builds Linux with the existing Ubuntu script and
calls [`release-studio.yml`](../.github/workflows/release-studio.yml) for native
Windows ARM64 building and fresh-runner validation. The exact Linux archive
is extracted on both Ubuntu 24.04 and 26.04. Each verifier reuses the canonical
kit assembler and safety/offline checks against the extracted bytes; there is
no verifier rebuild or substitute executable. Draft creation waits for all
three native verifiers. No live SQL target is provisioned or inferred.

Public Preview is an explicit maintainer decision. Actual browser/desktop and
fresh platform-specific live SQL/authentication coverage remains incomplete,
not passed. Legacy workflow/helper/artifact names containing `private-preview`
are retained for automation compatibility, not as the current support status.

## macOS Homebrew releases

The reusable [`release-macos.yml`](../.github/workflows/release-macos.yml)
is called by the normal release workflow for both RC dispatches and tags. It
reuses the maintained macOS source/kit checks (the legacy workflow filename
still says `private-preview`), builds a versioned bottle, then installs it on
a fresh Apple Silicon macOS 15 runner. Receipt checks require an actual bottle
pour; CLI/Python/OpenSSL tests, the installed offline suites, Studio wrapper
startup, and uninstall/reinstall must pass before the release job can run.

Four public macOS assets join the seven Windows/Linux/Python product packages:

- `sqlsimtools-<version>-macos-arm64.tar.gz`: prebuilt formula payload, not source code.
- `sqlsimtools-<version>.arm64_sequoia.bottle.tar.gz`: installable bottle.
- `sqlsimtools.rb`: formula with versioned release URLs, SHA-256, and source commit.
- `SHA256SUMS-macos.txt`: checksums of the three files above.

RC URLs name `v<version>-rcN` for testing but are not published. Validation
seeds Homebrew's cache with the exact generated bytes; it does not pretend a
draft/unpublished URL is anonymously downloadable. After publishing, verify
the public download/install path in [INSTALL.md](../INSTALL.md#install-on-macos-arm64-homebrew).
Manual dispatches have read-only permissions and never create tags/releases.
The old unsupported preview workflow remains separate and unchanged in purpose.

Do not edit generated files under `release/sqlsimtools/`. Change the owning
tool's publish script or source files and regenerate the staging output.

## WinGet: test sqlsim before catalog submission

WinGet is a CLI install, not a project overlay. Keep using the release ZIPs
to put workspace examples and agent guidance in a project. No new release
asset is needed. The proposed package ID is `Microsoft.sqlsim`; confirm the
publisher identity before opening the initial catalog PR.

1. Run `.github/workflows/winget-validation.yml` with an artifact run ID and
   version:

   ```powershell
   gh workflow run winget-validation.yml `
       --repo microsoft/sqlsimtools `
       --ref <branch-containing-the-workflow> `
       -f artifact_run_id=<run-id> `
       -f version=1.2.0-rc1
   ```

   The workflow downloads the exact `sqlsim-zips` artifact and runs on fresh
   native x64 and ARM64 Windows runners. It serves the ZIPs only over loopback,
   enables local manifests on the disposable runner, validates and installs
   the package, checks the command alias and ODBC Driver 18, then uninstalls
   it. Hash verification and WinGet's archive malware scan remain enabled;
   no RC ZIP is uploaded to a public host.
2. Before release, require both architecture jobs to pass. If this identifies
   a ZIP defect, fix it and build another RC. The workflow does not connect to
   SQL Server or verify command discovery from a fresh sign-in.
3. After publication, download both standalone Windows ZIPs from the public
   release. Run `new-winget-manifest.ps1` with the stable version and no
   `-InstallerBaseUrl` so it uses the public release URLs and hashes the
   downloaded ZIPs. On disposable native x64 and ARM64 Windows hosts,
   enable local manifests with `winget settings --enable LocalManifestFiles`,
   then run `winget validate --manifest <manifest-directory>` and
   `winget install --manifest <manifest-directory>`. Repeat the
   install and uninstall checks using those unmodified manifests.
4. Submit the three manifests to `microsoft/winget-pkgs` under
   `manifests/m/Microsoft/sqlsim/<version>/` once the publisher identity is
   confirmed. After the catalog update, verify
   `winget install --id Microsoft.sqlsim --exact --source winget` and add it
   to the public install guide.

# Cross-platform release signing plan

**Decision date:** 2026-11-30.
**Status:** Withdrawn as a mandatory backlog item and 1.1.0 release gate.
The proposal below is retained for historical reference, not as active policy
or a list of required maintainer actions. No signing or upload-pause workflow
was implemented by this document.

**Update (2026-12-14):** macOS 15+ ARM64 becomes Public Preview for all three
tools via versioned Homebrew releases starting with 1.1.0. The maintainer
waived waiting for private tester replies; human Mac/quarantine/Safari
acceptance was not obtained. Signing/notarization remains unprovided, not a
mandatory gate. See the [current release decision](RELEASE-PLAN-1.1.0.md#macos-release-decision-2026-12-14).
The older decision and proposal below are historical.

**Earlier decision (2026-11-30):** The maintainer approved a public,
unsupported macOS Homebrew bottle experiment covering sqlsim, sqlpysim, and
Studio, without purchasing signing services or Apple membership, and then
removed the blanket signing requirement from the backlog and release plan.
Homebrew package verification and GitHub provenance are not Apple publisher
verification, do not fix browser-downloaded ZIPs, and still require real-Mac
acceptance. Windows unsigned-app warnings and the separate Defender report
remain possible; WinGet is an installation option, not a signing substitute.
See the [experimental prerelease](https://github.com/microsoft/sqlsimtools/releases/tag/homebrew-macos-preview-20261130.1).
The signing routes below were proposals, not verified Microsoft organizational
requirements.

## 1. Withdrawn proposed policy and scope

Stop distributing new unsigned binary builds, including Private Preview
downloads. Resume a distribution path only after its platform-specific trust
checks pass. Local development and ephemeral CI builds may remain unsigned;
they must not be presented or uploaded as distributable binaries.

This supersedes the earlier decision to defer executable signing in
[#46](https://github.com/microsoft/sqlsimtools/issues/46) and the
[1.1.0 release plan](RELEASE-PLAN-1.1.0.md). The macOS launch report in
[#25](https://github.com/microsoft/sqlsimtools/issues/25) is the immediate
macOS acceptance case.

Signing establishes publisher identity and detects tampering. It does not
prove that software is harmless, guarantee SmartScreen reputation, or resolve
the Defender report in #46 by itself. Keep that investigation separate.

### Platform contract

| Platform | Required protection before distribution |
| --- | --- |
| Windows x64 and ARM64 | Authenticode signatures on our shipped PE executables and any separately shipped PE libraries we produce; approved publisher, SHA-256, trusted RFC 3161 timestamp, and signature verification after extraction. |
| macOS ARM64 | Developer ID Application signatures on our Mach-O executables, appropriate hardened-runtime entitlements, successful Apple notarization, and a validated distribution path. Use a staple-capable container for the recommended installer/download. |
| Ubuntu x64 | Cryptographically signed provenance covering the final archive digest, bound to the approved repository, workflow, and source commit/ref. Linux has no universal Authenticode equivalent for ELF executables; the authenticated archive protects every contained binary. |
| Every distributable archive, including Python source ZIPs and tester kits | SHA-256 and signed provenance for the final bytes, with user-verifiable identity and source information. An adjacent unsigned checksum file alone is insufficient. |

This covers current targets, not new platform support:

- sqlsim: Windows x64/ARM64 and Ubuntu x64; macOS ARM64 Private Preview.
- Studio: Windows x64; Windows ARM64, Ubuntu x64, and macOS ARM64 Private Preview.
- sqlpysim: source overlays on their existing platforms. Do not invent a
  sqlpysim executable or rebuild/re-sign Microsoft's Python driver for users.
- Third-party libraries: inventory and verify their original signatures or
  authenticated upstream package provenance. Preserve vendor identity; do
  not blanket re-sign everything as our code.
- Source scripts and editable examples are covered by authenticated archives.
  Authenticode-signing every sample PowerShell script is not part of this
  binary-signing project. Managed strong-name signing is not a replacement
  for Authenticode.

Existing published releases remain historical unsigned releases. Do not
silently replace their assets, move tags, or claim they were signed. Deliver
signed builds under a new version.

## 2. First actions for the maintainer

These are the external prerequisites; repository code cannot supply them.

| Order | Your action | Required result |
| --- | --- | --- |
| 1 | Pause sharing new unsigned release/preview builds. Arrange temporary workflow upload restrictions while the first enforcement PR is prepared. | No new unsigned executable downloads are promoted. Existing CI is not assumed to be paused just because this plan exists. |
| 2 | Contact Microsoft open-source/release engineering about the permitted publisher identity and signing service for this `microsoft/` repository. | Written approval of Windows signing, Apple organization/team identity, and the Linux provenance mechanism. Do not use a personal certificate that implies Microsoft publisher approval. |
| 3 | Confirm Windows onboarding: Microsoft internal release signing/ESRP if required; otherwise an approved Azure Artifact Signing account and public-trust certificate profile. | An authorized signing profile, approved publisher identity, and owner for renewal/incident response. Azure Artifact Signing is an option, not an already-approved decision. |
| 4 | Obtain access through the approved Apple Developer organization. Request Developer ID Application signing and notarization access. | Approved Team ID, signing certificate/private-key custody, and notarization credentials. Add Developer ID Installer only if a PKG is selected. |
| 5 | Configure protected GitHub signing environments with required reviewers, allowed refs, and narrowly scoped credentials. | Signing can run only for reviewed source from approved refs, not arbitrary PR content. |
| 6 | Approve the macOS delivery format and installation layout described below. | A known clean-install and Gatekeeper test path before packaging changes are implemented. |

Keep private keys, certificate exports/passwords, API keys, and authentication
tokens out of Git, issue comments, chat, logs, and artifacts. Configure them
through approved secret-management channels. Obtain current service pricing
and account requirements during onboarding; do not assume organization
eligibility or free signing.

Recommended authentication:

- Windows managed signing: GitHub OIDC federation with only the permission to
  sign using the approved profile, where the approved service supports it.
- Apple: approved protected credentials, an ephemeral runner keychain, and
  notarization API credentials. Import only during the approved job; remove
  the keychain and temporary credential files even on failure. Prefer the
  organization's managed signing integration if available.
- Linux/global provenance: GitHub artifact attestations using GitHub OIDC,
  subject to organization approval. No long-lived GPG key is needed for this
  proposed baseline. If policy requires an organization-managed signing key
  instead, settle that before implementing the provenance interface.

**First practical step:** get the approved Microsoft signing route and Apple
account owner identified. Linux provenance and CI guard work can proceed
while certificate onboarding is in progress.

## 3. Current distribution paths that must be covered

| Existing path | Required change |
| --- | --- |
| [Release workflow](.github/workflows/release.yml) | Sign staged Windows binaries before ZIP creation, verify bundled copies, authenticate final archives, and make the draft-release job depend on all required trust checks. Manual RC runs must use the same signing and verification path. |
| [Native CI](.github/workflows/sqlsim-ci.yml) | Currently uploads Windows and Linux executables. Stop unsigned executable uploads; PR jobs retain test evidence, not downloadable binary distributions. |
| [macOS preview workflow](.github/workflows/sqlsim-macos-arm64-private-preview.yml) | Currently runs on PRs and uploads executable archives. Separate unsigned build/tests from an approved signed/notarized candidate path; protect every individual archive and the combined tester kit. |
| [Studio preview workflow](.github/workflows/studio-private-preview.yml) | Protect Windows ARM64 and Ubuntu candidate archives and intermediate downloadable kits, not just the final combined artifact. |
| [Python CI](.github/workflows/sqlpysim-ci.yml) | Its upload is source, not a native executable. Keep it clearly labeled CI source; any source archive promoted as a release/candidate receives final-artifact provenance. |
| [Studio CI](.github/workflows/sqlsimstudio-ci.yml) | Keep diagnostic uploads limited to sanitized test evidence; check that failure-artifact directories do not accidentally contain executables or credentials. |
| [Public asset staging](release/stage-release-assets.ps1) | Preserve the five-package contract but explicitly add required checksum/provenance metadata to the allowlist. Reject missing, conflicting duplicate, or unverified inputs; never select an arbitrary same-named archive. |
| Local publish/install helpers | Preserve unsigned developer builds and overlay-install protections. Clearly distinguish local development output from approved distributable packages. |

The public release still has five product packages. Signing metadata is
additional, deliberately documented output, not a sixth tool or a macOS
public launch. Do not accidentally attach Private Preview packages to public
releases.

## 4. Implementation sequence

### Phase A - inventory and fail-closed distribution boundaries

**Owner:** repository implementation; maintainer reviews policy and access.

1. Inventory final package contents by actual executable format, not filename
   extension alone. Include nested sqlsim copies, the .NET apphost, native
   libraries, and every architecture.
2. Record ownership, upstream source/signature, architecture, expected signer,
   source commit, and final hash. Fail verification for unexpected executable
   additions rather than silently skipping them.
3. Keep PR build/tests credential-free. Do not sign PR-produced executables
   with the project's release identity or automatically promote arbitrary
   workflow artifacts by run ID.
4. Introduce the smallest shared verification helpers under
   [release/](release/) and use them from release and preview workflows.
   Gate executable artifact uploads as well as release publication.
5. Restrict signing to reviewed commits on approved protected refs, with
   environment approval. Build the distributable from that trusted source;
   verify artifact identity if it crosses job boundaries.
6. Pin added actions/tools to reviewed immutable versions. Keep permissions
   job-scoped: signing/attestation OIDC only where needed; `contents: write`
   remains restricted to tag-triggered release publication.

**Exit:** a PR cannot obtain signing credentials or publish an unsigned
candidate; a missing signer, signature, or required verification fails closed.
Local unsigned builds and ordinary tests still work.

### Phase B - signed artifact provenance and Linux

**Owner:** repository implementation after provenance approval.

1. Use GitHub artifact attestations for each final distributable archive and
   the final checksum manifest. Pin the approved attestation action by full
   commit SHA; current GitHub documentation uses `actions/attest`.
2. Grant `id-token: write` and `attestations: write` only to the trusted
   attestation job. PR CI does not need these permissions.
3. Generate checksums only after every binary signature, notarization staple,
   packaging operation, and other byte-changing step has finished.
4. Verify the archive's signed digest against the expected repository,
   signer workflow, source commit, and ref. Do not accept an unrelated valid
   GitHub signature as sufficient.
5. Publish the exact attested files, checksum manifest, and verification
   bundles/instructions. Bind preview artifacts to their reviewed candidate
   commit rather than pretending they came from a release tag.
6. Re-extract the same authenticated Ubuntu archive on 24.04 and 26.04, then
   run the existing layout/startup suites. Do not rebuild it for the second
   operating system.

Example verification policy for a future tagged release, using options
confirmed in the installed GitHub CLI:

```powershell
gh attestation verify .\sqlsim-1.1.0-linux-x64.tar.gz `
    --repo microsoft/sqlsimtools `
    --signer-workflow microsoft/sqlsimtools/.github/workflows/release.yml `
    --source-ref refs/tags/v1.1.0 `
    --source-digest <reviewed-commit-sha>
```

This is a future acceptance command, not evidence that 1.1.0 exists or has
been signed. Document the corresponding preview workflow/ref explicitly.
Provide bundle-based verification for downloaded attestations as well, with
the trust-root and identity requirements explained.

**Exit:** altered bytes, wrong repository/workflow/ref/commit, and absent
attestations are rejected. An unsigned adjacent checksum cannot substitute.

### Phase C - Windows Authenticode

**Owner:** repository implementation after approved Windows signing access.

1. Sign the final staged sqlsim x64 and ARM64 executables before the
   per-architecture ZIPs are created.
2. Sign Studio's final published apphost after single-file publishing and
   other transformations, before upload or bundling. Cover the Windows
   ARM64 preview too.
3. Verify approved vendor DLL signatures; sign any separately shipped
   libraries that this repository itself produces. Do not overwrite
   Microsoft/vendor signatures indiscriminately.
4. Use SHA-256 file digests and trusted RFC 3161 timestamps. Check timestamp
   presence and validity explicitly; a successful signing command alone
   is insufficient.
5. Verify signatures and the approved publisher on freshly extracted
   packages, using Windows trust verification such as
   `signtool verify /pa /all /v` plus the timestamp/publisher policy.
6. Reuse identical signed engine bytes in standalone packages and bundles.
   Studio build scripts currently copy engine binaries; ensure no unsigned
   build-tree copy replaces a signed staged copy.
7. Preserve the [bundle assembler](release/build-sqlsimtools-bundle.ps1)
   invariant that the sqlsim/sqlpysim overlays are reused unchanged.
8. Correct company/copyright metadata to approved values, including
   [Studio's project](sqlsimstudio/server/SqlsimStudio.csproj), before signing.
   Do not assume the certificate subject or branding without approval.

**Exit:** both architectures verify, timestamps validate, the Windows x64
bundle and ARM64 preview contain no unsigned project-owned PE files, and
extracted startup/offline suites pass. Test browser downloads on clean
Windows 11 and Windows Server 2025 systems with normal protection enabled;
record SmartScreen/Defender results without promising zero reputation warnings.

### Phase D - macOS Developer ID and notarization

**Owner:** repository implementation after Apple account/certificate access;
maintainer performs or arranges fresh-Mac acceptance.

1. Keep Apple Silicon/macOS 15+ scope and Private Preview status. Signing
   does not establish live SQL or browser compatibility.
2. Finish all executable transformations before signing. Sign project-owned
   code from the inside out with Developer ID Application, stable identifiers,
   secure timestamps, and hardened runtime. Ad hoc signing is not sufficient.
3. Inventory the actual .NET runtime and ODBC/OpenSSL dependencies. Preserve
   upstream signatures. Resolve any notarization/library-validation conflict
   through approved packaging or documented vendor re-signing authorization,
   not a blanket `codesign --deep` signing command.
4. Use reviewed per-executable entitlements. Studio's non-AOT .NET runtime
   needs JIT support; confirm the minimum entitlements against current .NET
   guidance and test actual dynamic ODBC loading. Do not broadly disable
   runtime protections as a convenience.
5. Recommended first container: a signed, notarized DMG carrying the existing
   relocatable tester-kit folder, preserving Studio's relative engine paths.
   Confirm this with the maintainer before changing asset names/layout.
   If a conventional system installation is preferred or acceptance exposes
   limitations, design a signed flat PKG instead and obtain Developer ID
   Installer. Do not add Homebrew and a new installer format simultaneously.
6. Submit the supported container with `notarytool`, wait for `Accepted`,
   retain the sanitized notarization record, staple the ticket to the
   supported container, and validate it. ZIP files and bare Mach-O files
   cannot themselves receive stapled tickets.
7. If raw overlay archives remain offered, validate their signed payload and
   notarization path separately; a signed DMG's ticket does not automatically
   authenticate an independently generated tarball. Cover every offered
   archive with final-artifact provenance.
8. Assess both the container and actual executables with Apple's verification
   tools, and validate signatures again after extraction/copying. Complete
   stapling before final checksums and attestations.

**Exit:** a fresh Mac can download through a browser, mount/extract using the
documented path, run sqlsim help/version, and start Studio without removing
quarantine or overriding Gatekeeper. Also exercise the intended offline
launch behavior and retain quarantine during acceptance. CI launch success
alone does not close #25.

### Phase E - signed candidate, release, and preview resumption

**Owner:** maintainer with repository implementation support.

1. Use `workflow_dispatch` for a signed RC from the reviewed commit. Preserve
   the current rule: no tag or GitHub Release is created by a manual RC run.
2. Download the exact candidate and verify outer provenance, inner native
   signatures, approved identities, layout, and tool versions.
3. Run existing extracted-package startup/offline tests after signing;
   revalidate the macOS tester kit and Studio ARM64/Ubuntu kits, not just
   individual binaries. Use native ARM64 hardware for execution checks.
4. Run representative authorized live SQL checks after signing: connection,
   one-query execution, cancellation, and Studio engine discovery. Signing
   tests do not replace the ordinary release matrix.
5. Test failure paths listed below before permitting distribution.
6. Tag only after all public-package gates pass. Build, sign, verify, and
   attest the tag's outputs before creating the draft Release. Verify that
   the tag resolves to the reviewed RC commit; do not claim a rebuilt tag
   artifact is byte-identical to an RC with different timestamps/metadata.
7. Verify the exact tag-generated files before publishing the draft. Never
   rebuild or modify an already authenticated archive during upload.
8. Resume each preview distribution only after its own signed candidate
   passes. macOS remains Private Preview, and its incomplete qualification
   must not silently remove required Windows/Linux public release assets.

## 5. Required negative tests

| Test | Required outcome |
| --- | --- |
| Missing signing credentials or rejected approval | Distribution stops; no unsigned fallback. |
| Unsigned/replaced nested project executable | Inventory/signature verification fails. |
| Wrong Windows publisher, missing timestamp, invalid chain | Windows candidate rejected. |
| Ad hoc macOS signature, wrong Team ID, missing/rejected notarization, invalid staple | macOS candidate rejected. |
| Changed archive or manifest, valid signature from wrong workflow/ref/commit | Provenance verification fails. |
| Conflicting duplicate archive names or mismatched architecture | Asset staging rejects the candidate. |
| PR/unapproved branch tries to obtain release identity | Environment/OIDC policy denies access; binary uploads remain disabled. |
| ZIP extraction and bundle assembly | Native signatures survive and signed shared engine bytes stay identical. |
| Signing/notarization network outage | Distribution fails explicitly; local development remains available. |
| Key rotation or suspected compromise | Suspend distribution, revoke/rotate through the provider, identify affected artifact hashes, and issue a new release rather than replacing old assets. |

Add focused verifier tests and reuse the existing
[layout validator](release/validate-package-layout.ps1),
[macOS kit tests](release/test-macos-tester-kit.ps1),
[Studio preview tests](release/test-studio-preview-kit.ps1), and
[overlay-install tests](release/test-overlay-install.ps1).
Do not put production signing credentials or private keys into test fixtures.

## 6. Documentation and delivery milestones

Update the release skill, build/release guide, installation guide, per-tool
platform notes, preview tester READMEs, and release notes when enforcement is
implemented. Explain how users verify publisher identity and final archive
provenance. Do not rewrite historical unsigned-release instructions as if
those old assets were signed.

Recommended small PRs:

1. **Distribution guards, inventory, and provenance:** prevent unsigned CI
   binary downloads, establish protected signing boundaries, implement Linux
   and archive verification, and test fail-closed behavior.
2. **Windows signing:** integrate the approved provider and verification for
   x64/ARM64, bundles, and preview kits.
3. **macOS signing/notarization:** approved identities, minimal entitlements,
   supported container, final notarization, and fresh-Mac acceptance.
4. **Release qualification/documentation:** signed RC evidence, user
   verification instructions, and explicit resumption approval.

Windows and macOS onboarding can happen in parallel. Each PR still needs
review and its targeted existing tests; unsigned distribution stays paused
until the relevant gates are enforced and demonstrated.

Afterward, implement Homebrew as a separate installation improvement using
stable, authenticated versioned assets. A tap does not replace publisher
signatures, notarization, or release verification.

### Completion checklist

- [ ] Microsoft signing/publisher route approved.
- [ ] Apple organization identities and notarization access approved.
- [ ] Signing secrets/permissions restricted to reviewed refs and reviewers.
- [ ] Routine CI no longer exports unsigned executable downloads.
- [ ] Windows x64/ARM64 binary and timestamp verification passes.
- [ ] Ubuntu archive provenance passes on 24.04 and 26.04.
- [ ] macOS signed/notarized container and fresh-Mac launch acceptance pass.
- [ ] Every public/preview archive has verified final-byte provenance.
- [ ] Tamper, identity, missing-credential, and outage tests fail closed.
- [ ] Existing packaging, overlay-install, startup, and required live checks pass.
- [ ] Signed RC and tag-produced draft reviewed; user docs updated.
- [ ] Distribution explicitly resumed; historical releases left unchanged.

## 7. References

- [#46: Windows signing investigation and prior deferral](https://github.com/microsoft/sqlsimtools/issues/46)
- [#25: macOS Private Preview launch warning](https://github.com/microsoft/sqlsimtools/issues/25)
- [Azure Artifact Signing integrations](https://learn.microsoft.com/en-us/azure/artifact-signing/how-to-signing-integrations)
- [Azure Artifact Signing GitHub action](https://github.com/Azure/artifact-signing-action)
- [Apple Developer ID](https://developer.apple.com/developer-id/)
- [Apple notarization requirements](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution)
- [Apple custom notarization workflows](https://developer.apple.com/documentation/security/customizing-the-notarization-workflow)
- [.NET macOS publishing and signing](https://learn.microsoft.com/en-us/dotnet/core/deploying/macos)
- [GitHub artifact attestations](https://docs.github.com/en/actions/how-tos/secure-your-work/use-artifact-attestations/use-artifact-attestations)
- [GitHub CLI attestation verification](https://cli.github.com/manual/gh_attestation_verify)

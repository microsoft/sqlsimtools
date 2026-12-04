---
name: sqlsimtools-live-test
description: "Run the sqlsimtools on-demand live SQL validation workflow. USE WHEN: a maintainer asks to run live tests, run the entire test, run Ubuntu x64, or run sqlsim/sqlpysim against SQL Server 2025 in GitHub Actions. DO NOT USE FOR: local builds or tests (use sqlsimtools-build), released workload runs (use sqlsim or sqlpysim), or release publishing (use sqlsimtools-release)."
---

# Run sqlsimtools live validation

This maintainer skill starts the `live-validation.yml` GitHub Actions workflow,
waits for it, and reports the tested ref, commit, SQL Server version, suite
totals, and log artifact.

## Current coverage

Step 1 supports Ubuntu x64 against a fresh SQL Server 2025 Developer container.
It can run `sqlsim`, `sqlpysim`, or both. The full sqlsim suite includes both
1024-thread scale tests, and smoke runs retain the P2 throughput gate. Tests
are not disabled to obtain a green hosted run. The co-located container
previously failed the 1024-connection tests; treat any recurrence as a failed
validation, not a pass. Other selected suites continue after a test failure.
Python installs published wheels only, checks dependencies and `Cursor.cancel()`,
and runs the source's offline unit tests. The workflow currently has no Azure
dependency or repository secrets.

## Run a test

Check `gh auth status` first. Specify the workflow branch and the source ref
separately. Until the workflow is merged, use `--ref feat/live-validation`;
after merging, use `--ref main`:

```powershell
gh workflow run live-validation.yml --repo microsoft/sqlsimtools --ref feat/live-validation `
    -f platform=ubuntu-x64 -f tool=all -f suite=full -f ref=1.1.0
```

Defaults are `ubuntu-x64`, `all`, `full`, and `1.1.0`. For a smoke run, use
`-f suite=smoke`. To run one tool, use `-f tool=sqlsim` or
`-f tool=sqlpysim`. A source commit must be its full 40-character SHA, not an
abbreviated hash. Prefer a full SHA when recording release evidence.

For a focused native scale investigation, select `-f tool=sqlsim -f suite=scale`.
It runs direct and prepared `SELECT 1` checks at 128, 256, 512, and 1024
connections with the gate's 60-second login timeout. Each case must have the
expected successful connection/execution counts and zero failures. Artifacts
include verbose canonical JSON, stdout/stderr, exit codes, peak client memory,
host limits, SQL settings, and sampled host/container resources. Failed cases
remain failures and do not prevent subsequent ladder cases. This diagnostic
mode does not replace either unchanged 1024-connection full-suite test.

The standard four-core runner has not passed the 1024-connection gate.
[Baseline diagnostics](https://github.com/microsoft/sqlsimtools/actions/runs/47406798868)
showed near-four-core SQL Server CPU saturation and substantial `THREADPOOL`
waits. [Increasing workers to 2048](https://github.com/microsoft/sqlsimtools/actions/runs/47407834589)
still failed both 1024-connection cases, so that experiment was removed.
Do not treat more workers or a longer login timeout as a demonstrated fix.
Keep failures visible; a higher-capacity SQL target remains the next experiment.

Find the run just started and wait for its result:

```powershell
gh run list --repo microsoft/sqlsimtools --workflow live-validation.yml `
    --event workflow_dispatch --branch feat/live-validation --limit 5
gh run watch <run-id> --repo microsoft/sqlsimtools --exit-status
```

If the run fails, inspect the logs and download the retained artifacts:

```powershell
gh run view <run-id> --repo microsoft/sqlsimtools --log
gh run download <run-id> --repo microsoft/sqlsimtools `
    --name live-validation-logs --dir "$env:TEMP\sqlsim-live-validation"
```

Report the run URL, source ref and commit, SQL Server build, each suite's
passed/failed/skipped counts, and the relevant failure output. Do not report a
failed or cancelled suite as a successful validation.

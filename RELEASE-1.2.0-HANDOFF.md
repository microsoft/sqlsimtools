# sqlsimtools 1.2.0 handoff — 2026-12-30

## Resume on another computer

In the `microsoft/sqlsimtools` checkout, run `git fetch origin`,
`git switch 1.2.0`, and `git pull --ff-only`. Use this file as context for
the next session. [Draft PR #110](https://github.com/microsoft/sqlsimtools/pull/110)
supersedes #78 and carries fixes #64, #65, and #79, plus the 1.2.0 version
bump and opt-in login retry (#80). Leave #80 on the branch and keep the PR
in draft. Do not merge, tag, or publish until the release gates are clear.

The code tested below was commit `8146a2ba059eebf88ae215ffa24acdb2abc9d992`
(tree `87f0a0af2063cd8b3225200068e3ef3433771894`). This handoff is a docs-only
commit after that point, not a validation receipt for a newer tree. Confirm
the intended comparison with `git diff --stat 8146a2b HEAD`.

## Tier 0 results

Both runs used the full `check-fix.ps1 -Integrated` gate against a local SQL
Server (`localhost/tempdb`, Windows authentication). Both failed the
sqlsim smoke and full-suite steps. The full suite includes a smoke run
and propagates that failure.

| Run completed (UTC) | Standalone smoke | Smoke within the full suite |
|---|---|---|
| 2026-12-30 16:58:30 | P2 scaled 1.61×, below the 2.0× floor | P2 passed at 8.33×; P1 failed because 10,000 iterations took 1.325 s versus 1.326 s for 2,000 |
| 2026-12-30 17:07:08 | P1 passed; P2 scaled 1.11× (0.740 s at one thread, 2.668 s at four) | P1 passed; P2 scaled 1.45× (0.868 s at one thread, 2.394 s at four) |

| Check | Result on both runs |
|---|---|
| Secret scan, Cppcheck, Bandit, Python and NuGet dependency audits, PSScriptAnalyzer, and security-review acknowledgment | Pass |
| sqlsim Windows x64 build and offline tests | Pass |
| sqlpysim unit, smoke, and full suites | Pass (93/93 in the full suite) |
| Studio build, startup smoke, and offline suite | Pass |
| PowerShell/Bash suite parity | Pass |
| Quick performance A/B vs. 1.1.0, five pairs per scenario, −25% floor | Pass for both engines |

On the rerun, the quick A/B median throughput deltas were **−10.19% steady /
+8.66% reconnect** for sqlsim and **−8.69% steady / +6.97% reconnect** for
sqlpysim. Those scenarios are not the P2 scaling workload, so the passing
A/B result does not resolve P2. The earlier, pre-login-retry tree `92327c8`
passed Tier 0, but its receipt does not cover `8146a2b`.

[Tier 1 Live CI](https://github.com/microsoft/sqlsimtools/actions/runs/52795032095)
passed at `8146a2b`, including both engines against SQL Server 2025. All five
release version files report `1.2.0`.

## Next action: isolate sqlsim thread scaling

1. Compare `8146a2b` against `f919df8`, the last commit before login retry.
   Use a separate detached worktree for the baseline. Build both with
   `.\build.ps1 -Architecture x64 -Configuration Release` from each checkout's
   `sqlsim` directory.
2. From the candidate's `sqlsim` directory, alternate the two binaries
   sequentially using `.\smoke-test.ps1 -SkipBuild -SqlsimExecutable
   <absolute-binary-path> -Server localhost -Database tempdb`. Use a quiet,
   dedicated SQL Server 2025 test target. Test 38 (P2) runs `SELECT 1` for
   5,000 iterations per thread; scaling is `4 * T_n1 / T_n4`. Record both
   times and the host's available logical CPUs over several pairs. The
   colocated gate requires at least eight logical CPUs; a skipped test does
   not settle the failure.
3. If both builds miss the floor or results vary widely, rerun on a quiet,
   adequately sized test machine. If only the candidate consistently misses
   the floor, investigate the candidate changes. Do not lower the threshold.
4. Run `.\scripts\check-fix.ps1 -Integrated -SecurityReview
   '<truthful review acknowledgment>'` from the repository root for the exact
   tree being validated; see [the build guide](BUILDING.md#tier-0-commit-gate).
   Record the result in #110. Do not treat the passing Tier 1 run as a
   substitute for a passing Tier 0 receipt.

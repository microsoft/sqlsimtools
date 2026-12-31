#!/usr/bin/env pwsh

<#
.SYNOPSIS
    Tier 0 commit gate: security scans, tests, and a performance guard for a fix.

.DESCRIPTION
    Detects which tools the working tree changes relative to the merge base
    with -Base, then runs only the checks that apply:

      Security  gitleaks on the changed content and branch commits,
                Cppcheck (sqlsim), Bandit and pip-audit (sqlpysim),
                vulnerable NuGet packages (Studio), PSScriptAnalyzer
                (changed PowerShell), and a required human/AI security-review
                acknowledgment when authentication, TLS, token, credential,
                or connection code changes.
      Tests     each tool's own build, unit/offline tests, smoke suite, and
                full suite against a live SQL Server target.
      Perf      scripts/perf-ab.ps1 quick mode against the latest release when
                engine code changes.

    Writes a JSON and Markdown receipt under .check-fix/ keyed to the tested
    content's git tree. The Markdown is safe to paste into a draft PR; keep
    vulnerability details out of the -SecurityReview text for public PRs.

    -InstallHook installs a pre-push hook that blocks pushing a commit whose
    tree has no passing receipt.

.EXAMPLE
    ./scripts/check-fix.ps1 -Integrated

.EXAMPLE
    ./scripts/check-fix.ps1 -Integrated -SecurityReview 'Copilot security-review agent, 2026-12-29: no new findings'

.EXAMPLE
    ./scripts/check-fix.ps1 -StaticOnly
#>

[CmdletBinding(DefaultParameterSetName = 'Integrated')]
param(
    [string]$Base = 'origin/main',
    [string]$Server = 'localhost',
    [string]$Database = 'tempdb',
    [Parameter(ParameterSetName = 'Integrated')][switch]$Integrated,
    [Parameter(ParameterSetName = 'Sql', Mandatory)][string]$Username,
    [Parameter(ParameterSetName = 'Sql', Mandatory)][string]$PasswordFile,
    [Parameter(ParameterSetName = 'Token', Mandatory)][string]$TokenFile,
    [Parameter(ParameterSetName = 'Static', Mandatory)][switch]$StaticOnly,
    [Parameter(ParameterSetName = 'Hook', Mandatory)][switch]$InstallHook,
    [Parameter(ParameterSetName = 'Verify', Mandatory)][switch]$VerifyReceipt,
    [string]$SecurityReview = '',
    [switch]$SecurityFindingsOpen,
    [switch]$SkipFull,
    [switch]$SkipPerf,
    [string]$BaselineVersion = '',
    [string]$WslDistribution = 'Ubuntu'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repoRoot = (git rev-parse --show-toplevel).Trim()
Set-Location -LiteralPath $repoRoot
$stateDir = Join-Path $repoRoot '.check-fix'
$onWindows = $IsWindows -or $env:OS -eq 'Windows_NT'

function Get-WorkingTreeId {
    # Hash the working tree (tracked + untracked, honoring .gitignore) without
    # touching the real index, so the receipt matches the commit that is pushed.
    $tempIndex = [IO.Path]::GetTempFileName()
    $gitDir = (git rev-parse --absolute-git-dir).Trim()
    Copy-Item -LiteralPath (Join-Path $gitDir 'index') -Destination $tempIndex -Force
    $previous = $env:GIT_INDEX_FILE
    try {
        $env:GIT_INDEX_FILE = $tempIndex
        git add -A | Out-Null
        return (git write-tree).Trim()
    } finally {
        $env:GIT_INDEX_FILE = $previous
        Remove-Item -LiteralPath $tempIndex -Force -ErrorAction SilentlyContinue
    }
}

if ($InstallHook) {
    $hooksDir = (git rev-parse --git-path hooks).Trim()
    New-Item -ItemType Directory -Path $hooksDir -Force | Out-Null
    $hook = Join-Path $hooksDir 'pre-push'
    if (Test-Path -LiteralPath $hook) { throw "A pre-push hook already exists at $hook; merge it manually." }
    @'
#!/bin/sh
# Installed by scripts/check-fix.ps1 -InstallHook. Blocks pushes without a
# passing Tier 0 receipt for the pushed commit's tree.
while read local_ref local_sha remote_ref remote_sha; do
  case "$local_sha" in 0000000000000000000000000000000000000000) continue ;; esac
  tree=$(git rev-parse "$local_sha^{tree}")
  pwsh -NoProfile -File scripts/check-fix.ps1 -VerifyReceipt -Base "$tree" || exit 1
done
exit 0
'@ | Set-Content -LiteralPath $hook -Encoding ascii -NoNewline
    if (-not $onWindows) { chmod +x $hook }
    Write-Host "Installed pre-push hook: $hook"
    exit 0
}

if ($VerifyReceipt) {
    # -Base carries the tree id from the hook.
    $receipt = Join-Path $stateDir "receipt-$Base.json"
    if (-not (Test-Path -LiteralPath $receipt)) {
        Write-Host "No Tier 0 receipt for tree $Base. Run ./scripts/check-fix.ps1 before pushing." -ForegroundColor Red
        exit 1
    }
    $data = Get-Content -LiteralPath $receipt -Raw | ConvertFrom-Json
    if (-not $data.passed) {
        Write-Host "The Tier 0 receipt for tree $Base did not pass: $receipt" -ForegroundColor Red
        exit 1
    }
    Write-Host "Tier 0 receipt passed for tree $Base."
    exit 0
}

if ($PSCmdlet.ParameterSetName -eq 'Integrated' -and -not $Integrated) {
    throw 'Choose -Integrated, -Username with -PasswordFile, -TokenFile, or -StaticOnly.'
}
$live = $PSCmdlet.ParameterSetName -ne 'Static'

New-Item -ItemType Directory -Path $stateDir -Force | Out-Null
$mergeBase = (git merge-base $Base HEAD).Trim()
$treeId = Get-WorkingTreeId
$changed = @(
    @(git diff --name-only $mergeBase) + @(git ls-files --others --exclude-standard) |
        Where-Object { $_ } | Sort-Object -Unique
)
$existing = @($changed | Where-Object { Test-Path -LiteralPath (Join-Path $repoRoot $_) -PathType Leaf })

$touches = @{
    sqlsim       = [bool]($changed -match '^sqlsim/')
    sqlsimCode   = [bool]($changed -match '^sqlsim/(src|include|CMakeLists\.txt)')
    sqlpysim     = [bool]($changed -match '^sqlpysim/')
    sqlpysimCode = [bool]($changed -match '^sqlpysim/(sqlpysim\.py|requirements\.txt|setup\.py)$')
    studio       = [bool]($changed -match '^sqlsimstudio/')
}
$suiteChange = [bool]($changed -match '^(sqlsim|sqlpysim)/(full-test-suite|smoke-test)')
$sensitivePattern = '(?i)(auth|token|tls|cert|encrypt|password|secret|credential|connection|login|stdin|odbc_connection|command_line_parser)'
$sensitiveFiles = @($changed | Where-Object { $_ -match '\.(cpp|h|py|cs|ps1|sh|js|cjs)$' -and $_ -notmatch '(?i)(test|tests)/' -and ($_ -match $sensitivePattern -or $_ -match '^(sqlpysim/sqlpysim\.py|sqlsim/src/main\.cpp)$') })
if ($sensitiveFiles.Count -eq 0) {
    $diffText = (git diff $mergeBase -- $existing) -join "`n"
    if ($diffText -match '(?im)^[+-].*\b(SQL_COPT_SS_ACCESS_TOKEN|TrustServerCertificate|Encrypt=|PWD=|access_token|HostNameInCertificate)\b') {
        $sensitiveFiles = @('(diff content touches credential or TLS handling)')
    }
}

$steps = [System.Collections.Generic.List[object]]::new()
$script:skipReason = $null
function Skip-Step([string]$Reason) { $script:skipReason = $Reason }
function Invoke-Step {
    param([string]$Category, [string]$Name, [scriptblock]$Action)
    Write-Host "`n==== [$Category] $Name" -ForegroundColor Cyan
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $status = 'passed'; $detail = ''
    $script:skipReason = $null
    try {
        $global:LASTEXITCODE = 0
        & $Action | Out-Host
        if ($script:skipReason) { $status = 'skipped'; $detail = $script:skipReason }
        elseif ($LASTEXITCODE -ne 0) { $status = 'failed'; $detail = "exit code $LASTEXITCODE" }
    } catch {
        $status = 'failed'; $detail = $_.Exception.Message
    }
    $timer.Stop()
    $color = @{ passed = 'Green'; failed = 'Red'; skipped = 'Yellow' }[$status]
    Write-Host ("==== {0}: {1} ({2:N0}s) {3}" -f $status.ToUpper(), $Name, $timer.Elapsed.TotalSeconds, $detail) -ForegroundColor $color
    $steps.Add([pscustomobject]@{ category = $Category; name = $Name; status = $status; seconds = [math]::Round($timer.Elapsed.TotalSeconds); detail = $detail })
}

function Invoke-InDirectory([string]$Path, [scriptblock]$Action) {
    # Tool scripts run in this session; give them default strictness and error
    # handling instead of inheriting this script's.
    Set-StrictMode -Off
    $ErrorActionPreference = 'Continue'
    Push-Location -LiteralPath (Join-Path $repoRoot $Path)
    try { & $Action } finally { Pop-Location }
}

Write-Host "Tier 0 commit gate"
Write-Host "  merge base : $mergeBase ($Base)"
Write-Host "  tree       : $treeId"
Write-Host "  changed    : $($changed.Count) file(s)"
Write-Host "  tools      : $(@($touches.Keys | Where-Object { $touches[$_] -and $_ -notmatch 'Code$' }) -join ', ')"

# ---- Security -----------------------------------------------------------------
Invoke-Step 'security' 'gitleaks: changed files and branch commits' {
    if (-not (Get-Command gitleaks -ErrorAction SilentlyContinue)) { throw 'gitleaks is not installed (winget install Gitleaks.Gitleaks, or brew install gitleaks).' }
    $scratch = Join-Path ([IO.Path]::GetTempPath()) "check-fix-leaks-$PID"
    try {
        foreach ($file in $existing) {
            $target = Join-Path $scratch $file
            New-Item -ItemType Directory -Path (Split-Path $target) -Force | Out-Null
            Copy-Item -LiteralPath (Join-Path $repoRoot $file) -Destination $target
        }
        if ($existing.Count) {
            gitleaks dir $scratch --no-banner --redact --verbose --exit-code 1
            if ($LASTEXITCODE -ne 0) { return }
        }
        if ((git rev-list --count "$mergeBase..HEAD").Trim() -ne '0') {
            gitleaks git $repoRoot --log-opts "$mergeBase..HEAD" --no-banner --redact --verbose --exit-code 1
        }
    } finally {
        Remove-Item -LiteralPath $scratch -Recurse -Force -ErrorAction SilentlyContinue
    }
}

Invoke-Step 'security' 'Cppcheck (sqlsim, CI settings)' {
    if (-not $touches.sqlsim) { Skip-Step 'sqlsim unchanged'; return }
    $cppArgs = @('--enable=warning,performance,portability', '--error-exitcode=1', '--std=c++17', '--language=c++',
        '--platform=unix64', '-DSQLSIM_PLATFORM_LINUX=1', '-I', 'include', '--suppress=missingIncludeSystem', '--quiet', 'src', 'include')
    $cppcheck = Get-Command cppcheck -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source
    # The Windows installer does not add Cppcheck to PATH.
    if (-not $cppcheck -and $onWindows -and $env:ProgramFiles) {
        $installed = Join-Path $env:ProgramFiles 'Cppcheck\cppcheck.exe'
        if (Test-Path -LiteralPath $installed) { $cppcheck = $installed }
    }
    if ($cppcheck) {
        Invoke-InDirectory 'sqlsim' { & $cppcheck @cppArgs }
    } elseif ($onWindows -and (Get-Command wsl -ErrorAction SilentlyContinue)) {
        wsl -d $WslDistribution --cd (Join-Path $repoRoot 'sqlsim') -- cppcheck @cppArgs
    } else {
        throw 'cppcheck is not installed (Windows: winget install Cppcheck.Cppcheck --version 2.13.0; Ubuntu: sudo apt-get install cppcheck).'
    }
}

$venv = Join-Path $stateDir 'venv'
$venvPython = if ($onWindows) { Join-Path $venv 'Scripts\python.exe' } else { Join-Path $venv 'bin/python' }
if ($touches.sqlpysim) {
    Invoke-Step 'setup' 'Python venv with pinned sqlpysim requirements' {
        if (-not (Test-Path -LiteralPath $venvPython)) {
            $py = if ($onWindows) { 'python' } else { 'python3' }
            & $py -m venv $venv
            if ($LASTEXITCODE -ne 0) { return }
        }
        & $venvPython -m pip install --quiet --disable-pip-version-check -r (Join-Path $repoRoot 'sqlpysim/requirements.txt') bandit pip-audit
    }
}

Invoke-Step 'security' 'Bandit (sqlpysim, CI settings)' {
    if (-not $touches.sqlpysim) { Skip-Step 'sqlpysim unchanged'; return }
    Invoke-InDirectory 'sqlpysim' { & $venvPython -m bandit -q -r sqlpysim.py setup.py --skip B105 }
}

Invoke-Step 'security' 'pip-audit (sqlpysim requirements)' {
    if (-not $touches.sqlpysim) { Skip-Step 'sqlpysim unchanged'; return }
    Invoke-InDirectory 'sqlpysim' { & $venvPython -m pip_audit -r requirements.txt }
}

Invoke-Step 'security' 'Vulnerable NuGet packages (Studio)' {
    if (-not $touches.studio) { Skip-Step 'Studio unchanged'; return }
    $out = dotnet list (Join-Path $repoRoot 'sqlsimstudio/server/SqlsimStudio.csproj') package --vulnerable --include-transitive
    $out | Write-Host
    if ($LASTEXITCODE -eq 0 -and ($out -join "`n") -match '(?i)has the following vulnerable packages') { throw 'vulnerable packages found' }
}

Invoke-Step 'security' 'PSScriptAnalyzer (changed PowerShell, Error severity)' {
    $ps = @($existing | Where-Object { $_ -match '\.(ps1|psm1)$' })
    if (-not $ps.Count) { Skip-Step 'no PowerShell changed'; return }
    $issues = @($ps | ForEach-Object { Invoke-ScriptAnalyzer -Path (Join-Path $repoRoot $_) -Severity Error })
    $issues | Format-Table RuleName, ScriptName, Line, Message -AutoSize | Out-String | Write-Host
    if ($issues.Count) { throw "$($issues.Count) PSScriptAnalyzer error(s)" }
}

Invoke-Step 'security' 'Security-review acknowledgment for sensitive changes' {
    if (-not $sensitiveFiles.Count) { Skip-Step 'no authentication, TLS, credential, or connection code changed'; return }
    Write-Host 'Sensitive changes:'; $sensitiveFiles | ForEach-Object { Write-Host "  $_" }
    if (-not $SecurityReview) {
        throw 'Run a security review of this diff (for example the Copilot security-review agent), then rerun with -SecurityReview "<reviewer, date, outcome>".'
    }
    Write-Host "Recorded review: $SecurityReview"
    if ($SecurityFindingsOpen) { throw 'The security review reports unresolved findings; fix them or record an accepted-risk decision before merging.' }
}

# ---- Tests --------------------------------------------------------------------
$sqlsimAuth = @{}; $pysimSmokeAuth = @{}; $pysimFullAuth = @{}; $secret = $null
switch ($PSCmdlet.ParameterSetName) {
    'Sql' {
        $secret = (Get-Content -LiteralPath $PasswordFile -TotalCount 1).TrimEnd("`r")
        $sqlsimAuth = @{ Username = $Username; Password = $secret }
        $pysimSmokeAuth = $sqlsimAuth; $pysimFullAuth = $sqlsimAuth
    }
    'Token' {
        $secret = (Get-Content -LiteralPath $TokenFile -TotalCount 1).TrimEnd("`r")
        $sqlsimAuth = @{ UseToken = $secret }
        $pysimSmokeAuth = $sqlsimAuth; $pysimFullAuth = $sqlsimAuth
    }
}
$runFull = -not $SkipFull

if ($touches.sqlsim) {
    $sqlsimExe = if ($onWindows) { Join-Path $repoRoot 'sqlsim/build/x64/Release/sqlsim.exe' } else { Join-Path $repoRoot 'sqlsim/build/linux-x64/sqlsim' }
    Invoke-Step 'tests' 'sqlsim build' {
        Invoke-InDirectory 'sqlsim' { if ($onWindows) { .\build.ps1 -Architecture x64 -Configuration Release } else { bash ./build-linux.sh } }
    }
    Invoke-Step 'tests' 'sqlsim offline unit tests' {
        if (-not $onWindows) { Skip-Step 'replay-parser-tests are Windows-only; the Linux smoke runs offline checks'; return }
        Invoke-InDirectory 'sqlsim' {
            .\test-file-paths.ps1; if ($LASTEXITCODE) { return }
            & .\build\x64\Release\replay-parser-tests.exe; if ($LASTEXITCODE) { return }
            .\test-replay.ps1 -SkipOnline
        }
    }
    Invoke-Step 'tests' 'sqlsim smoke suite (live)' {
        if (-not $live) { Skip-Step '-StaticOnly'; return }
        Invoke-InDirectory 'sqlsim' { .\smoke-test.ps1 -SkipBuild -Server $Server -Database $Database @sqlsimAuth }
    }
    Invoke-Step 'tests' 'sqlsim full suite (live, -SkipScale)' {
        if (-not $live) { Skip-Step '-StaticOnly'; return }
        if (-not $runFull) { Skip-Step '-SkipFull'; return }
        Invoke-InDirectory 'sqlsim' { .\full-test-suite.ps1 -SkipBuild -SkipScale -Server $Server -Database $Database @sqlsimAuth }
    }
}

if ($touches.sqlpysim) {
    $venvBin = Split-Path $venvPython
    $savedPath = $env:PATH
    $env:PATH = "$venvBin$([IO.Path]::PathSeparator)$env:PATH"
    try {
        Invoke-Step 'tests' 'sqlpysim unit tests' {
            Invoke-InDirectory 'sqlpysim' { & $venvPython -m unittest discover -s tests -q }
        }
        Invoke-Step 'tests' 'sqlpysim smoke suite (live)' {
            if (-not $live) { Skip-Step '-StaticOnly'; return }
            Invoke-InDirectory 'sqlpysim' { .\smoke-test.ps1 -SkipInstall -Server $Server -Database $Database @pysimSmokeAuth }
        }
        Invoke-Step 'tests' 'sqlpysim full suite (live)' {
            if (-not $live) { Skip-Step '-StaticOnly'; return }
            if (-not $runFull) { Skip-Step '-SkipFull'; return }
            Invoke-InDirectory 'sqlpysim' { .\full-test-suite.ps1 -SkipInstall -ServerName $Server -DatabaseName $Database @pysimFullAuth }
        }
    } finally {
        $env:PATH = $savedPath
    }
}

if ($touches.studio) {
    Invoke-Step 'tests' 'Studio build, startup smoke, and offline suite' {
        if (-not $onWindows) { Skip-Step 'use sqlsimstudio/build-linux.sh on Linux'; return }
        Invoke-InDirectory 'sqlsimstudio' {
            .\build.ps1 -Runtime win-x64; if ($LASTEXITCODE) { return }
            .\smoke-test.ps1 -SkipBuild -StartupOnly -StudioExecutable .\build\win-x64\sqlsimstudio.exe; if ($LASTEXITCODE) { return }
            .\full-test-suite.ps1 -SkipBuild -OfflineOnly -StudioExecutable .\build\win-x64\sqlsimstudio.exe
        }
    }
}

if ($suiteChange) {
    Invoke-Step 'tests' 'PowerShell/Bash suite parity' { & (Join-Path $repoRoot 'scripts/check-suite-parity.ps1') }
}

# ---- Performance ----------------------------------------------------------------
$perfReports = @{}
if (($touches.sqlsimCode -or $touches.sqlpysimCode) -and $live -and -not $SkipPerf) {
    if (-not $BaselineVersion) { $BaselineVersion = (gh release view --repo microsoft/sqlsimtools --json tagName --jq .tagName).Trim().TrimStart('v') }
    $baselineDir = Join-Path $stateDir "baseline-$BaselineVersion"
    $perfAuth = switch ($PSCmdlet.ParameterSetName) {
        'Integrated' { @{ Integrated = $true } }
        'Sql'        { @{ Username = $Username; PasswordFile = $PasswordFile } }
        'Token'      { @{ TokenFile = $TokenFile } }
    }
    $isAzure = $Server -match '\.database\.(windows\.net|fabric\.microsoft\.com)'
    if (-not $isAzure) { $perfAuth.TrustServerCertificate = $true }

    if ($touches.sqlsimCode) {
        Invoke-Step 'perf' "sqlsim quick A/B vs $BaselineVersion" {
            $asset = if ($onWindows) { "sqlsim-$BaselineVersion-win-x64.zip" } else { "sqlsim-$BaselineVersion-linux-x64.tar.gz" }
            $dir = Join-Path $baselineDir 'sqlsim'
            $baseExe = Get-ChildItem -LiteralPath $dir -Recurse -File -Include 'sqlsim.exe', 'sqlsim' -ErrorAction SilentlyContinue | Select-Object -First 1
            if (-not $baseExe) {
                New-Item -ItemType Directory -Path $dir -Force | Out-Null
                gh release download "v$BaselineVersion" --repo microsoft/sqlsimtools --pattern $asset --dir $dir --clobber
                if ($onWindows) { Expand-Archive -LiteralPath (Join-Path $dir $asset) -DestinationPath $dir -Force } else { tar -xzf (Join-Path $dir $asset) -C $dir }
                $baseExe = Get-ChildItem -LiteralPath $dir -Recurse -File -Include 'sqlsim.exe', 'sqlsim' | Select-Object -First 1
            }
            $out = Join-Path $stateDir "perf-sqlsim-$treeId.json"
            & (Join-Path $repoRoot 'scripts/perf-ab.ps1') -Baseline $baseExe.FullName -Candidate $sqlsimExe -Server $Server -Database $Database -OutputFile $out @perfAuth
            $perfReports.sqlsim = $out
        }
    }
    if ($touches.sqlpysimCode) {
        Invoke-Step 'perf' "sqlpysim quick A/B vs $BaselineVersion" {
            $asset = "sqlpysim-$BaselineVersion-src.zip"
            $dir = Join-Path $baselineDir 'sqlpysim'
            $baseScript = Get-ChildItem -LiteralPath $dir -Recurse -File -Filter 'sqlpysim.py' -ErrorAction SilentlyContinue | Select-Object -First 1
            if (-not $baseScript) {
                New-Item -ItemType Directory -Path $dir -Force | Out-Null
                gh release download "v$BaselineVersion" --repo microsoft/sqlsimtools --pattern $asset --dir $dir --clobber
                Expand-Archive -LiteralPath (Join-Path $dir $asset) -DestinationPath $dir -Force
                $baseScript = Get-ChildItem -LiteralPath $dir -Recurse -File -Filter 'sqlpysim.py' | Select-Object -First 1
            }
            $out = Join-Path $stateDir "perf-sqlpysim-$treeId.json"
            & (Join-Path $repoRoot 'scripts/perf-ab.ps1') -Baseline $baseScript.FullName -Candidate (Join-Path $repoRoot 'sqlpysim/sqlpysim.py') `
                -Python $venvPython -Server $Server -Database $Database -OutputFile $out @perfAuth
            $perfReports.sqlpysim = $out
        }
    }
}

# ---- Receipt --------------------------------------------------------------------
$failed = @($steps | Where-Object status -eq 'failed')
$receipt = [ordered]@{
    tier            = 0
    passed          = ($failed.Count -eq 0)
    live            = $live
    tree            = $treeId
    head            = (git rev-parse HEAD).Trim()
    branch          = (git rev-parse --abbrev-ref HEAD).Trim()
    merge_base      = $mergeBase
    target          = if ($live) { "$Server/$Database ($($PSCmdlet.ParameterSetName) auth)" } else { 'none (static only)' }
    generated_utc   = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
    changed_files   = $changed
    sensitive_files = $sensitiveFiles
    security_review = $SecurityReview
    steps           = @($steps)
    perf            = @($perfReports.Keys | ForEach-Object { [pscustomobject]@{ tool = $_; report = (Get-Content -LiteralPath $perfReports[$_] -Raw | ConvertFrom-Json) } })
}
$jsonPath = Join-Path $stateDir "receipt-$treeId.json"
$receipt | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $jsonPath -Encoding utf8

$icon = @{ passed = 'PASS'; failed = 'FAIL'; skipped = 'skip' }
$md = [System.Text.StringBuilder]::new()
[void]$md.AppendLine("### Tier 0 commit gate: $(if ($receipt.passed) { 'PASSED' } else { 'FAILED' })")
[void]$md.AppendLine()
[void]$md.AppendLine("Tree ``$treeId`` on ``$($receipt.branch)`` (HEAD ``$($receipt.head.Substring(0, 7))``), target: $($receipt.target), $($receipt.generated_utc).")
[void]$md.AppendLine()
[void]$md.AppendLine('| Category | Check | Result | Time | Detail |')
[void]$md.AppendLine('|---|---|---|---|---|')
foreach ($s in $steps) { [void]$md.AppendLine("| $($s.category) | $($s.name) | $($icon[$s.status]) | $($s.seconds)s | $($s.detail) |") }
foreach ($p in $receipt.perf) {
    [void]$md.AppendLine()
    [void]$md.AppendLine("Performance ($($p.tool), $($p.report.mode), $($p.report.pairs) pairs, fail below -$($p.report.max_regression_percent)%):")
    foreach ($r in $p.report.results) { [void]$md.AppendLine("- $($r.scenario): $($r.delta_percent)% median throughput (spread $($r.spread_percent)%)") }
}
if ($sensitiveFiles.Count) {
    [void]$md.AppendLine()
    [void]$md.AppendLine("Security review: $(if ($SecurityReview) { $SecurityReview } else { 'MISSING' })$(if ($SecurityFindingsOpen) { ' (unresolved findings)' })")
}
$mdPath = Join-Path $stateDir "receipt-$treeId.md"
$md.ToString() | Set-Content -LiteralPath $mdPath -Encoding utf8

Write-Host "`n$($md.ToString())"
Write-Host "Receipt: $mdPath"
if ($failed.Count) { exit 1 }
exit 0

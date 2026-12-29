#!/usr/bin/env pwsh

<#
.SYNOPSIS
    Paired A/B throughput comparison between a baseline and a candidate engine.

.DESCRIPTION
    Runs the same workload against a baseline and a candidate sqlsim binary or
    sqlpysim script in alternating order, discards the first (warm-up) pair,
    and compares median throughput per scenario. The candidate fails when its
    median throughput drops by more than -MaxRegressionPercent in any scenario.

    Quick mode (default, 5 pairs) is a coarse guard for Tier 0 and Tier 1:
    it catches gross regressions, not single-digit changes. A scenario that
    appears to regress is re-measured with -ConfirmPairs more pairs (default:
    the same as -Pairs; 0 disables) and judged on all kept samples, so one
    noisy sample cannot fail the gate. Use -Mode Precise
    (8 pairs) on a dedicated, idle client and server for Tier 3 release
    comparisons, and read the reported spread before drawing conclusions.

    Secrets are read from a file and passed on stdin (-P - / -T -), never as
    process arguments.

.EXAMPLE
    ./scripts/perf-ab.ps1 -Baseline C:\sqlsim-1.1.0\sqlsim.exe `
        -Candidate .\sqlsim\build\x64\Release\sqlsim.exe -Server localhost -Integrated -TrustServerCertificate

.EXAMPLE
    ./scripts/perf-ab.ps1 -Baseline /tmp/base/sqlpysim.py -Candidate ./sqlpysim/sqlpysim.py `
        -Server localhost -Username sa -PasswordFile /tmp/sa.txt -TrustServerCertificate -Mode Precise
#>

[CmdletBinding(DefaultParameterSetName = 'Integrated')]
param(
    [Parameter(Mandatory)][string]$Baseline,
    [Parameter(Mandatory)][string]$Candidate,
    [string]$Server = 'localhost',
    [string]$Database = 'tempdb',
    [Parameter(ParameterSetName = 'Integrated')][switch]$Integrated,
    [Parameter(ParameterSetName = 'Sql', Mandatory)][string]$Username,
    [Parameter(ParameterSetName = 'Sql', Mandatory)][string]$PasswordFile,
    [Parameter(ParameterSetName = 'Token', Mandatory)][string]$TokenFile,
    [switch]$TrustServerCertificate,
    [ValidateSet('Quick', 'Precise')][string]$Mode = 'Quick',
    [int]$Pairs = 0,
    [int]$ConfirmPairs = -1,
    [ValidateSet('steady', 'reconnect')][string[]]$Scenarios = @('steady', 'reconnect'),
    [int]$Threads = 4,
    [ValidateRange(1, 100)][double]$MaxRegressionPercent = 25,
    [string]$Python = '',
    [string]$OutputFile = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

if ($PSCmdlet.ParameterSetName -eq 'Integrated' -and -not $Integrated) {
    throw 'Choose exactly one authentication mode: -Integrated, -Username with -PasswordFile, or -TokenFile.'
}
if ($Pairs -le 0) { $Pairs = if ($Mode -eq 'Precise') { 8 } else { 5 } }
if ($Pairs -lt 2) { throw '-Pairs must be at least 2 because the first pair is discarded as warm-up.' }
if ($ConfirmPairs -lt 0) { $ConfirmPairs = $Pairs }
if (-not $Python) { $Python = if ($IsWindows -or $env:OS -eq 'Windows_NT') { 'python' } else { 'python3' } }

foreach ($path in @($Baseline, $Candidate)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Engine not found: $path" }
}

$secret = $null
switch ($PSCmdlet.ParameterSetName) {
    'Sql'   { $secret = (Get-Content -LiteralPath $PasswordFile -TotalCount 1).TrimEnd("`r") }
    'Token' { $secret = (Get-Content -LiteralPath $TokenFile -TotalCount 1).TrimEnd("`r") }
}

[string[]]$authArgs = switch ($PSCmdlet.ParameterSetName) {
    'Integrated' { , @('-E') }
    'Sql'        { , @('-U', $Username, '-P', '-') }
    'Token'      { , @('-T', '-') }
}
if ($TrustServerCertificate) { $authArgs += '-C' }

$scenarioArgs = @{
    steady    = [string[]]@('-n', $Threads, '-r', $(if ($Mode -eq 'Precise') { 2000 } else { 1000 }))
    reconnect = [string[]]@('-n', $Threads, '-r', $(if ($Mode -eq 'Precise') { 200 } else { 100 }), '-reconnect')
}

function Invoke-Engine {
    param([string]$Engine, [string[]]$EngineArgs)

    [string[]]$common = @('-S', $Server, '-d', $Database) + $authArgs + @('-Q', 'SELECT 1', '-json', '-v') + $EngineArgs
    $isPython = [IO.Path]::GetExtension($Engine) -eq '.py'
    if ($null -ne $secret) {
        $out = if ($isPython) { $secret | & $Python $Engine @common } else { $secret | & $Engine @common }
    } else {
        $out = if ($isPython) { & $Python $Engine @common } else { & $Engine @common }
    }
    $exit = $LASTEXITCODE
    $text = ($out -join "`n")
    $start = $text.IndexOf('{')
    if ($exit -ne 0 -or $start -lt 0) { throw "$Engine exited $exit without JSON results." }
    $metrics = ($text.Substring($start) | ConvertFrom-Json).metrics
    $ops = if ($EngineArgs -contains '-reconnect') { $metrics.connection_operations } else { $metrics.query_execution_operations }
    if ($metrics.errors.total -gt 0 -or $ops.successful -le 0 -or $metrics.total_runtime_seconds -le 0) {
        throw "$Engine reported errors or no successful operations."
    }
    return [double]$ops.successful / [double]$metrics.total_runtime_seconds
}

function Get-Median([double[]]$Values) {
    $sorted = @($Values | Sort-Object)
    $mid = [math]::Floor($sorted.Count / 2)
    if ($sorted.Count % 2) { return $sorted[$mid] }
    return ($sorted[$mid - 1] + $sorted[$mid]) / 2
}

$samples = [System.Collections.Generic.List[object]]::new()

function Invoke-Pairs([int]$First, [int]$Last, [string[]]$Which) {
    for ($pair = $First; $pair -le $Last; $pair++) {
        foreach ($scenario in $Which) {
            $order = if ($pair % 2) { @('baseline', 'candidate') } else { @('candidate', 'baseline') }
            foreach ($side in $order) {
                $engine = if ($side -eq 'baseline') { $Baseline } else { $Candidate }
                $tps = Invoke-Engine -Engine $engine -EngineArgs $scenarioArgs[$scenario]
                $samples.Add([pscustomobject]@{ pair = $pair; scenario = $scenario; side = $side; throughput = [math]::Round($tps, 2) })
                Write-Host ("pair {0}/{1} {2,-9} {3,-9} {4,10:N1} ops/s" -f $pair, $Last, $scenario, $side, $tps)
            }
        }
    }
}

function Measure-Results {
foreach ($scenario in $Scenarios) {
    $kept = @($samples | Where-Object { $_.scenario -eq $scenario -and $_.pair -gt 1 })
    [double[]]$base = @($kept | Where-Object side -eq 'baseline' | ForEach-Object throughput)
    [double[]]$cand = @($kept | Where-Object side -eq 'candidate' | ForEach-Object throughput)
    $baseMedian = Get-Median $base
    $candMedian = Get-Median $cand
    $delta = (($candMedian - $baseMedian) / $baseMedian) * 100
    $all = $base + $cand
    $spread = ((($all | Measure-Object -Maximum).Maximum - ($all | Measure-Object -Minimum).Minimum) / $baseMedian) * 100
    [pscustomobject]@{
        scenario           = $scenario
        baseline_median    = [math]::Round($baseMedian, 2)
        candidate_median   = [math]::Round($candMedian, 2)
        delta_percent      = [math]::Round($delta, 2)
        spread_percent     = [math]::Round($spread, 2)
        passed             = ($delta -ge -$MaxRegressionPercent)
    }
}
}

Invoke-Pairs 1 $Pairs $Scenarios
$results = @(Measure-Results)
$confirmed = $false
[string[]]$suspect = @($results | Where-Object { -not $_.passed } | ForEach-Object scenario)
if ($suspect.Count -gt 0 -and $ConfirmPairs -gt 0) {
    # One noisy sample can sink a short run; re-measure before failing.
    Write-Host "Possible regression in $($suspect -join ', '); running $ConfirmPairs confirmation pairs." -ForegroundColor Yellow
    Invoke-Pairs ($Pairs + 1) ($Pairs + $ConfirmPairs) $suspect
    $results = @(Measure-Results)
    $confirmed = $true
}

$report = [pscustomobject]@{
    mode                   = $Mode
    pairs                  = $Pairs
    confirm_pairs_run      = $(if ($confirmed) { $ConfirmPairs } else { 0 })
    discarded_warmup_pairs = 1
    max_regression_percent = $MaxRegressionPercent
    baseline               = $Baseline
    candidate              = $Candidate
    results                = @($results)
    samples                = @($samples)
    passed                 = -not ($results | Where-Object { -not $_.passed })
}

$results | Format-Table -AutoSize | Out-String | Write-Host
if ($OutputFile) { $report | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $OutputFile -Encoding utf8 }

if (-not $report.passed) {
    Write-Host "FAIL: candidate throughput dropped more than $MaxRegressionPercent% in at least one scenario." -ForegroundColor Red
    exit 1
}
Write-Host "PASS: no scenario regressed more than $MaxRegressionPercent%." -ForegroundColor Green
exit 0

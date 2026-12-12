param(
    [string]$Executable = (Join-Path $PSScriptRoot 'build\Release\tpcesim.exe'),
    [string]$MetricsExecutable = (Join-Path $PSScriptRoot 'build\Release\metrics-output-tests.exe')
)

$ErrorActionPreference = 'Stop'
function Invoke-OfflineCli([string[]]$Arguments) {
    $startInfo = [System.Diagnostics.ProcessStartInfo]::new()
    $startInfo.FileName = $Executable
    $startInfo.WorkingDirectory = $PSScriptRoot
    $startInfo.UseShellExecute = $false
    $startInfo.RedirectStandardOutput = $true
    $startInfo.RedirectStandardError = $true
    foreach ($argument in $Arguments) { $startInfo.ArgumentList.Add($argument) }
    $process = [System.Diagnostics.Process]::new()
    $process.StartInfo = $startInfo
    try {
        [void]$process.Start()
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        $process.WaitForExit()
        return [pscustomobject]@{
            ExitCode = $process.ExitCode
            Output = $stdout.GetAwaiter().GetResult() + "`n" + $stderr.GetAwaiter().GetResult()
        }
    } finally {
        $process.Dispose()
    }
}

foreach ($case in @(
    @{ Arguments = @('-egen-scale', '1000000', '-egen-days', '3650', '-s1000', '-h') }
    @{ Arguments = @('-egen-scale', '1', '-egen-days', '1', '-s50000', '-h') }
    @{ Arguments = @('--recover-pending', '-h') }
)) {
    $cli = Invoke-OfflineCli $case.Arguments
    if ($cli.ExitCode -ne 0 -or $cli.Output -notmatch 'not TPC-E compliant') {
        throw "Valid CLI boundary values must reach help: $($case.Arguments -join ' ')`n$($cli.Output)"
    }
}
foreach ($case in @(
    @{ Arguments = @('-egen-scale', '1000001', '-h'); Diagnostic = '-egen-scale must be between 1 and 1000000' }
    @{ Arguments = @('-egen-scale', '0', '-h'); Diagnostic = '-egen-scale must be between 1 and 1000000' }
    @{ Arguments = @('-egen-scale', '1000junk', '-h'); Diagnostic = '-egen-scale must be between 1 and 1000000' }
    @{ Arguments = @('-egen-days', '3651', '-h'); Diagnostic = '-egen-days must be between 1 and 3650' }
    @{ Arguments = @('-egen-days', '0', '-h'); Diagnostic = '-egen-days must be between 1 and 3650' }
    @{ Arguments = @('-egen-days', '1000junk', '-h'); Diagnostic = '-egen-days must be between 1 and 3650' }
    @{ Arguments = @('-s1500', '-h'); Diagnostic = 'EGen customer count must be a multiple of 1000' }
    @{ Arguments = @('-s0', '-h'); Diagnostic = 'Customer count must be between 1000 and 50000' }
    @{ Arguments = @('-s51000', '-h'); Diagnostic = 'Customer count must be between 1000 and 50000' }
    @{ Arguments = @('-s1000junk', '-h'); Diagnostic = 'Customer count must be between 1000 and 50000' }
)) {
    $cli = Invoke-OfflineCli $case.Arguments
    if ($cli.ExitCode -eq 0 -or $cli.Output -notmatch [regex]::Escape($case.Diagnostic)) {
        throw "Invalid CLI value must fail with its diagnostic: $($case.Arguments -join ' ')`n$($cli.Output)"
    }
}

$help = & $Executable -h
if ($LASTEXITCODE -ne 0 -or ($help -join "`n") -notmatch 'not TPC-E compliant') {
    throw 'Help must identify the nonofficial workload'
}
$text = & $MetricsExecutable
if ($LASTEXITCODE -ne 0 -or ($text -join "`n") -notmatch 'not an official TPC-E benchmark' -or
    ($text -join "`n") -notmatch 'Completed Trade-Result/sec: 0\.80' -or
    ($text -join "`n") -notmatch 'Throughput \(transactions/sec\): 2\.40' -or
    ($text -join "`n") -notmatch 'Workload Generator: TPC-E EGen 1\.14\.0' -or
    ($text -join "`n") -notmatch 'Pending Limit Orders: 2' -or
    ($text -join "`n") -notmatch 'Pending Submitted Trades: 0' -or
    ($text -join "`n") -notmatch 'Throughput \(transactions/sec\)' -or
    ($text -join "`n") -match 'TPC-E Benchmark Results|tpsE \(transactions/sec\)') {
    throw 'Text results must report nonofficial workload throughput'
}
$json = & $MetricsExecutable -json
if ($LASTEXITCODE -ne 0) { throw 'Metrics fixture failed' }
$result = ($json -join "`n") | ConvertFrom-Json
if ($result.official_tpce_result -ne $false -or
    $result.throughput_metric -ne 'committed_trade_results_per_second' -or
    $result.completed_trade_results -ne 1 -or
    $result.trade_results_per_second -ne 0.8 -or
    $result.tpsE -ne $result.trade_results_per_second -or
    $result.workload_transactions_per_second -ne 2.4 -or
    $result.elapsed_seconds -ne 1.25 -or
    $result.pending_limit_orders -ne 2 -or $result.submitted_market_executions -ne 3 -or
    $result.pending_market_executions -ne 0 -or $result.success -ne $true -or
    $result.pending_submitted_trades -ne 0 -or
    $result.workload_generator.name -ne 'TPC-E EGen' -or
    $result.workload_generator.version -ne '1.14.0' -or
    $result.workload_generator.customers -ne 1000 -or
    $result.workload_generator.customers_per_tpse -ne 500 -or
    $result.workload_generator.initial_trade_days -ne 300 -or
    $result.errors.total -ne 0 -or
    $result.total_transactions -ne 5 -or $result.successful_transactions -ne 3 -or
    $result.failed_transactions -ne 2) {
    throw 'JSON must retain the legacy throughput key and identify nonofficial results with correct totals'
}
function Assert-MetricsInvariants($Metrics) {
    foreach ($field in @('tpsE', 'trade_results_per_second', 'workload_transactions_per_second',
                        'completed_trade_results', 'elapsed_seconds')) {
        if ($null -eq $Metrics.$field -or [double]::IsNaN([double]$Metrics.$field) -or
            [double]::IsInfinity([double]$Metrics.$field) -or $Metrics.$field -lt 0) {
            throw "Missing or invalid metric: $field"
        }
    }
    if ($null -ne $Metrics.PSObject.Properties['pending_limit_orders']) {
        foreach ($field in @('pending_limit_orders', 'submitted_market_executions',
                            'pending_market_executions', 'pending_submitted_trades')) {
            if ($null -eq $Metrics.$field -or $Metrics.$field -lt 0 -or
                [double]::IsNaN([double]$Metrics.$field) -or
                [double]::IsInfinity([double]$Metrics.$field)) {
                throw "Invalid market state: $field"
            }
        }
        if ($Metrics.pending_market_executions -gt $Metrics.submitted_market_executions -or
            $Metrics.pending_submitted_trades -ne $Metrics.pending_market_executions) {
            throw 'Pending market counts must be consistent'
        }
    }
    $count = 0
    $successes = 0
    $failures = 0
    $tradeResults = 0
    foreach ($transaction in $Metrics.transactions) {
        if ($transaction.count -ne ($transaction.successful + $transaction.failed)) {
            throw 'Per-type transaction totals are inconsistent'
        }
        $count += $transaction.count
        $successes += $transaction.successful
        $failures += $transaction.failed
        if ($transaction.type -eq 'Trade-Result') { $tradeResults += $transaction.successful }
        $expectedRate = if ($Metrics.elapsed_seconds -gt 0) {
            $transaction.successful / $Metrics.elapsed_seconds
        } else { 0 }
        if ($null -eq $transaction.transactions_per_second -or
            [Math]::Abs($transaction.transactions_per_second - $expectedRate) -gt 1e-8) {
            throw 'Per-type throughput must use the measurement interval'
        }
    }
    if ($Metrics.total_transactions -ne $count -or $Metrics.successful_transactions -ne $successes -or
        $Metrics.failed_transactions -ne $failures -or $Metrics.completed_trade_results -ne $tradeResults -or
        $Metrics.tpsE -ne $Metrics.trade_results_per_second) {
        throw 'Aggregate metrics must agree with transaction details'
    }
    $expectedPrimary = 0
    $expectedAggregate = 0
    if ($Metrics.elapsed_seconds -gt 0) {
        $expectedPrimary = $tradeResults / $Metrics.elapsed_seconds
        $expectedAggregate = $successes / $Metrics.elapsed_seconds
    }
    if ([Math]::Abs($Metrics.trade_results_per_second - $expectedPrimary) -gt 1e-8 -or
        [Math]::Abs($Metrics.workload_transactions_per_second - $expectedAggregate) -gt 1e-8) {
        throw 'Throughput rates must agree with counts and elapsed time'
    }
    $timestampSeconds = ([datetime]$Metrics.end_time - [datetime]$Metrics.start_time).TotalSeconds
    if ([Math]::Abs($timestampSeconds - $Metrics.elapsed_seconds) -gt 0.0011) {
        throw 'Timestamps must describe the measurement interval, not reporting time'
    }
}
Assert-MetricsInvariants $result
foreach ($mode in @('-json-empty', '-json-zero')) {
    $json = & $MetricsExecutable $mode
    if ($LASTEXITCODE -ne 0) { throw "Metrics fixture failed: $mode" }
    $result = ($json -join "`n") | ConvertFrom-Json
    Assert-MetricsInvariants $result
    if ($mode -eq '-json-empty' -and
        ($null -ne $result.PSObject.Properties['workload_generator'] -or
         $null -ne $result.PSObject.Properties['pending_limit_orders'] -or
         $null -ne $result.PSObject.Properties['pending_submitted_trades'])) {
        throw 'Metrics without runtime provenance must not claim EGen identity or pending-work state'
    }
    if ($result.elapsed_seconds -ne 0 -or $result.trade_results_per_second -ne 0 -or
        $result.workload_transactions_per_second -ne 0) {
        throw "Unstarted and zero-duration measurements must report zero rates: $mode"
    }
}
Write-Host 'Offline output checks passed; no SQL connections were made.'

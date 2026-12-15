BeforeAll {
    $script:repository = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
    $script:converter = Join-Path $script:repository 'sqlsimstudio\examples\convert-workload-for-studio.ps1'
}

Describe 'Shared workload inputs' {
    It 'resolves file groups from the documented <Tool> working directory' -TestCases @(
        @{ Tool = 'sqlsim' }, @{ Tool = 'sqlpysim' }
    ) {
        param($Tool)
        $working = Join-Path $script:repository $Tool
        foreach ($name in 'workload-test.json', 'workload-example-adventureworkslt.json') {
            $definition = Get-Content -Raw (Join-Path $script:repository "examples\workload\$name") | ConvertFrom-Json
            foreach ($group in $definition.workloads) {
                if ($group.file) {
                    Test-Path -LiteralPath (Join-Path $working $group.file) -PathType Leaf | Should -BeTrue
                }
            }
        }
    }

    It 'converts the relocated CLI file workload using its working directory' {
        $output = Join-Path $TestDrive 'converted.json'
        & $script:converter -Path (Join-Path $script:repository 'examples\workload\workload-test.json') `
            -WorkingDirectory (Join-Path $script:repository 'sqlsim') -OutputPath $output
        $converted = Get-Content -Raw $output | ConvertFrom-Json
        $converted.workloads.Count | Should -Be 2
        $converted.workloads[0].queries.Count | Should -Be 7
        $converted.workloads[0].PSObject.Properties.Name | Should -Not -Contain 'file'
        $converted.workloads[0].threads | Should -Be 2
        $converted.workloads[1].queries.Count | Should -Be 2
    }

    It 'retains workload-relative conversion by default' {
        Set-Content (Join-Path $TestDrive 'query.sql') "SELECT 1`nGO`nSELECT 2"
        Set-Content (Join-Path $TestDrive 'workload.json') '{"workloads":[{"file":"query.sql","threads":1,"iterations":2}]}'
        $output = Join-Path $TestDrive 'inline.json'
        & $script:converter -Path (Join-Path $TestDrive 'workload.json') -OutputPath $output
        $converted = Get-Content -Raw $output | ConvertFrom-Json
        $converted.workloads[0].queries.Count | Should -Be 2
        $converted.workloads[0].iterations | Should -Be 2
    }

    It 'fails explicitly on an invalid conversion working directory' {
        { & $script:converter -Path (Join-Path $script:repository 'examples\workload\workload-test.json') `
            -WorkingDirectory (Join-Path $TestDrive 'missing') } | Should -Throw
    }
}

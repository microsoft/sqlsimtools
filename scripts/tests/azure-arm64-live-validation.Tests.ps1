BeforeAll {
    $script:controller = Join-Path $PSScriptRoot '..\azure-arm64-live-validation.ps1'
    function global:az {
        $a = @($args)
        $s = $global:SqlsimArmAzureState
        $s.Calls.Add($a)
        $global:LASTEXITCODE = 0
        $value = @{}
        switch ($a[0..1] -join ' ') {
            'account show' { $value = @{id='11111111-1111-1111-1111-111111111111';tenantId='22222222-2222-2222-2222-222222222222'} }
            'sql db' {
                if ($a[2] -eq 'list-editions') {
                    $value = @(@{supportedServiceLevelObjectives=@(@{name='GP_S_Gen5_2';status='Available'})})
                } elseif ($s.ProvisionFails) { $global:LASTEXITCODE = 7 }
            }
            'group exists' { $value = $s.GroupExists }
            'group create' {
                $s.GroupExists = $true
                $s.GroupName = $a[[array]::IndexOf($a,'--name')+1]
                $s.RunId = $s.GroupName.Substring('rg-sqlsim-arm64-'.Length)
            }
            'group show' { $value = @{tags=@{'sqlsimtools-purpose'=$s.Purpose;'sqlsimtools-run'=$s.RunId}} }
            'group delete' { if ($s.DeleteFails) { $global:LASTEXITCODE = 8 } else { $s.GroupExists = $false } }
            'resource list' {
                $value = @()
                if ($s.ForeignResource) { $value = @(@{id="$($s.Scope)/providers/Microsoft.Storage/storageAccounts/foreign"}) }
            }
            'identity create' { $value = @{clientId='33333333-3333-3333-3333-333333333333';principalId='44444444-4444-4444-4444-444444444444'} }
            'identity federated-credential' { }
            'sql server' {
                $s.Scope = "/subscriptions/11111111-1111-1111-1111-111111111111/resourceGroups/$($s.GroupName)"
                if ($a[2] -eq 'create') { $value = @{id="$($s.Scope)/providers/Microsoft.Sql/servers/sqlsim-arm64-$($s.RunId)"} }
                elseif ($a[2] -eq 'ad-only-auth') { $value = @{azureADOnlyAuthentication=$true} }
            }
            'role assignment' {
                if ($a[2] -eq 'create') {
                    $scope = $a[[array]::IndexOf($a,'--scope')+1]
                    $s.Roles.Add(@{id="$scope/providers/Microsoft.Authorization/roleAssignments/$([guid]::NewGuid())";scope=$scope})
                } elseif ($a[2] -eq 'list') { $value = @($s.Roles.ToArray()) }
                elseif ($a[2] -eq 'delete') {
                    $id = $a[[array]::IndexOf($a,'--ids')+1]
                    for ($i=$s.Roles.Count-1;$i -ge 0;$i--) { if ($s.Roles[$i].id -eq $id) { $s.Roles.RemoveAt($i) } }
                }
            }
            default { throw "Unexpected Azure command: $($a -join ' ')" }
        }
        ConvertTo-Json -InputObject $value -Depth 8 -Compress
    }
    function global:gh {
        $a = @($args)
        $s = $global:SqlsimArmAzureState
        $global:LASTEXITCODE = 0
        switch ($a[0..1] -join ' ') {
            'api repos/microsoft/sqlsimtools/commits/1.1.0' { 'a' * 40 }
            'api repos/microsoft/sqlsimtools/actions/oidc/customization/sub' {
                if ($s.OidcUnavailable) { $global:LASTEXITCODE = 1; return }
                @{use_default=(!$s.CustomOidc);use_immutable_subject=$true;sub_claim_prefix='repo:microsoft@123/sqlsimtools@456'} | ConvertTo-Json -Compress
            }
            'workflow run' { 'https://github.com/microsoft/sqlsimtools/actions/runs/123' }
            'run watch' { if ($s.TestFails) { $global:LASTEXITCODE = 1 } }
            'run view' { 'sanitized runner log' }
            'run download' {
                $directory = $a[[array]::IndexOf($a,'--dir')+1]
                New-Item -ItemType Directory -Path $directory | Out-Null
                @{status='passed';live_status='passed_scale_excluded';source_commit=('a'*40);process_architecture='Arm64'} |
                    ConvertTo-Json | Set-Content -LiteralPath (Join-Path $directory 'arm64-validation.json')
            }
            default { throw "Unexpected GitHub command: $($a -join ' ')" }
        }
    }
}

Describe 'Ephemeral ARM64 SQL lifecycle' {
    BeforeEach {
        $global:SqlsimArmAzureState = [pscustomobject]@{
            Calls=[Collections.Generic.List[object]]::new();Roles=[Collections.Generic.List[object]]::new()
            GroupExists=$false;GroupName='';RunId='';Scope='';Purpose='sqlsimtools-arm64-ephemeral'
            ProvisionFails=$false;TestFails=$false;DeleteFails=$false;ForeignResource=$false
            OidcUnavailable=$false;CustomOidc=$false
        }
        $script:state = $global:SqlsimArmAzureState
        $script:parameters = @{OutputDirectory=(Join-Path $TestDrive ([guid]::NewGuid().ToString('N')))}
        Mock Write-Host {}
    }
    It 'defaults to a read-only plan' {
        & $script:controller @script:parameters
        @($state.Calls | Where-Object { $_ -contains 'create' -or $_ -contains 'delete' }).Count | Should -Be 0
        Test-Path -LiteralPath $parameters.OutputDirectory | Should -BeFalse
    }
    It 'honors WhatIf without provisioning' {
        & $script:controller @script:parameters -Action Run -WhatIf
        $state.GroupExists | Should -BeFalse
        Test-Path -LiteralPath $parameters.OutputDirectory | Should -BeFalse
    }
    It 'deletes the dedicated target and RBAC after passing live validation' {
        & $script:controller @script:parameters -Action Run
        $state.GroupExists | Should -BeFalse
        $state.Roles.Count | Should -Be 0
        $receipt = Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter ephemeral-target.json |
            Get-Content -Raw | ConvertFrom-Json
        $receipt.status | Should -Be 'passed'
        $receipt.teardown | Should -Be 'verified_deleted'
        @($state.Calls | Where-Object { $_ -contains '--admin-password' }).Count | Should -Be 0
        $federation = @($state.Calls | Where-Object { $_[0] -eq 'identity' -and $_[1] -eq 'federated-credential' })[0]
        $federation[[array]::IndexOf($federation,'--subject')+1] | Should -Be 'repo:microsoft@123/sqlsimtools@456:ref:refs/heads/1.1.0'
    }
    It 'tears down after partial provisioning fails' {
        $state.ProvisionFails = $true
        { & $script:controller @script:parameters -Action Run } | Should -Throw '*Azure CLI failed*'
        $state.GroupExists | Should -BeFalse
        $state.Roles.Count | Should -Be 0
    }
    It 'refuses provisioning when repository OIDC settings cannot be read' {
        $state.OidcUnavailable = $true
        { & $script:controller @script:parameters -Action Run } | Should -Throw '*Cannot read repository OIDC*'
        @($state.Calls | Where-Object { $_ -contains 'create' }).Count | Should -Be 0
    }
    It 'refuses speculative trust for a custom repository OIDC template' {
        $state.CustomOidc = $true
        { & $script:controller @script:parameters -Action Run } | Should -Throw '*Unsupported repository OIDC*'
        @($state.Calls | Where-Object { $_ -contains 'create' }).Count | Should -Be 0
    }
    It 'tears down after a failing runner without accepting its success-shaped artifact' {
        $state.TestFails = $true
        { & $script:controller @script:parameters -Action Run } | Should -Throw '*did not pass*'
        $state.GroupExists | Should -BeFalse
    }
    It 'surfaces teardown failure explicitly' {
        $state.DeleteFails = $true
        { & $script:controller @script:parameters -Action Run } | Should -Throw '*Azure CLI failed*'
        $state.GroupExists | Should -BeTrue
    }
    It 'refuses deletion when ownership tags do not match' {
        $state.Purpose = 'another-owner'
        { & $script:controller @script:parameters -Action Run } | Should -Throw '*ownership mismatch*'
        @($state.Calls | Where-Object { $_[0] -eq 'group' -and $_[1] -eq 'delete' }).Count | Should -Be 0
    }
    It 'refuses to delete a group containing unrelated resources' {
        $state.ForeignResource = $true
        { & $script:controller @script:parameters -Action Run } | Should -Throw '*Unrelated resource*'
        @($state.Calls | Where-Object { $_[0] -eq 'group' -and $_[1] -eq 'delete' }).Count | Should -Be 0
    }
    It 'recovers leftover scoped RBAC when the original group is already absent' {
        & $script:controller @script:parameters -Action Run
        $receiptPath = (Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter ephemeral-target.json).FullName
        $state.Roles.Add(@{id="$($state.Scope)/providers/Microsoft.Authorization/roleAssignments/$([guid]::NewGuid())";scope=$state.Scope})
        & $script:controller -Action Cleanup -ReceiptPath $receiptPath
        $state.Roles.Count | Should -Be 0
        (Get-Content -LiteralPath $receiptPath -Raw | ConvertFrom-Json).teardown | Should -Be 'verified_deleted'
    }
    It 'rejects a recovery receipt naming a different resource group' {
        & $script:controller @script:parameters -Action Run
        $receiptPath = (Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter ephemeral-target.json).FullName
        $receipt = Get-Content -LiteralPath $receiptPath -Raw | ConvertFrom-Json
        $receipt.resource_group = 'rg-production'
        $receipt | ConvertTo-Json | Set-Content -LiteralPath $receiptPath
        $before = $state.Calls.Count
        { & $script:controller -Action Cleanup -ReceiptPath $receiptPath } | Should -Throw '*Invalid receipt*'
        $state.Calls.Count | Should -Be $before
    }
}

AfterAll {
    Remove-Item Function:\az,Function:\gh -ErrorAction SilentlyContinue
    Remove-Variable SqlsimArmAzureState -Scope Global -ErrorAction SilentlyContinue
}

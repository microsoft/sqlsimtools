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
                    $value = @(@{supportedServiceLevelObjectives=@(@{name=$a[[array]::IndexOf($a,'--service-objective')+1];status=$s.SkuStatus})})
                } elseif ($a[2] -eq 'show') {
                    $value=@{sku=@{name=($(if($s.BadProvisionedSku){'GP_S_Gen5'}else{$s.ProvisionedSkuName}));
                        tier='GeneralPurpose';family='Gen5';capacity=2};currentServiceObjectiveName='GP_Gen5_2'}
                } elseif ($s.ProvisionFails) { $global:LASTEXITCODE = 7 }
            }
            'group exists' { $value = $s.GroupExists }
            'group create' {
                $s.GroupExists = $true
                $s.GroupName = $a[[array]::IndexOf($a,'--name')+1]
                $s.RunId = $s.GroupName.Substring('rg-sqlsim-arm64-'.Length)
                $s.Scope = "/subscriptions/11111111-1111-1111-1111-111111111111/resourceGroups/$($s.GroupName)"
            }
            'group show' { $value = @{tags=@{'sqlsimtools-purpose'=$s.Purpose;'sqlsimtools-run'=$s.RunId}} }
            'group delete' { if ($s.DeleteFails) { $global:LASTEXITCODE = 8 } else { $s.GroupExists = $false } }
            'resource list' {
                $value = @()
                if ($s.ForeignResource) { $value = @(@{id="$($s.Scope)/providers/Microsoft.Storage/storageAccounts/foreign"}) }
                if ($s.PolicyNsg) { $value = @(@{id="$($s.Scope)/providers/Microsoft.Network/networkSecurityGroups/managed-fixture-subnet"}) }
                if ($s.PaaSServerCreated) { $value += @{id="$($s.Scope)/providers/Microsoft.Sql/servers/sqlsim-arm64-$($s.RunId)"} }
            }
            'deployment group' {
                if ($s.DeploymentFails) { $global:LASTEXITCODE=7 } else {
                    $s.PaaSServerCreated=$true
                    $value=@{properties=@{provisioningState='Succeeded'}}
                }
            }
            'monitor metrics' {
                if ($a[2] -eq 'list-definitions') {
                    $value=@(@{name=@{value='connection_failed'};primaryAggregationType='Total'},
                        @{name=@{value='cpu_percent'};primaryAggregationType='Average'})
                } else { $value=@{value=@()} }
            }
            'rest --method' { $value=@{value=@(@{properties=@{azureADOnlyAuthentication=$s.PaaSOnlyEntra}})} }
            'identity create' { $value = @{clientId='33333333-3333-3333-3333-333333333333';principalId='44444444-4444-4444-4444-444444444444'} }
            'vm list-skus' { $value = @(@{name='Standard_D16s_v5';resourceType='virtualMachines';family='standardDSv5Family';restrictions=@()}) }
            'vm list-usage' { $value = @(@{name=@{value='cores'};currentValue=0;limit=100},@{name=@{value='standardDSv5Family'};currentValue=0;limit=100}) }
            'vm image' { $value = @{name='24.04.20261201'} }
            'vm create' { if ($s.ProvisionFails) { $global:LASTEXITCODE = 7 } }
            'vm run-command' { $value = @{value=@(@{message='SQL Server 2025; SQLSIM_FIXTURE_READY'})} }
            'network nsg' {
                if ($a[2] -eq 'list') {
                    $value = @()
                    if ($s.PolicyNsg) {
                        $subnet = if ($s.SharedPolicyNsg) { "$($s.Scope)/providers/Microsoft.Network/virtualNetworks/unrelated/subnets/default" } else {
                            "$($s.Scope)/providers/Microsoft.Network/virtualNetworks/sqlsim-arm64-$($s.RunId)-vnet/subnets/default"
                        }
                        $rules = if ($s.DenySql) { @(@{access='Deny';direction='Inbound';protocol='*';priority=105;destinationPortRange='1433'}) } else { @() }
                        $value = @(@{id="$($s.Scope)/providers/Microsoft.Network/networkSecurityGroups/managed-fixture-subnet";
                            subnets=@(@{id=$subnet});networkInterfaces=@();securityRules=$rules})
                    }
                }
            }
            'network vnet' { }
            'network nic' { }
            'network public-ip' { $value = @{publicIp=@{ipAddress='203.0.113.5'}} }
            'identity federated-credential' { }
            'sql server' {
                $s.Scope = "/subscriptions/11111111-1111-1111-1111-111111111111/resourceGroups/$($s.GroupName)"
                if ($a[2] -eq 'create') { $value = @{id="$($s.Scope)/providers/Microsoft.Sql/servers/sqlsim-arm64-$($s.RunId)"} }
                elseif ($a[2] -eq 'ad-only-auth') { $value = @{azureADOnlyAuthentication=$true} }
                elseif ($a[2] -eq 'show') {
                    $value=@{publicNetworkAccess=($(if($s.PaaSNetworkDisabled){'Disabled'}else{'Enabled'}));
                        administratorLogin='sqlsim';minimalTlsVersion='1.2'}
                } elseif ($a[2] -eq 'conn-policy') {
                    if ($a[3] -eq 'update' -and -not $s.BadConnectionPolicy) {
                        $s.ConnectionPolicy=$a[[array]::IndexOf($a,'--connection-type')+1]
                    }
                    $value=@{connectionType=$s.ConnectionPolicy}
                } elseif ($a[2] -eq 'firewall-rule') {
                    if ($a[3] -eq 'list') { $value=@($s.FirewallRules.ToArray()) }
                    elseif ($a[3] -eq 'create') {
                        $s.FirewallRules.Add(@{name=$a[[array]::IndexOf($a,'--name')+1];
                            startIpAddress=$a[[array]::IndexOf($a,'--start-ip-address')+1];
                            endIpAddress=$a[[array]::IndexOf($a,'--end-ip-address')+1]})
                    }
                }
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
            'api repos/microsoft/sqlsimtools/actions/runs/456' {
                @{conclusion=$s.MacOSSourceConclusion;head_sha=$s.MacOSSourceCommit;
                    path='.github/workflows/sqlsim-macos-arm64-private-preview.yml'} | ConvertTo-Json -Compress
            }
            'api repos/microsoft/sqlsimtools/actions/oidc/customization/sub' {
                if ($s.OidcUnavailable) { $global:LASTEXITCODE = 1; return }
                @{use_default=(!$s.CustomOidc);use_immutable_subject=$true;sub_claim_prefix='repo:microsoft@123/sqlsimtools@456'} | ConvertTo-Json -Compress
            }
            'api repos/microsoft/sqlsimtools/actions/runs/123/artifacts' {
                $s.NetworkLookups++
                if ($s.ArtifactListFailures -gt 0) {
                    $s.ArtifactListFailures--
                    Write-Error 'gh: Not Found (HTTP 404)' -ErrorAction Continue
                    $global:LASTEXITCODE=1
                    return
                }
                $artifacts = if ($s.NetworkDelayed -and $s.NetworkLookups -eq 1) { @() }
                    elseif ($s.DispatchedWorkflow -eq 'homebrew-macos-preview.yml') {
                        @(@{name='arm64-runner-network'},@{name='arm64-runner-network-redirect'})
                    }
                    elseif ($s.SqlConfig.compare_architectures) { @(@{name='sqlsim-network-ARM64'},@{name='sqlsim-network-x64'}) }
                    else { @(@{name='arm64-runner-network'}) }
                @{artifacts=$artifacts} | ConvertTo-Json -Compress
            }
            'secret set' { $input | Out-Null; $s.SecretName=$a[2]; $s.SecretExists=$true }
            'secret delete' { if ($s.SecretDeleteFails) { $global:LASTEXITCODE=9 } else { $s.SecretExists=$false } }
            'secret list' {
                $secrets = if ($s.SecretExists) { @(@{name=$s.SecretName}) } else { @() }
                ConvertTo-Json -InputObject $secrets -Compress
            }
            'workflow run' {
                $s.DispatchedWorkflow=$a[2]
                $configArg = @($a | Where-Object { $_ -like 'arm64_sql_config=*' })
                if ($configArg.Count) { $s.SqlConfig=$configArg[0].Substring('arm64_sql_config='.Length) | ConvertFrom-Json }
                'https://github.com/microsoft/sqlsimtools/actions/runs/123'
            }
            'run cancel' { $s.CancelCalls++; $s.RunCancelled=$true }
            'run view' {
                if ($a -contains 'status,conclusion') {
                    if ($s.CompletionFailures -gt 0) {
                        $s.CompletionFailures--
                        Write-Error 'HTTP 502: Server Error' -ErrorAction Continue
                        $global:LASTEXITCODE=1
                        return
                    }
                    if ($s.PolicyNsgAfterWatch) { $s.PolicyNsg=$true }
                    @{status='completed';conclusion=($(if($s.TestFails){'failure'}else{'success'}))} | ConvertTo-Json -Compress
                } elseif ($a -contains '--json') {
                    $s.StatusReadAttempts++
                    if ($s.StatusFailures -gt 0) {
                        $s.StatusFailures--
                        Write-Error $s.StatusFailure -ErrorAction Continue
                        $global:LASTEXITCODE=1
                        return
                    }
                    if ($s.NetworkDelayed -and $s.NetworkLookups -eq 1 -and -not $s.RunCancelled) { 'in_progress' } else { 'completed' }
                } else { 'sanitized runner log' }
            }
            'run download' {
                if ($a -contains 'arm64-runner-network' -or $a -contains 'arm64-runner-network-redirect' -or $a -contains 'sqlsim-network-ARM64' -or $a -contains 'sqlsim-network-x64') {
                    $s.NetworkDownloadAttempts++
                    if ($s.NetworkDownloadFailures -gt 0) {
                        $s.NetworkDownloadFailures--
                        Write-Error $s.NetworkDownloadError -ErrorAction Continue
                        $global:LASTEXITCODE=1
                        return
                    }
                }
                $directory = $a[[array]::IndexOf($a,'--dir')+1]
                New-Item -ItemType Directory -Path $directory -Force | Out-Null
                if ($a -contains 'arm64-runner-network' -or $a -contains 'arm64-runner-network-redirect' -or $a -contains 'sqlsim-network-ARM64' -or $a -contains 'sqlsim-network-x64') {
                    $observed = @(if ($a -contains 'arm64-runner-network-redirect') { $s.MacOSEgressIPs } else { '203.0.113.4' })
                    @{ipv4=($(if($a -contains 'sqlsim-network-x64'){'203.0.113.6'}else{$observed[0]}));
                        ipv4_addresses=($(if($s.MacOSEgressMismatch){@('203.0.113.9')}else{$observed}));
                        evidence=($(if($s.BadMacOSEgress){'https'}else{'azure-sql-firewall-rejection'}));
                        server=$s.SqlConfig.server;tls_validation='mandatory';
                        github_run='123';source_commit=($(if ($s.BadNetwork) { 'b'*40 } else { 'a'*40 }))} |
                        ConvertTo-Json | Set-Content -LiteralPath (Join-Path $directory 'runner-network.json')
                    @{success=$false;configuration=@{server=$s.SqlConfig.server;
                        encryption=($(if($s.BadMacOSProbeTls){'Optional'}else{'Mandatory'}))};
                        metrics=@{errors=@{list=@(foreach($address in $observed) {
                            @{type='sql_error';message="Cannot open server '$($s.SqlConfig.server.Split('.')[0])' requested by the login. Client with IP address '$address' is not allowed to access the server."}
                        })}}} | ConvertTo-Json -Depth 10 |
                        Set-Content -LiteralPath (Join-Path $directory 'egress-probes.json')
                    return
                }
                if ($s.SqlConfig.compare_architectures) {
                    $architecture = if ($a -contains 'sqlsim-diagnostics-ARM64') { 'ARM64' } else { 'x64' }
                    $trials = @(foreach ($round in 1..5) { foreach ($threads in 1,3,25) {
                        @{name="round-$round-n$threads";threads=$threads;exit_code=0;timed_out=$false}
                    } })
                    if ($s.BadComparisonEvidence) { $trials[14].name=$trials[0].name }
                    if ($s.ComparisonTrialFails) { $trials[14].exit_code=1 }
                    $controls = @(foreach ($round in 1..5) {
                        @{name="control-round-$round-n25";threads=25;failed_workers=0;workers=@(
                            foreach ($worker in 1..25) { @{worker=$worker;connected=$true;completed_executions=10;phase='completed';errors=@();client_net_address='203.0.113.4'} }
                        )}
                    })
                    if ($s.BadControlEvidence) { $controls[4].workers=$controls[4].workers[0..23] }
                    if ($s.ControlWorkerFails) {
                        $controls[0].failed_workers=1
                        $controls[0].workers[0].connected=$false
                        $controls[0].workers[0].completed_executions=0
                        $controls[0].workers[0].phase='connect'
                        $controls[0].workers[0].errors=@(@{sql_state='08S01';native_error=10054;message='Test reset'})
                    }
                    @{status='completed';trace_status='captured';source_commit=('a'*40);architecture=$architecture;
                        os_architecture=$architecture;process_architecture=$architecture;server=$s.SqlConfig.server;
                        database='validation';sqlsim_retry_count=$s.SqlConfig.retry_count;sqlsim_retry_delay_seconds=$s.SqlConfig.retry_delay;
                        connection_policy=$s.SqlConfig.connection_policy;
                        trials=$trials;control_trials=$controls;failed_trials=([int][bool]$s.ComparisonTrialFails);odbc_version='2018.0187.0001.01'} |
                        ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $directory 'connection-diagnostics.json')
                    return
                }
                @{status='passed';live_status='passed_scale_excluded';source_commit=('a'*40);process_architecture='Arm64';authentication='sql';
                    platform='macOS';os_architecture='Arm64';source_run='456';
                    sqlsim_retry_count=($(if($s.BadRetryEvidence){0}else{$s.SqlConfig.retry_count}));
                    sqlsim_retry_delay_seconds=$s.SqlConfig.retry_delay} |
                    ConvertTo-Json | Set-Content -LiteralPath (Join-Path $directory 'arm64-validation.json')
            }
            default { throw "Unexpected GitHub command: $($a -join ' ')" }
        }
    }
    function global:ssh-keygen {
        $a=@($args)
        $key=$a[[array]::IndexOf($a,'-f')+1]
        'test-only private key' | Set-Content -LiteralPath $key
        'test-only public key' | Set-Content -LiteralPath "$key.pub"
        $global:LASTEXITCODE=0
    }
}

Describe 'Ephemeral ARM64 SQL lifecycle' {
    BeforeEach {
        $global:SqlsimArmAzureState = [pscustomobject]@{
            Calls=[Collections.Generic.List[object]]::new();Roles=[Collections.Generic.List[object]]::new()
            GroupExists=$false;GroupName='';RunId='';Scope='';Purpose='sqlsimtools-arm64-ephemeral'
            ProvisionFails=$false;TestFails=$false;DeleteFails=$false;ForeignResource=$false
            OidcUnavailable=$false;CustomOidc=$false
            SecretName='';SecretExists=$false;SecretDeleteFails=$false;BadNetwork=$false
            PolicyNsg=$false;SharedPolicyNsg=$false;DenySql=$false;PolicyNsgAfterWatch=$false
            PaaSServerCreated=$false;PaaSNetworkDisabled=$false;PaaSOnlyEntra=$false;DeploymentFails=$false
            FirewallRules=[Collections.Generic.List[object]]::new()
            NetworkLookups=0;NetworkDelayed=$false;StatusFailures=0;CompletionFailures=0
            ArtifactListFailures=0
            StatusFailure='HTTP 502: Server Error';StatusReadAttempts=0
            CancelCalls=0;RunCancelled=$false
            SqlConfig=$null;BadRetryEvidence=$false;BadComparisonEvidence=$false;ComparisonTrialFails=$false
            DispatchedWorkflow='';MacOSSourceConclusion='success';MacOSSourceCommit=('a'*40)
            BadMacOSEgress=$false
            MacOSEgressIPs=@('203.0.113.4');MacOSEgressMismatch=$false;BadMacOSProbeTls=$false
            BadControlEvidence=$false;ControlWorkerFails=$false
            ConnectionPolicy='Proxy';BadConnectionPolicy=$false
            BadProvisionedSku=$false;SkuStatus='Available';ProvisionedSkuName='GP_Gen5_2'
            NetworkDownloadAttempts=0;NetworkDownloadFailures=0
            NetworkDownloadError='HTTP 404: Not Found (https://api.github.com/repos/microsoft/sqlsimtools/actions/artifacts/456/zip)'
        }
        $script:state = $global:SqlsimArmAzureState
        $script:parameters = @{OutputDirectory=(Join-Path $TestDrive ([guid]::NewGuid().ToString('N')))}
        Mock Write-Host {}
        Mock Start-Sleep {}
    }
    It 'defaults to a read-only plan' {
        & $script:controller @script:parameters
        @($state.Calls | Where-Object { $_ -contains 'create' -or $_ -contains 'delete' }).Count | Should -Be 0
        Test-Path -LiteralPath $parameters.OutputDirectory | Should -BeFalse
    }
    It 'dispatches exact-source macOS Homebrew live suites and deletes their fixture and secret' {
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth `
            -RunnerPlatform MacOSArm64 -MacOSBuildRun 456 -ConnectionPolicy Redirect
        $state.DispatchedWorkflow | Should -Be 'homebrew-macos-preview.yml'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
        $state.FirewallRules.Count | Should -Be 1
        $receipt = Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter ephemeral-target.json |
            Get-Content -Raw | ConvertFrom-Json
        $receipt.runner_platform | Should -Be 'MacOSArm64'
        $receipt.macos_build_run | Should -Be '456'
        $receipt.status | Should -Be 'passed'
        $receipt.teardown | Should -Be 'verified_deleted'
    }
    It 'refuses a failed macOS source run before provisioning' {
        $state.MacOSSourceConclusion='failure'
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth `
            -RunnerPlatform MacOSArm64 -MacOSBuildRun 456 } | Should -Throw '*exact requested source commit*'
        @($state.Calls | Where-Object { $_ -contains 'create' }).Count | Should -Be 0
    }
    It 'refuses HTTPS-only macOS address evidence and deletes the fixture' {
        $state.BadMacOSEgress=$true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth `
            -RunnerPlatform MacOSArm64 -MacOSBuildRun 456 } | Should -Throw '*SQL-observed egress*'
        $state.FirewallRules.Count | Should -Be 0
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'opens separate exact rules for each SQL-observed macOS egress IP' {
        $state.MacOSEgressIPs=@('203.0.113.4','203.0.113.8')
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth `
            -RunnerPlatform MacOSArm64 -MacOSBuildRun 456
        $state.FirewallRules.Count | Should -Be 2
        @($state.FirewallRules | Where-Object { $_.startIpAddress -ne $_.endIpAddress }).Count | Should -Be 0
        ($state.FirewallRules.startIpAddress -join ',') | Should -Be '203.0.113.4,203.0.113.8'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'does not trust macOS metadata without matching raw SQL rejection evidence' {
        $state.MacOSEgressMismatch=$true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth `
            -RunnerPlatform MacOSArm64 -MacOSBuildRun 456 } | Should -Throw '*does not match the retained SQL*'
        $state.FirewallRules.Count | Should -Be 0
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'does not trust mandatory-TLS metadata when the retained macOS probe used optional encryption' {
        $state.BadMacOSProbeTls=$true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth `
            -RunnerPlatform MacOSArm64 -MacOSBuildRun 456 } | Should -Throw '*mandatory TLS*'
        $state.FirewallRules.Count | Should -Be 0
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'refuses a query-path report that drops the previously evidenced gateway IP' {
        $state.MacOSEgressIPs=@('203.0.113.8')
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth `
            -RunnerPlatform MacOSArm64 -MacOSBuildRun 456 } | Should -Throw '*omitted previously evidenced gateway*'
        $state.FirewallRules.Count | Should -Be 1
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'refuses a mismatched macOS source commit before provisioning' {
        $state.MacOSSourceCommit='b'*40
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth `
            -RunnerPlatform MacOSArm64 -MacOSBuildRun 456 } | Should -Throw '*exact requested source commit*'
        @($state.Calls | Where-Object { $_ -contains 'create' }).Count | Should -Be 0
    }
    It 'rejects macOS mode without the supported explicit fixture and source run' {
        { & $script:controller @script:parameters -RunnerPlatform MacOSArm64 } |
            Should -Throw '*requires AzureSqlSqlAuth*'
        $state.Calls.Count | Should -Be 0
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
    It 'uses a fresh Azure SQL SQL-auth target with secure parameter transport and one exact runner rule' {
        $state.OidcUnavailable = $true
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth
        $creation=@($state.Calls | Where-Object { $_[0] -eq 'sql' -and $_[1] -eq 'db' -and $_[2] -eq 'create' })[0]
        $creation[[array]::IndexOf($creation,'--compute-model')+1] | Should -Be 'Serverless'
        $creation | Should -Contain '--min-capacity'
        $creation | Should -Contain '--auto-pause-delay'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
        $state.FirewallRules.Count | Should -Be 1
        $state.FirewallRules[0].startIpAddress | Should -Be '203.0.113.4'
        $state.FirewallRules[0].endIpAddress | Should -Be '203.0.113.4'
        @($state.Calls | Where-Object { $_[0] -in 'identity','network','vm','role' -or $_ -contains '--admin-password' }).Count | Should -Be 0
        @(Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter sql-parameters.json).Count | Should -Be 0
    }
    It 'forwards explicit native connection retry settings and verifies runner evidence' {
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -RetryCount 3 -RetryDelay 5
        $state.SqlConfig.retry_count | Should -Be 3
        $state.SqlConfig.retry_delay | Should -Be 5
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'uses and verifies provisioned compute returned as <SkuName> without serverless settings' -TestCases @(
        @{SkuName='GP_Gen5'},@{SkuName='GP_Gen5_2'}
    ) {
        param($SkuName)
        $state.SkuStatus='Default'
        $state.ProvisionedSkuName=$SkuName
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -CompareArchitectures -ComputeModel Provisioned
        $creation=@($state.Calls | Where-Object { $_[0] -eq 'sql' -and $_[1] -eq 'db' -and $_[2] -eq 'create' })[0]
        $creation[[array]::IndexOf($creation,'--compute-model')+1] | Should -Be 'Provisioned'
        $creation | Should -Not -Contain '--min-capacity'
        $creation | Should -Not -Contain '--auto-pause-delay'
        $receipt=Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter ephemeral-target.json |
            Get-Content -Raw | ConvertFrom-Json
        $receipt.compute_model | Should -Be 'Provisioned'
        $receipt.database_sku.name | Should -Be $SkuName
        $receipt.database_sku.capacity | Should -Be 2
        $receipt.teardown | Should -Be 'verified_deleted'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'rejects a disabled provisioned SKU before creating resources' {
        $state.SkuStatus='Disabled'
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -ComputeModel Provisioned } |
            Should -Throw '*GP_Gen5_2 SQL SKU is not available*'
        @($state.Calls | Where-Object { $_ -contains 'create' }).Count | Should -Be 0
        $state.SecretName | Should -Be ''
    }
    It 'rejects a provisioned fixture returning a serverless SKU and deletes it before publishing credentials' {
        $state.BadProvisionedSku=$true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -ComputeModel Provisioned } |
            Should -Throw '*provisioned 2-vCore SKU*'
        $state.GroupExists | Should -BeFalse
        $state.SecretName | Should -Be ''
        @(Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter sql-parameters.json).Count | Should -Be 0
    }
    It 'runs a same-target native comparison with two exact IP rules, metrics and complete teardown' {
        $state.ComparisonTrialFails=$true
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -CompareArchitectures -RetryCount 3 -RetryDelay 5
        $state.SqlConfig.compare_architectures | Should -BeTrue
        $state.FirewallRules.Count | Should -Be 2
        $state.FirewallRules[0].startIpAddress | Should -Be '203.0.113.4'
        $state.FirewallRules[1].startIpAddress | Should -Be '203.0.113.6'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
        $receipt = Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter ephemeral-target.json |
            Get-Content -Raw | ConvertFrom-Json
        $receipt.status | Should -Be 'diagnostics_completed'
        $receipt.teardown | Should -Be 'verified_deleted'
        $receipt.diagnostic_failed_trials.Count | Should -Be 2
        $receipt.diagnostic_failed_trials[0].failed_trials | Should -Be 1
        @(Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter azure-sql-metrics.json).Count | Should -Be 1
        @(Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter sql-parameters.json).Count | Should -Be 0
    }
    It 'rejects duplicate comparison trials and still deletes both runner credentials and the target' {
        $state.BadComparisonEvidence=$true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -CompareArchitectures -RetryCount 3 } |
            Should -Throw '*mismatched native diagnostic evidence*'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'retains failed independent control workers as completed diagnostics, not a passing live gate' {
        $state.ControlWorkerFails=$true
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -CompareArchitectures
        $receipt=Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter ephemeral-target.json |
            Get-Content -Raw | ConvertFrom-Json
        $receipt.status | Should -Be 'diagnostics_completed'
        $receipt.diagnostic_failed_trials[0].control_failed_workers | Should -Be 1
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'verifies and forwards opt-in Redirect routing without broadening ingress' {
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -CompareArchitectures -ConnectionPolicy Redirect
        $state.SqlConfig.connection_policy | Should -Be 'Redirect'
        $state.FirewallRules.Count | Should -Be 2
        @($state.FirewallRules | Where-Object { $_.startIpAddress -eq '0.0.0.0' }).Count | Should -Be 0
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'fails closed and cleans up if Azure does not retain Redirect routing' {
        $state.BadConnectionPolicy=$true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -CompareArchitectures -ConnectionPolicy Redirect } |
            Should -Throw '*did not retain the requested connection policy*'
        $state.SecretExists | Should -BeFalse
        $state.GroupExists | Should -BeFalse
    }
    It 'rejects incomplete independent controls and still deletes the target and credentials' {
        $state.BadControlEvidence=$true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -CompareArchitectures } |
            Should -Throw '*mismatched native diagnostic evidence*'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'rejects comparison against an unsupported target before provisioning' {
        { & $script:controller @script:parameters -Action Run -CompareArchitectures } |
            Should -Throw '*dedicated AzureSqlSqlAuth*'
        $state.Calls.Count | Should -Be 0
    }
    It 'refuses packet capture outside a disposable hosted runner without retaining the secret' {
        $diagnostics = Join-Path $PSScriptRoot '..\test-sqlsim-connection-diagnostics.ps1'
        $output = Join-Path $TestDrive 'invalid-diagnostic-host'
        $previous = $env:RUNNER_ENVIRONMENT
        try {
            $env:RUNNER_ENVIRONMENT = 'self-hosted'
            { & $diagnostics -Architecture x64 -OutputDirectory $output -Server "sqlsim-arm64-$('a'*32).database.windows.net" `
                -Database validation -Username sqlsim -Password 'test-only-secret' } |
                Should -Throw '*disposable GitHub-hosted*'
            $saved = Get-Content -LiteralPath (Join-Path $output 'connection-diagnostics.json') -Raw
            $saved | Should -Not -Match 'test-only-secret'
            ($saved | ConvertFrom-Json).trace_status | Should -Be 'pending'
        } finally { $env:RUNNER_ENVIRONMENT = $previous }
    }
    It 'rejects passing evidence that did not apply the requested retry settings and deletes the fixture' {
        $state.BadRetryEvidence=$true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -RetryCount 3 -RetryDelay 5 } |
            Should -Throw '*did not confirm*retry settings*'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'retries a transient status lookup before runner network evidence without cancelling the run' {
        $state.NetworkDelayed=$true
        $state.StatusFailures=1
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth
        $state.StatusReadAttempts | Should -Be 2
        $state.CancelCalls | Should -Be 0
        $state.FirewallRules.Count | Should -Be 1
    }
    It 'recovers a newly dispatched run artifact-list 404 without cancelling the suite' {
        $state.ArtifactListFailures=1
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth -ConnectionPolicy Redirect
        $state.NetworkLookups | Should -Be 2
        $state.CancelCalls | Should -Be 0
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'bounds persistent dispatched-run artifact-list 404s and cleans up' {
        $state.ArtifactListFailures=4
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth } |
            Should -Throw '*GitHub read failed*'
        $state.NetworkLookups | Should -Be 3
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'retries a just-listed artifact archive 404 without rerunning SQL tests' {
        $state.NetworkDownloadFailures=2
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth
        $state.NetworkDownloadAttempts | Should -Be 3
        $state.CancelCalls | Should -Be 0
        $state.FirewallRules.Count | Should -Be 1
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'bounds repeated just-listed artifact 404s and tears down the owned fixture' {
        $state.NetworkDownloadFailures=3
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth } |
            Should -Throw '*GitHub read failed*HTTP 404*'
        $state.NetworkDownloadAttempts | Should -Be 3
        $state.FirewallRules.Count | Should -Be 0
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'does not retry permission errors when downloading a listed artifact' {
        $state.NetworkDownloadFailures=3
        $state.NetworkDownloadError='HTTP 403: Forbidden'
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth } |
            Should -Throw '*GitHub read failed*HTTP 403*'
        $state.NetworkDownloadAttempts | Should -Be 1
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'uses the actual workflow conclusion after a transient completion lookup' {
        $state.CompletionFailures=1
        & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth
        $receipt = Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter ephemeral-target.json |
            Get-Content -Raw | ConvertFrom-Json
        $receipt.status | Should -Be 'passed'
        $state.SecretExists | Should -BeFalse
    }
    It 'does not retry a permanent permission failure or open ingress' {
        $state.NetworkDelayed=$true
        $state.StatusFailures=1
        $state.StatusFailure='HTTP 403: Forbidden'
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth } | Should -Throw '*GitHub read failed*403*'
        $state.StatusReadAttempts | Should -Be 2
        $state.FirewallRules.Count | Should -Be 0
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'bounds repeated status failures and still removes credentials when workflow inspection is unavailable' {
        $state.NetworkDelayed=$true
        $state.StatusFailures=6
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth } | Should -Throw '*GitHub read failed*'
        $state.StatusReadAttempts | Should -Be 6
        $state.FirewallRules.Count | Should -Be 0
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
        @(Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter sql-parameters.json).Count | Should -Be 0
    }
    It 'rejects policy-imposed private-only Azure SQL access without enabling it or retaining credentials' {
        $state.PaaSNetworkDisabled = $true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth } | Should -Throw '*No policy override*'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
        $state.FirewallRules.Count | Should -Be 0
    }
    It 'rejects policy-imposed Entra-only Azure SQL without disabling the policy' {
        $state.PaaSOnlyEntra = $true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth } | Should -Throw '*Entra-only*'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
        @($state.Calls | Where-Object { $_ -contains 'disable' }).Count | Should -Be 0
    }
    It 'rejects unexpected broad Azure SQL firewall rules rather than changing them' {
        $state.FirewallRules.Add(@{name='unexpected';startIpAddress='0.0.0.0';endIpAddress='0.0.0.0'})
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth } | Should -Throw '*pre-existing Azure SQL firewall rules*'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'cleans secure parameter files and the group when Azure SQL deployment fails' {
        $state.DeploymentFails = $true
        { & $script:controller @script:parameters -Action Run -Target AzureSqlSqlAuth } | Should -Throw '*Azure CLI failed*'
        $state.GroupExists | Should -BeFalse
        @(Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter sql-parameters.json).Count | Should -Be 0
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
        $log = @(Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter runner.log)
        $log.Count | Should -Be 1
        Get-Content -LiteralPath $log[0].FullName -Raw | Should -Match 'sanitized runner log'
    }
    It 'surfaces teardown failure explicitly' {
        $state.DeleteFails = $true
        { & $script:controller @script:parameters -Action Run } | Should -Throw '*Azure CLI failed*'
        $state.GroupExists | Should -BeTrue
    }
    It 'runs a separate SQL VM without OIDC and deletes its secret and local credential files' {
        $state.OidcUnavailable = $true
        & $script:controller @script:parameters -Action Run -Target SqlServerVm
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
        @($state.Calls | Where-Object { $_[0] -in 'identity','sql','role' }).Count | Should -Be 0
        $rule = @($state.Calls | Where-Object { $_[0] -eq 'network' -and $_ -contains 'rule' })[0]
        $rule[[array]::IndexOf($rule,'--source-address-prefixes')+1] | Should -Be '203.0.113.4/32'
        $rule[[array]::IndexOf($rule,'--destination-port-ranges')+1] | Should -Be '1433'
        $rule[[array]::IndexOf($rule,'--priority')+1] | Should -Be '1000'
        @(Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse |
            Where-Object { $_.Name -in 'vm-init.sh','vm-key','vm-key.pub' }).Count | Should -Be 0
    }
    It 'includes a generated NSG attached only to the owned fixture subnet in teardown' {
        $state.PolicyNsgAfterWatch = $true
        & $script:controller @script:parameters -Action Run -Target SqlServerVm
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'does not alter an existing subnet security group to make public SQL reachable' {
        $state.PolicyNsg = $true
        { & $script:controller @script:parameters -Action Run -Target SqlServerVm } | Should -Throw '*subnet security group requires an approved*'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
    }
    It 'refuses deletion of an NSG attached to an unrelated subnet' {
        $state.PolicyNsg = $true
        $state.SharedPolicyNsg = $true
        { & $script:controller @script:parameters -Action Run -Target SqlServerVm } | Should -Throw '*Unrelated resource*'
        $state.GroupExists | Should -BeTrue
    }
    It 'fails closed on managed SQL deny policy before publishing credentials or creating an allow rule' {
        $state.PolicyNsg = $true
        $state.DenySql = $true
        { & $script:controller @script:parameters -Action Run -Target SqlServerVm } | Should -Throw '*network policy denies SQL ingress*'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
        @($state.Calls | Where-Object { $_ -contains 'rule' }).Count | Should -Be 0
    }
    It 'deletes the VM even when GitHub secret deletion fails and permits recovery' {
        $state.SecretDeleteFails = $true
        { & $script:controller @script:parameters -Action Run -Target SqlServerVm } | Should -Throw '*SQL secret deletion failed*'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeTrue
        $state.SecretDeleteFails = $false
        $receiptPath = (Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse -Filter ephemeral-target.json).FullName
        & $script:controller -Action Cleanup -ReceiptPath $receiptPath
        $state.SecretExists | Should -BeFalse
    }
    It 'refuses mismatched network evidence and tears down without opening SQL ingress' {
        $state.BadNetwork = $true
        { & $script:controller @script:parameters -Action Run -Target SqlServerVm } | Should -Throw '*network evidence does not match*'
        $state.GroupExists | Should -BeFalse
        $state.SecretExists | Should -BeFalse
        @($state.Calls | Where-Object { $_ -contains 'rule' }).Count | Should -Be 0
    }
    It 'removes private bootstrap files and the group when VM provisioning fails' {
        $state.ProvisionFails = $true
        { & $script:controller @script:parameters -Action Run -Target SqlServerVm } | Should -Throw '*Azure CLI failed*'
        $state.GroupExists | Should -BeFalse
        @(Get-ChildItem -LiteralPath $parameters.OutputDirectory -Recurse |
            Where-Object { $_.Name -in 'vm-init.sh','vm-key','vm-key.pub' }).Count | Should -Be 0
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

Describe 'Python smoke target routing' {
    BeforeAll {
        $smoke = Join-Path $PSScriptRoot '..\..\sqlpysim\smoke-test.ps1'
        $script:smokeAst = [Management.Automation.Language.Parser]::ParseFile($smoke,[ref]$null,[ref]$null)
        function Test-SqlPySim {
            param($TestName,$Arguments,$ExpectedOutput)
            [pscustomobject]@{name=$TestName;arguments=$Arguments}
        }
    }
    It 'uses configured target and secret-stdin authentication for explicit and certificate probes' {
        $Server='dedicated.database.windows.net'
        $Database='validation'
        $authArgs=@('-U','sqlsim','-P','-')
        foreach ($name in 'Explicit -S localhost -d tempdb','Trust server certificate (-C)') {
            $statement=@($script:smokeAst.EndBlock.Statements | Where-Object {
                $_.Extent.Text.StartsWith("Test-SqlPySim -TestName `"$name`"")
            })
            $statement.Count | Should -Be 1
            $call=. ([scriptblock]::Create($statement[0].Extent.Text))
            $call.arguments | Should -Contain $Server
            $call.arguments | Should -Contain $Database
            $call.arguments | Should -Contain '-P'
            $call.arguments | Should -Not -Contain 'localhost'
            $call.arguments | Should -Not -Contain '-E'
        }
    }
    It 'never constructs a raw connection string containing SQL credentials' {
        $UseToken=$null
        $Username='sqlsim'
        $Password='test-only-password'
        $script:testsSkipped=0
        Mock Write-Host {}
        $statement=@($script:smokeAst.EndBlock.Statements | Where-Object {
            $_.Extent.Text.StartsWith('if (-not $UseToken -and -not $Username)')
        })
        $statement.Count | Should -Be 1
        $calls=. ([scriptblock]::Create($statement[0].Extent.Text))
        $calls | Should -BeNullOrEmpty
        $script:testsSkipped | Should -Be 1
    }
    It 'does not probe the local default instance during a remote full-suite run' {
        $full = Join-Path $PSScriptRoot '..\..\sqlpysim\full-test-suite.ps1'
        $ast=[Management.Automation.Language.Parser]::ParseFile($full,[ref]$null,[ref]$null)
        $statement=@($ast.EndBlock.Statements | Where-Object {
            $_.Extent.Text.StartsWith('if ($ServerName -in')
        })
        $statement.Count | Should -Be 1
        $ServerName='dedicated.database.windows.net'
        $AuthMethod='SQL Authentication'
        $script:testsSkipped=0
        Mock Write-Host {}
        function Test-Command { throw 'A remote full-suite run attempted the local default instance.' }
        . ([scriptblock]::Create($statement[0].Extent.Text))
        $script:testsSkipped | Should -Be 1
    }
}

Describe 'Full-suite runtime cancellation budgets' {
    BeforeAll {
        function Invoke-Sqlsim {
            $script:runtimeObservedLimit = [int]$args[([array]::IndexOf($args, '-maxruntime') + 1)]
            $result = @{
                success = $true
                stop_reason = 'maxruntime'
                cancelled_executions = $script:runtimeCancelled
                configuration = @{ max_runtime_seconds = $script:runtimeObservedLimit }
                metrics = @{ total_runtime_seconds = $script:runtimeObservedLimit + $script:runtimeCleanup }
            }
            $result | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $script:testDir 'maxruntime-results.json')
            $global:LASTEXITCODE = 0
            @{type='started';max_runtime_seconds=$script:runtimeObservedLimit} | ConvertTo-Json -Compress
            @{type='completed';stop_reason='maxruntime';cancelled_executions=$script:runtimeCancelled} | ConvertTo-Json -Compress
        }
        function Invoke-SqlPySim {
            $script:runtimeObservedLimit = [int]$args[([array]::IndexOf($args, '-maxruntime') + 1)]
            $global:LASTEXITCODE = 0
            @{
                success = $true
                stop_reason = 'maxruntime'
                cancelled_executions = $script:runtimeCancelled
                metrics = @{ total_runtime_seconds = $script:runtimeObservedLimit + $script:runtimeCleanup }
            } | ConvertTo-Json -Depth 3
        }
        function Invoke-RuntimeCase {
            param([string]$Tool, [bool]$Azure)
            $IsAzure = $Azure
            $script:testDir = $TestDrive
            $path = Join-Path $PSScriptRoot "..\..\$Tool\full-test-suite.ps1"
            $ast = [Management.Automation.Language.Parser]::ParseFile($path,[ref]$null,[ref]$null)
            $statement = @($ast.EndBlock.Statements | Where-Object {
                $_.Extent.Text.StartsWith('Test-Command -Name "Maximum Runtime Cancellation"')
            })
            if ($statement.Count -ne 1) { throw 'Expected one runtime cancellation test.' }
            function Test-Command {
                param($Name,$Description,[scriptblock]$Command,$ExpectedOutput)
                & $Command
            }
            . ([scriptblock]::Create($statement[0].Extent.Text))
        }
    }
    BeforeEach {
        $script:runtimeCancelled = 2
        $script:runtimeCleanup = 0.25
    }
    It 'allows login headroom without changing the cleanup allowance for <Tool>, Azure=<Azure>' -TestCases @(
        @{Tool='sqlsim';Azure=$true;Limit=5}
        @{Tool='sqlsim';Azure=$false;Limit=1}
        @{Tool='sqlpysim';Azure=$true;Limit=5}
        @{Tool='sqlpysim';Azure=$false;Limit=1}
    ) {
        param($Tool,$Azure,$Limit)
        Invoke-RuntimeCase -Tool $Tool -Azure $Azure | Should -Be 'Maximum runtime verified'
        $script:runtimeObservedLimit | Should -Be $Limit
    }
    It 'still rejects a deadline reached before active work for <Tool>' -TestCases @(
        @{Tool='sqlsim'},@{Tool='sqlpysim'}
    ) {
        param($Tool)
        $script:runtimeCancelled = 0
        { Invoke-RuntimeCase -Tool $Tool -Azure $true } | Should -Throw '*did not cancel both queries*'
    }
    It 'still rejects four seconds of cleanup overrun for <Tool>' -TestCases @(
        @{Tool='sqlsim'},@{Tool='sqlpysim'}
    ) {
        param($Tool)
        $script:runtimeCleanup = 4
        { Invoke-RuntimeCase -Tool $Tool -Azure $true } | Should -Throw '*did not cancel both queries*'
    }
}

AfterAll {
    Remove-Item Function:\az,Function:\gh,Function:\ssh-keygen -ErrorAction SilentlyContinue
    Remove-Variable SqlsimArmAzureState -Scope Global -ErrorAction SilentlyContinue
}

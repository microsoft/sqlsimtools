BeforeAll {
    $script:controller = Join-Path $PSScriptRoot '..\azure-live-validation.ps1'
    function global:az {
        $a = @($args)
        $s = $global:SqlsimAzureTestState
        $s.Calls.Add($a)
        $global:LASTEXITCODE = 0
        $value = @{}
        switch ($a[0..1] -join ' ') {
            'account show' { $value = @{name='Test subscription'; id='11111111-1111-1111-1111-111111111111'} }
            'group exists' { $value = $s.GroupExists }
            'group show' { $value = @{location='eastus2'; tags=@{'sqlsimtools-purpose'=$s.Purpose}} }
            'group create' { $s.GroupExists = $true }
            'network nsg' { }
            'vm list' {
                $value = @()
                if ($s.VmExists) {
                    $value = @(@{name='sqlsimtools-validation'; powerState=$s.PowerState; publicIps='192.0.2.10'
                        hardwareProfile=@{vmSize='Standard_D16s_v5'}
                        tags=@{'sqlsimtools-purpose'=$s.Purpose}})
                }
            }
            'vm list-skus' {
                $value = @(@{name='Standard_D16s_v5'; resourceType='virtualMachines'; family='standardDSv5Family'
                    restrictions=@(); capabilities=@(@{name='vCPUs';value='16'},@{name='MemoryGB';value='64'},
                        @{name='CpuArchitectureType';value='x64'})})
            }
            'vm list-usage' {
                $value = @(@{name=@{value='cores'};currentValue=44;limit=$s.QuotaLimit},
                    @{name=@{value='standardDSv5Family'};currentValue=0;limit=100})
            }
            'vm image' { $value = @{architecture='x64';name='24.04.test'} }
            'vm identity' { }
            'vm show' { $value = @{identity=@{principalId='22222222-2222-2222-2222-222222222222'}} }
            'storage account' {
                if ($a[2] -eq 'list') { $value = @() }
                else {
                    $name = $a[[array]::IndexOf($a, '--name') + 1]
                    $value = @{name=$name; id="/subscriptions/test/resourceGroups/test/providers/Microsoft.Storage/storageAccounts/$name"
                        primaryEndpoints=@{blob="https://$name.blob.core.windows.net/"}}
                }
            }
            'storage container' { }
            'role assignment' {
                if ($a[2] -eq 'list') {
                    if ($a -contains '--scope' -and $a -contains '--all') { $global:LASTEXITCODE = 1 }
                    $value = @()
                }
                elseif ($s.RoleFails) { $global:LASTEXITCODE = 11 }
            }
            'vm run-command' {
                $s.RunCommandInvoked = $true
                $value = @{value=@(@{message="Validation exit: $($s.TestExit); artifact: /home/sqlsim/test.tar.gz"})}
            }
            'storage blob' {
                $file = $a[[array]::IndexOf($a, '--file') + 1]
                if ($file.EndsWith('result.json')) {
                    $names = @('sqlsim-smoke','sqlsim-full','sqlpysim-unit','sqlpysim-smoke','sqlpysim-full')
                    $suites = @($names | ForEach-Object { @{name=$_;exitCode=$(if ($_ -eq 'sqlsim-full') { $s.TestExit } else { 0 })} })
                    @{success=($s.TestExit -eq 0);exitCode=$s.TestExit;suites=$suites} |
                        ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $file
                } else { Set-Content -LiteralPath $file -Value 'test archive' }
            }
            'vm create' {
                $s.VmExists = $true
                $s.PowerState = 'VM running'
                if ($s.CreateFails) { $global:LASTEXITCODE = 7 }
            }
            'vm auto-shutdown' { if ($s.ShutdownFails) { $global:LASTEXITCODE = 8 } }
            'vm start' { $s.PowerState = 'VM running' }
            'vm deallocate' {
                if ($s.DeallocateFails) { $global:LASTEXITCODE = 9 }
                else { $s.PowerState = 'VM deallocated' }
            }
            default { throw "Unexpected Azure command: $($a -join ' ')" }
        }
        ConvertTo-Json -InputObject $value -Depth 10 -Compress
    }
    function global:ssh {
        $s = $global:SqlsimAzureTestState
        $s.Calls.Add(@('ssh') + @($args))
        if ($args[-1] -eq 'sudo -n true') {
            $global:LASTEXITCODE = if ($s.ProbeFailures -gt 0) { $s.ProbeFailures--; 255 } else { 0 }
        } else { $global:LASTEXITCODE = $s.TestExit }
    }
    function global:scp {
        $s = $global:SqlsimAzureTestState
        $s.Calls.Add(@('scp') + @($args))
        $global:LASTEXITCODE = 0
        if ($args[-1] -eq '.\results.tar.gz') {
            if ($s.DownloadFails) { $global:LASTEXITCODE = 10 }
            else { Set-Content -LiteralPath '.\results.tar.gz' -Value 'test archive' }
        }
    }
    function global:ssh-keygen { throw 'Fixture keys should already exist.' }
}

Describe 'On-demand Azure live validation lifecycle' {
    BeforeEach {
        $global:SqlsimAzureTestState = [pscustomobject]@{
            Calls=[Collections.Generic.List[object]]::new()
            GroupExists=$false; VmExists=$false; Purpose='sqlsimtools-live-validation'
            PowerState='VM deallocated'; QuotaLimit=100
            CreateFails=$false; ShutdownFails=$false; DeallocateFails=$false
            DownloadFails=$false; TestExit=0; ProbeFailures=0; RoleFails=$false; RunCommandInvoked=$false
        }
        $script:state = $global:SqlsimAzureTestState
        $script:key = Join-Path $TestDrive 'id_ed25519'
        Set-Content -LiteralPath $script:key -Value 'fixture private key, not usable'
        Set-Content -LiteralPath "$script:key.pub" -Value 'fixture public key, not usable'
        $script:parameters = @{
            SubscriptionId='11111111-1111-1111-1111-111111111111'
            SshKeyPath=$script:key
            OutputDirectory=(Join-Path $TestDrive ([guid]::NewGuid().ToString('N')))
        }
        Mock Write-Host {}
        Mock Start-Sleep {}
    }

    It 'defaults to a read-only subscription/quota/image preview' {
        & $script:controller @script:parameters
        @($script:state.Calls | Where-Object { $_[1] -in @('create','start','deallocate','auto-shutdown','nsg') }).Count | Should -Be 0
        Test-Path -LiteralPath $script:parameters.OutputDirectory | Should -BeFalse
    }

    It 'honors WhatIf without creating keys or resources' {
        & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32' -WhatIf
        @($script:state.Calls | Where-Object { $_[1] -in @('create','start','deallocate','auto-shutdown','nsg') }).Count | Should -Be 0
        Test-Path -LiteralPath $script:parameters.OutputDirectory | Should -BeFalse
    }

    It 'runs on a new VM, restricts ingress, downloads results, and verifies deallocation' {
        & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32'
        $allow = @($script:state.Calls | Where-Object { $_ -contains 'AllowAdminSSH' })[0]
        $allow | Should -Contain '192.0.2.1/32'
        $allow | Should -Contain '22'
        $create = @($script:state.Calls | Where-Object { $_[0] -eq 'vm' -and $_[1] -eq 'create' })[0]
        $create | Should -Contain 'NONE'
        @($script:state.Calls | Where-Object { $_ -contains 'DenyOtherInbound' }).Count | Should -Be 1
        @($script:state.Calls | Where-Object { $_[1] -eq 'auto-shutdown' }).Count | Should -Be 1
        $script:state.PowerState | Should -Be 'VM deallocated'
        @(Get-ChildItem -LiteralPath $script:parameters.OutputDirectory -Recurse -Filter results.tar.gz).Count | Should -Be 1
    }

    It 'preserves failed test status while downloading logs and deallocating' {
        $script:state.TestExit = 1
        { & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32' } |
            Should -Throw '*Validation exited 1*'
        $script:state.PowerState | Should -Be 'VM deallocated'
        $receipt = Get-ChildItem -LiteralPath $script:parameters.OutputDirectory -Recurse -Filter receipt.json
        (Get-Content -LiteralPath $receipt.FullName -Raw | ConvertFrom-Json).exitCode | Should -Be 1
        @(Get-ChildItem -LiteralPath $script:parameters.OutputDirectory -Recurse -Filter results.tar.gz).Count | Should -Be 1
    }

    It 'allows transient SSH startup failures without reprovisioning the VM' {
        $script:state.ProbeFailures = 2
        & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32'
        @($script:state.Calls | Where-Object { $_[0] -eq 'ssh' -and $_[-1] -eq 'sudo -n true' }).Count | Should -Be 3
        @($script:state.Calls | Where-Object { $_[0] -eq 'vm' -and $_[1] -eq 'create' }).Count | Should -Be 1
        $script:state.PowerState | Should -Be 'VM deallocated'
    }

    It 'deallocates a VM left behind by a partially failed create' {
        $script:state.CreateFails = $true
        { & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32' } |
            Should -Throw '*Azure CLI failed (7)*'
        $script:state.PowerState | Should -Be 'VM deallocated'
    }

    It 'does not start a reused VM if the auto-shutdown backstop cannot be set' {
        $script:state.GroupExists = $true
        $script:state.VmExists = $true
        $script:state.ShutdownFails = $true
        { & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32' } |
            Should -Throw '*Azure CLI failed (8)*'
        @($script:state.Calls | Where-Object { $_[1] -eq 'start' }).Count | Should -Be 0
        $script:state.PowerState | Should -Be 'VM deallocated'
    }

    It 'deallocates even if downloading results fails' {
        $script:state.DownloadFails = $true
        { & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32' } |
            Should -Throw '*scp failed with exit code 10*'
        $script:state.PowerState | Should -Be 'VM deallocated'
    }

    It 'surfaces an unverified deallocation rather than reporting success' {
        $script:state.DeallocateFails = $true
        { & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32' } |
            Should -Throw '*DEALLOCATION NOT VERIFIED*'
    }

    It 'reuses a deallocated owned VM without creating or resizing it' {
        $script:state.GroupExists = $true
        $script:state.VmExists = $true
        & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32'
        @($script:state.Calls | Where-Object { $_[0] -eq 'vm' -and $_[1] -eq 'create' }).Count | Should -Be 0
        @($script:state.Calls | Where-Object { $_[1] -eq 'start' }).Count | Should -Be 1
        $script:state.PowerState | Should -Be 'VM deallocated'
    }

    It 'refuses a running VM without deallocating or modifying it' {
        $script:state.GroupExists = $true
        $script:state.VmExists = $true
        $script:state.PowerState = 'VM running'
        { & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32' } |
            Should -Throw '*Refusing to interrupt another run*'
        @($script:state.Calls | Where-Object { $_[1] -in @('deallocate','start','nsg') }).Count | Should -Be 0
    }

    It 'refuses an unowned resource group even for explicit deallocation' {
        $script:state.GroupExists = $true
        $script:state.Purpose = 'another-workload'
        { & $script:controller @script:parameters -Action Deallocate } | Should -Throw '*unowned resource group*'
        @($script:state.Calls | Where-Object { $_[1] -eq 'deallocate' }).Count | Should -Be 0
    }

    It 'rejects broad ingress before provisioning' {
        { & $script:controller @script:parameters -Action Run -AdminSourceCidr '0.0.0.0/0' } |
            Should -Throw '*Broad ingress is not allowed*'
        @($script:state.Calls | Where-Object { $_[1] -in @('create','nsg') }).Count | Should -Be 0
    }

    It 'rejects insufficient quota before provisioning' {
        $script:state.QuotaLimit = 50
        { & $script:controller @script:parameters -Action Run -AdminSourceCidr '192.0.2.1/32' } |
            Should -Throw '*Insufficient cores quota*'
        @($script:state.Calls | Where-Object { $_[1] -in @('create','nsg') }).Count | Should -Be 0
    }

    It 'runs through Azure management without SSH or public ingress' {
        & $script:controller @script:parameters -Action Run -Transport RunCommand
        @($script:state.Calls | Where-Object { $_[0] -in @('ssh','scp') }).Count | Should -Be 0
        @($script:state.Calls | Where-Object { $_ -contains 'AllowAdminSSH' }).Count | Should -Be 0
        $script:state.RunCommandInvoked | Should -BeTrue
        $script:state.PowerState | Should -Be 'VM deallocated'
    }

    It 'does not confuse Run Command API success with failed tests' {
        $script:state.TestExit = 1
        { & $script:controller @script:parameters -Action Run -Transport RunCommand } |
            Should -Throw '*Validation exited 1*'
        $script:state.PowerState | Should -Be 'VM deallocated'
    }

    It 'deallocates when managed-identity artifact authorization cannot be configured' {
        $script:state.RoleFails = $true
        { & $script:controller @script:parameters -Action Run -Transport RunCommand } |
            Should -Throw '*Azure CLI failed (11)*'
        $script:state.RunCommandInvoked | Should -BeFalse
        $script:state.PowerState | Should -Be 'VM deallocated'
    }
}

AfterAll {
    Remove-Item Function:\az, Function:\ssh, Function:\scp, Function:\ssh-keygen
    Remove-Variable SqlsimAzureTestState -Scope Global
}

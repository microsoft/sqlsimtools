BeforeAll {
    $script:resolver = Join-Path $PSScriptRoot '..\get-azure-sql-egress-ip.ps1'
    $script:serverName = 'sqlsim-arm64-' + ('a' * 32)
    $script:server = "$script:serverName.database.windows.net"
    function New-FirewallProbe([string[]]$Addresses, [string]$Name = $script:serverName) {
        @{success=$false;metrics=@{errors=@{list=@(foreach ($address in $Addresses) {
            @{type='sql_error';message="Connection failed: 42000: [Microsoft][ODBC Driver 18 for SQL Server][SQL Server]Cannot open server '$Name' requested by the login. Client with IP address '$address' is not allowed to access the server."}
        })}}}
    }
}

Describe 'Azure SQL observed runner egress' {
    It 'extracts the one SQL-observed IP shared by all failed connections' {
        & $resolver -Server $server -Probe (New-FirewallProbe @('203.0.113.8','203.0.113.8')) |
            Should -Be '203.0.113.8'
    }
    It 'rejects a rejection for another server' {
        { & $resolver -Server $server -Probe (New-FirewallProbe @('203.0.113.8') 'other-server') } |
            Should -Throw '*expected dedicated-server*'
    }
    It 'refuses a range when SQL reports different client addresses' {
        { & $resolver -Server $server -Probe (New-FirewallProbe @('203.0.113.8','203.0.113.9')) } |
            Should -Throw '*exactly one observed IPv4*'
    }
    It 'rejects unsafe or noncanonical address <Address>' -ForEach @(
        @{Address='0.0.0.0'}, @{Address='127.0.0.1'}, @{Address='255.255.255.255'},
        @{Address='::1'}, @{Address='203.0.113.999'}, @{Address='203.0.113.008'}
    ) {
        { & $resolver -Server $server -Probe (New-FirewallProbe @($Address)) } |
            Should -Throw '*invalid or unsafe IPv4*'
    }
    It 'does not infer an address from a TLS or login failure' {
        $probe=New-FirewallProbe @('203.0.113.8')
        $probe.metrics.errors.list[0].message='TLS certificate validation failed'
        { & $resolver -Server $server -Probe $probe } | Should -Throw '*expected dedicated-server*'
    }
    It 'does not accept a success-shaped response as firewall evidence' {
        $probe=New-FirewallProbe @('203.0.113.8')
        $probe.success=$true
        { & $resolver -Server $server -Probe $probe } | Should -Throw '*explicit Azure SQL firewall rejection*'
    }
}

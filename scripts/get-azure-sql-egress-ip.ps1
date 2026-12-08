param(
    [Parameter(Mandatory)][object[]]$Probe,
    [Parameter(Mandatory)]
    [ValidatePattern('^sqlsim-arm64-[a-f0-9]{32}\.database\.windows\.net$')]
    [string]$Server
)

$ErrorActionPreference = 'Stop'
$serverName = $Server.Split('.')[0]
$addresses = foreach ($result in $Probe) {
    if ($result.success -isnot [bool] -or $result.success -or -not $result.metrics.errors.list) {
        throw 'SQL egress discovery requires an explicit Azure SQL firewall rejection.'
    }
    if ($result.configuration.server -cne $Server -or $result.configuration.encryption -ne 'Mandatory') {
        throw 'SQL egress discovery requires mandatory TLS and the expected dedicated server.'
    }
    foreach ($errorRecord in $result.metrics.errors.list) {
        $match = [regex]::Match([string]$errorRecord.message,
            "Cannot open server '([^']+)' requested by the login\. Client with IP address '([^']+)' is not allowed to access the server\.")
        if ($errorRecord.type -ne 'sql_error' -or -not $match.Success -or $match.Groups[1].Value -cne $serverName) {
            throw 'SQL egress discovery did not return the expected dedicated-server firewall rejection.'
        }
        $text = $match.Groups[2].Value
        $ip = $null
        if (-not [Net.IPAddress]::TryParse($text, [ref]$ip) -or
            $ip.AddressFamily -ne [Net.Sockets.AddressFamily]::InterNetwork -or
            $ip.ToString() -cne $text -or [Net.IPAddress]::IsLoopback($ip) -or
            $text -in '0.0.0.0','255.255.255.255') {
            throw 'SQL egress discovery returned an invalid or unsafe IPv4.'
        }
        $text
    }
}
$unique = @($addresses | Sort-Object -Unique)
if ($unique.Count -lt 1 -or $unique.Count -gt 4) {
    throw 'SQL egress discovery permits one to four individually observed IPv4 addresses, never an address range.'
}
$unique

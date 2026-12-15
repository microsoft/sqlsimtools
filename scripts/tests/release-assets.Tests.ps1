BeforeAll {
    $script:stage = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'release\stage-release-assets.ps1'
}

Describe 'Public release asset staging' {
    BeforeEach {
        $script:inputRoot = Join-Path $TestDrive ([guid]::NewGuid().ToString())
        $script:outputRoot = Join-Path $TestDrive ([guid]::NewGuid().ToString())
        New-Item -ItemType Directory $script:inputRoot | Out-Null
        $script:macos = @('sqlsimtools-1.1.0-macos-arm64.tar.gz',
            'sqlsimtools-1.1.0.arm64_sequoia.bottle.tar.gz', 'sqlsimtools.rb')
        $script:packages = @('sqlsim-1.1.0-win-x64.zip', 'sqlsim-1.1.0-win-arm64.zip',
            'sqlsim-1.1.0-linux-x64.tar.gz', 'sqlpysim-1.1.0-src.zip', 'sqlsimtools-1.1.0-win-x64.zip',
            'sqlsimstudio-1.1.0-linux-x64.tar.gz', 'sqlsimstudio-1.1.0-win-arm64.zip') + $script:macos
        foreach ($name in $script:packages) {
            Set-Content -LiteralPath (Join-Path $script:inputRoot $name) -Value "fixture $name"
        }
        $manifest = foreach ($name in $script:macos) {
            '{0}  {1}' -f (Get-FileHash (Join-Path $script:inputRoot $name)).Hash.ToLowerInvariant(), $name
        }
        $manifest | Set-Content (Join-Path $script:inputRoot 'SHA256SUMS-macos.txt')
    }

    It 'stages exactly public packages and metadata, not internal preview artifacts' {
        Set-Content (Join-Path $script:inputRoot 'sqlsimstudio-linux-x64-private-preview-tester-kit.tar.gz') 'internal validation kit'
        & $script:stage -ArtifactDirectory $script:inputRoot -OutputDirectory $script:outputRoot -Version 1.1.0
        $actual = @(Get-ChildItem $script:outputRoot -File)
        $actual.Count | Should -Be 11
        @(Compare-Object ($script:packages + 'SHA256SUMS-macos.txt' | Sort-Object) ($actual.Name | Sort-Object)).Count |
            Should -Be 0
    }

    It 'requires each public Studio platform archive' -TestCases @(
        @{ Name = 'sqlsimstudio-1.1.0-linux-x64.tar.gz' },
        @{ Name = 'sqlsimstudio-1.1.0-win-arm64.zip' }
    ) {
        param($Name)
        Remove-Item -LiteralPath (Join-Path $script:inputRoot $Name)
        { & $script:stage -ArtifactDirectory $script:inputRoot -OutputDirectory $script:outputRoot -Version 1.1.0 } |
            Should -Throw "*missing*$Name*"
    }

    It 'fails before copying when a Homebrew asset is missing' {
        Remove-Item -LiteralPath (Join-Path $script:inputRoot 'sqlsimtools.rb')
        { & $script:stage -ArtifactDirectory $script:inputRoot -OutputDirectory $script:outputRoot -Version 1.1.0 } |
            Should -Throw '*missing*sqlsimtools.rb*'
        @(Get-ChildItem $script:outputRoot).Count | Should -Be 0
    }

    It 'rejects a corrupt Homebrew payload' {
        Add-Content (Join-Path $script:inputRoot $script:macos[0]) 'changed'
        { & $script:stage -ArtifactDirectory $script:inputRoot -OutputDirectory $script:outputRoot -Version 1.1.0 } |
            Should -Throw '*checksum mismatch*'
    }

    It 'rejects a checksum entry outside the release allowlist' {
        Add-Content (Join-Path $script:inputRoot 'SHA256SUMS-macos.txt') (('a' * 64) + '  ../other')
        { & $script:stage -ArtifactDirectory $script:inputRoot -OutputDirectory $script:outputRoot -Version 1.1.0 } |
            Should -Throw '*Invalid macOS checksum*'
    }

    It 'rejects ambiguous duplicate artifacts' {
        $nested = New-Item -ItemType Directory (Join-Path $script:inputRoot 'duplicate')
        Copy-Item (Join-Path $script:inputRoot 'sqlsimtools.rb') $nested
        { & $script:stage -ArtifactDirectory $script:inputRoot -OutputDirectory $script:outputRoot -Version 1.1.0 } |
            Should -Throw '*Duplicate release asset*'
    }
}

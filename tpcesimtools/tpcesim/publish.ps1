#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Publish tpcesim executable and documentation to release directory
.DESCRIPTION
    Copies the built tpcesim.exe, tpcesim.md, HTML documentation, and examples to the release folder
#>

param(
    [string]$ReleaseDir = (Join-Path $PSScriptRoot '..\artifacts\win-x64-private-preview\tpcesim')
)

$ErrorActionPreference = "Stop"

throw "Packaging is disabled pending redistribution permission review for the imported Microsoft TPC-E Benchmark Kit SQL. See tpcesimtools\README.md, Redistribution status. No files have been staged."

Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "TPCESIM PUBLISH SCRIPT" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$exePath = Join-Path $scriptDir "build\Release\tpcesim.exe"
$docPath = Join-Path $scriptDir "tpcesim.md"
$examplesPath = Join-Path $scriptDir "examples"

# Ensure pandoc is in PATH (it's installed but may not be in PATH)
$pandocPath = "C:\Users\$env:USERNAME\AppData\Local\Pandoc"
if (Test-Path $pandocPath) {
    $env:PATH += ";$pandocPath"
}

# Generate HTML documentation from markdown using pandoc
Write-Host "Generating HTML documentation..." -ForegroundColor Cyan
$htmlPath = Join-Path $scriptDir "tpcesim.html"

# Custom CSS for Microsoft-style documentation
$customCss = @"
body {
    font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, Oxygen, Ubuntu, Cantarell, sans-serif;
    line-height: 1.6;
    max-width: 980px;
    margin: 0 auto;
    padding: 40px 20px;
    color: #24292e;
}
header#title-block-header {
    display: none;
}
h1 { color: #0078d4; border-bottom: 3px solid #0078d4; padding-bottom: 10px; margin-top: 30px; }
h2 { color: #005a9e; border-bottom: 2px solid #e1e4e8; padding-bottom: 8px; margin-top: 28px; }
h3 { color: #106ebe; margin-top: 24px; }
h4 { color: #005a9e; margin-top: 20px; }
code {
    background-color: #f6f8fa;
    padding: 2px 6px;
    border-radius: 3px;
    font-family: 'Consolas', 'Monaco', 'Courier New', monospace;
    font-size: 0.9em;
}
pre {
    background-color: #f6f8fa;
    border: 1px solid #e1e4e8;
    border-radius: 6px;
    padding: 16px;
    overflow-x: auto;
}
pre code {
    background-color: transparent;
    padding: 0;
}
a { color: #0078d4; text-decoration: none; }
a:hover { text-decoration: underline; }
ul, ol {
    margin: 10px 0;
    padding-left: 30px;
}
li {
    margin: 6px 0;
    line-height: 1.5;
}
ul li {
    list-style-type: disc;
}
ul ul li {
    list-style-type: circle;
}
ul ul ul li {
    list-style-type: square;
}
blockquote {
    border-left: 4px solid #0078d4;
    padding-left: 16px;
    margin-left: 0;
    color: #57606a;
    font-style: italic;
}
table {
    border-collapse: collapse;
    width: 100%;
    margin: 20px 0;
}
th, td {
    border: 1px solid #e1e4e8;
    padding: 8px 12px;
    text-align: left;
}
th {
    background-color: #f6f8fa;
    font-weight: 600;
}
nav#TOC {
    background-color: #f6f8fa;
    border: 1px solid #e1e4e8;
    border-radius: 6px;
    padding: 20px;
    margin-bottom: 30px;
}
nav#TOC::before {
    content: "Table of Contents";
    display: block;
    font-weight: 600;
    font-size: 1.2em;
    margin-bottom: 15px;
    color: #0078d4;
}
nav#TOC > ul {
    list-style-type: none;
    padding-left: 0;
    margin: 0;
}
nav#TOC > ul > li {
    margin: 8px 0;
}
nav#TOC > ul > li > a {
    font-weight: 600;
}
nav#TOC ul ul {
    padding-left: 20px;
    margin-top: 5px;
}
nav#TOC li {
    margin: 4px 0;
}
nav#TOC a {
    color: #0078d4;
}
"@

$cssPath = Join-Path $scriptDir "temp-style.css"
$customCss | Out-File -Encoding UTF8 $cssPath

try {
    # Use pandoc to convert markdown to HTML with proper rendering
    # Run from scriptDir so relative paths (like assets/logo.svg) resolve correctly
    Push-Location $scriptDir
    & pandoc $docPath -o $htmlPath `
        --standalone `
        --from=gfm `
        --css=temp-style.css `
        --embed-resources `
        --metadata pagetitle="TPCESIM - TPC-E Workload Simulator"
    Pop-Location
    
    # Inject logo into HTML after the opening <body> tag
    $logoPath = Join-Path $scriptDir "assets\tpcesim-logo.svg"
    if (Test-Path $logoPath) {
        $svgContent = Get-Content $logoPath -Raw
        # Create logo header div with the SVG embedded (grey gradient box like sqlsim)
        $logoHtml = @"
<div style="text-align: center; margin: 20px 0 30px 0; padding: 20px; background: linear-gradient(135deg, #f8f9fa 0%, #e9ecef 100%); border-radius: 8px;">
$svgContent
</div>
"@
        $htmlContent = Get-Content $htmlPath -Raw
        # Insert logo after <body> tag
        $htmlContent = $htmlContent -replace '(<body[^>]*>)', "`$1`n$logoHtml"
        $htmlContent | Out-File -Encoding UTF8 $htmlPath
        Write-Host "  Logo embedded in HTML" -ForegroundColor Green
    }
    
    # Clean up temp CSS file
    Remove-Item $cssPath -ErrorAction SilentlyContinue
    Write-Host "✓ Generated: tpcesim.html" -ForegroundColor Green
}
catch {
    Write-Host "Warning: pandoc not found. HTML generation skipped." -ForegroundColor Yellow
    Write-Host "Install pandoc for HTML documentation: winget install --id JohnMacFarlane.Pandoc" -ForegroundColor Yellow
    $htmlPath = $null
    Remove-Item $cssPath -ErrorAction SilentlyContinue
}

# Verify source files exist
if (-not (Test-Path $exePath)) {
    Write-Host "ERROR: tpcesim.exe not found at $exePath" -ForegroundColor Red
    Write-Host "Run .\build.ps1 first to build the executable" -ForegroundColor Yellow
    exit 1
}

if (-not (Test-Path $docPath)) {
    Write-Host "ERROR: tpcesim.md not found at $docPath" -ForegroundColor Red
    exit 1
}

# Create release directory if it doesn't exist
if (-not (Test-Path $ReleaseDir)) {
    Write-Host "Creating release directory: $ReleaseDir" -ForegroundColor Yellow
    New-Item -ItemType Directory -Path $ReleaseDir -Force | Out-Null
}

# Copy files
Write-Host "Publishing to: $ReleaseDir" -ForegroundColor Cyan
Write-Host ""

try {
    Copy-Item -Path $exePath -Destination $ReleaseDir -Force
    Write-Host "✓ Copied: tpcesim.exe" -ForegroundColor Green
    
    Copy-Item -Path $docPath -Destination $ReleaseDir -Force
    Write-Host "✓ Copied: tpcesim.md" -ForegroundColor Green
    
    if ($htmlPath -and (Test-Path $htmlPath)) {
        Copy-Item -Path $htmlPath -Destination $ReleaseDir -Force
        Write-Host "✓ Copied: tpcesim.html" -ForegroundColor Green
    }
    
    # Copy examples folder if it exists
    if (Test-Path $examplesPath) {
        $targetExamples = Join-Path $ReleaseDir "examples"
        if (Test-Path $targetExamples) {
            Remove-Item -Path $targetExamples -Recurse -Force
        }
        Copy-Item -Path $examplesPath -Destination $targetExamples -Recurse -Force
        Write-Host "✓ Copied: examples folder" -ForegroundColor Green
    }
    
    Write-Host ""
    
    # Validate HTML if it was generated
    if ($htmlPath -and (Test-Path $htmlPath)) {
        Write-Host "Validating HTML..." -ForegroundColor Cyan
        $htmlContent = Get-Content $htmlPath -Raw
        $validationErrors = @()
        
        # Check 1: DOCTYPE declaration
        if (-not ($htmlContent -match '<!DOCTYPE html>')) {
            $validationErrors += "Missing <!DOCTYPE html> declaration"
        }
        
        # Check 2: Basic structure tags
        if (-not ($htmlContent -match '<html[^>]*>')) {
            $validationErrors += "Missing <html> tag"
        }
        if (-not ($htmlContent -match '</html>')) {
            $validationErrors += "Missing </html> closing tag"
        }
        if (-not ($htmlContent -match '<head[^>]*>')) {
            $validationErrors += "Missing <head> tag"
        }
        if (-not ($htmlContent -match '</head>')) {
            $validationErrors += "Missing </head> closing tag"
        }
        if (-not ($htmlContent -match '<body[^>]*>')) {
            $validationErrors += "Missing <body> tag"
        }
        if (-not ($htmlContent -match '</body>')) {
            $validationErrors += "Missing </body> closing tag"
        }
        if (-not ($htmlContent -match '<title[^>]*>')) {
            $validationErrors += "Missing <title> tag"
        }
        
        # Check 3: Character encoding
        if (-not ($htmlContent -match 'charset=.*utf-8')) {
            $validationErrors += "Missing UTF-8 charset declaration"
        }
        
        # Check 4: Unclosed common tags (basic check)
        $tagPairs = @(
            @{ open = '<table\b'; close = '</table>' },
            @{ open = '<tr\b'; close = '</tr>' },
            @{ open = '<td\b'; close = '</td>' },
            @{ open = '<th\b'; close = '</th>' },
            @{ open = '<ul\b'; close = '</ul>' },
            @{ open = '<ol\b'; close = '</ol>' },
            @{ open = '<li\b'; close = '</li>' },
            @{ open = '<div\b'; close = '</div>' },
            @{ open = '<pre\b'; close = '</pre>' },
            @{ open = '<code\b'; close = '</code>' }
        )
        
        foreach ($tagPair in $tagPairs) {
            $openPattern = $tagPair.open + '[^>]*>'
            $closePattern = [regex]::Escape($tagPair.close)
            $openCount = ([regex]::Matches($htmlContent, $openPattern)).Count
            $closeCount = ([regex]::Matches($htmlContent, $closePattern)).Count
            if ($openCount -ne $closeCount) {
                $tagName = $tagPair.open -replace '\\b', '' -replace '<', ''
                $validationErrors += "Tag mismatch: $openCount opening '<$tagName>' vs $closeCount closing '</$tagName>'"
            }
        }
        
        # Check 5: Empty href or src attributes
        if ($htmlContent -match 'href\s*=\s*["''][""'']') {
            $validationErrors += "Found empty href attribute(s)"
        }
        if ($htmlContent -match 'src\s*=\s*["''][""'']') {
            $validationErrors += "Found empty src attribute(s)"
        }
        
        # Check 6: Broken internal links (anchors)
        $anchorLinks = [regex]::Matches($htmlContent, 'href="#([^"]+)"')
        $anchorIds = [regex]::Matches($htmlContent, 'id="([^"]+)"')
        $definedIds = $anchorIds | ForEach-Object { $_.Groups[1].Value }
        
        foreach ($link in $anchorLinks) {
            $targetId = $link.Groups[1].Value
            if ($targetId -notin $definedIds) {
                $validationErrors += "Broken internal link: #$targetId (no matching id found)"
            }
        }
        
        # Check 7: File size sanity check
        $fileSize = (Get-Item $htmlPath).Length
        if ($fileSize -lt 1000) {
            $validationErrors += "HTML file suspiciously small ($fileSize bytes)"
        }
        
        # Check 8: Verify HTML matches tpcesim.md content
        Write-Host "  Comparing HTML to tpcesim.md..." -ForegroundColor Gray
        $mdContent = Get-Content $docPath -Raw
        
        # Extract all markdown headers (## and ### level) and verify core text appears in HTML
        $mdHeaders = [regex]::Matches($mdContent, '^#{2,3}\s+(.+)$', [System.Text.RegularExpressions.RegexOptions]::Multiline)
        $missingHeaders = @()
        
        foreach ($header in $mdHeaders) {
            $headerText = $header.Groups[1].Value.Trim()
            # Skip TOC entries (they have links)
            if ($headerText -match '^\[') { continue }
            # Extract key words from header (alphanumeric sequences of 4+ chars)
            $keyWords = [regex]::Matches($headerText, '[A-Za-z]{4,}') | ForEach-Object { $_.Value }
            # Check if at least 2 key words appear in HTML (handles line-wrapped headers)
            $foundCount = 0
            foreach ($word in $keyWords) {
                if ($htmlContent -match "\b$word\b") {
                    $foundCount++
                }
            }
            # If header has key words but less than half are found, flag it
            if ($keyWords.Count -ge 2 -and $foundCount -lt [Math]::Ceiling($keyWords.Count / 2)) {
                $missingHeaders += $headerText
            }
            elseif ($keyWords.Count -eq 1 -and $foundCount -eq 0) {
                $missingHeaders += $headerText
            }
        }
        
        if ($missingHeaders.Count -gt 0) {
            $validationErrors += "Missing headers from tpcesim.md in HTML:"
            foreach ($h in $missingHeaders) {
                $validationErrors += "  - $h"
            }
        }
        
        # Extract key parameter names from markdown tables and verify in HTML
        $paramMatches = [regex]::Matches($mdContent, '\|\s*`(-[A-Za-z]+)`')
        $missingParams = @()
        foreach ($param in $paramMatches) {
            $paramName = $param.Groups[1].Value
            if (-not ($htmlContent -match [regex]::Escape($paramName))) {
                $missingParams += $paramName
            }
        }
        
        if ($missingParams.Count -gt 0) {
            $validationErrors += "Missing parameters from tpcesim.md in HTML: $($missingParams -join ', ')"
        }
        
        # Verify key content phrases exist in both (spot check)
        $keyPhrases = @(
            'TPC-E Workload Simulator',
            'tpsE',
            'Transaction Type',
            'Scale Factor',
            'Entra',
            'JSON Output',
            'Trade-Order',
            'Customer-Position'
        )
        $missingPhrases = @()
        foreach ($phrase in $keyPhrases) {
            $inMd = $mdContent -match [regex]::Escape($phrase)
            $inHtml = $htmlContent -match [regex]::Escape($phrase)
            if ($inMd -and -not $inHtml) {
                $missingPhrases += $phrase
            }
        }
        
        if ($missingPhrases.Count -gt 0) {
            $validationErrors += "Key phrases in tpcesim.md missing from HTML: $($missingPhrases -join ', ')"
        }
        
        # Check HTML was generated from current markdown (timestamp comparison)
        $mdTimestamp = (Get-Item $docPath).LastWriteTime
        $htmlTimestamp = (Get-Item $htmlPath).LastWriteTime
        if ($htmlTimestamp -lt $mdTimestamp) {
            $validationErrors += "HTML is older than tpcesim.md (HTML: $htmlTimestamp, MD: $mdTimestamp) - regenerate HTML"
        }
        
        # Report validation results
        if ($validationErrors.Count -eq 0) {
            Write-Host "✓ HTML validation passed" -ForegroundColor Green
            Write-Host "✓ HTML content matches tpcesim.md" -ForegroundColor Green
        } else {
            Write-Host ""
            Write-Host "HTML VALIDATION WARNINGS:" -ForegroundColor Yellow
            foreach ($err in $validationErrors) {
                Write-Host "  ! $err" -ForegroundColor Yellow
            }
            Write-Host ""
            Write-Host "Consider reviewing tpcesim.html manually" -ForegroundColor Yellow
        }
    }
    
    Write-Host ""
    Write-Host "========================================" -ForegroundColor Green
    Write-Host "PUBLISH SUCCESSFUL!" -ForegroundColor Green
    Write-Host "========================================" -ForegroundColor Green
    Write-Host "Files published to: $ReleaseDir" -ForegroundColor Cyan
    Write-Host ""
}
catch {
    Write-Host ""
    Write-Host "ERROR: Failed to publish files" -ForegroundColor Red
    Write-Host $_.Exception.Message -ForegroundColor Red
    exit 1
}

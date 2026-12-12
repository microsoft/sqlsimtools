#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Publish tpcesimbuild executable, SQL scripts, and documentation to release directory

.DESCRIPTION
    Copies the built tpcesimbuild.exe, sql/ folder, tpcesimbuild.md, and HTML documentation to the release folder

.PARAMETER ReleaseDir
    Isolated staging directory (default: <suite>/artifacts/win-x64-private-preview/tpcesimbuild)
#>

param(
    [string]$ReleaseDir = (Join-Path $PSScriptRoot '..\artifacts\win-x64-private-preview\tpcesimbuild')
)

$ErrorActionPreference = "Stop"

throw "Packaging is disabled pending redistribution permission review for the imported Microsoft TPC-E Benchmark Kit SQL. See tpcesimtools\README.md, Redistribution status. No files have been staged."

Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "TPCESIMBUILD PUBLISH SCRIPT" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$exePath = Join-Path $scriptDir "build\Release\tpcesimbuild.exe"
$sqlPath = Join-Path $scriptDir "build\Release\sql"
$docPath = Join-Path $scriptDir "tpcesimbuild.md"
$examplesPath = Join-Path $scriptDir "examples"

# Ensure pandoc is in PATH (it's installed but may not be in PATH)
$pandocPath = "C:\Users\$env:USERNAME\AppData\Local\Pandoc"
if (Test-Path $pandocPath) {
    $env:PATH += ";$pandocPath"
}

# Generate HTML documentation from markdown using pandoc
Write-Host "Generating HTML documentation..." -ForegroundColor Cyan
$htmlPath = Join-Path $scriptDir "tpcesimbuild.html"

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
        --metadata pagetitle="TPCESIMBUILD - TPC-E Database Builder"
    Pop-Location
    
    # Inject logo into HTML after the opening <body> tag
    $logoPath = Join-Path $scriptDir "assets\tpcesimbuild-logo.svg"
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
    Write-Host "✓ Generated: tpcesimbuild.html" -ForegroundColor Green
}
catch {
    Write-Host "Warning: pandoc not found. HTML generation skipped." -ForegroundColor Yellow
    Write-Host "Install pandoc for HTML documentation: winget install --id JohnMacFarlane.Pandoc" -ForegroundColor Yellow
    $htmlPath = $null
    Remove-Item $cssPath -ErrorAction SilentlyContinue
}

# Verify source files exist
if (-not (Test-Path $exePath)) {
    Write-Host "ERROR: tpcesimbuild.exe not found at $exePath" -ForegroundColor Red
    Write-Host "Run .\build.ps1 first to build the executable" -ForegroundColor Yellow
    exit 1
}

if (-not (Test-Path $sqlPath)) {
    Write-Host "ERROR: sql/ folder not found at $sqlPath" -ForegroundColor Red
    Write-Host "Run .\build.ps1 first to build the executable (SQL scripts are copied during build)" -ForegroundColor Yellow
    exit 1
}

if (-not (Test-Path $docPath)) {
    Write-Host "ERROR: tpcesimbuild.md not found at $docPath" -ForegroundColor Red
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
    # Copy executable
    Copy-Item -Path $exePath -Destination $ReleaseDir -Force
    Write-Host "✓ Copied: tpcesimbuild.exe" -ForegroundColor Green
    
    # Copy SQL scripts folder
    $targetSqlPath = Join-Path $ReleaseDir "sql"
    if (Test-Path $targetSqlPath) {
        Remove-Item -Path $targetSqlPath -Recurse -Force
    }
    Copy-Item -Path $sqlPath -Destination $targetSqlPath -Recurse -Force
    
    # Count SQL files
    $sqlFileCount = (Get-ChildItem -Path $targetSqlPath -Filter "*.sql").Count
    Write-Host "✓ Copied: sql/ folder ($sqlFileCount stored procedures)" -ForegroundColor Green
    
    # Copy documentation
    Copy-Item -Path $docPath -Destination $ReleaseDir -Force
    Write-Host "✓ Copied: tpcesimbuild.md" -ForegroundColor Green

    # Copy HTML documentation if it was generated
    if ($htmlPath -and (Test-Path $htmlPath)) {
        Copy-Item -Path $htmlPath -Destination $ReleaseDir -Force
        Write-Host "✓ Copied: tpcesimbuild.html" -ForegroundColor Green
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
    Write-Host "========================================" -ForegroundColor Green
    Write-Host "PUBLISH SUCCESSFUL!" -ForegroundColor Green
    Write-Host "========================================" -ForegroundColor Green
    Write-Host "Files published to: $ReleaseDir" -ForegroundColor Cyan
    Write-Host ""
    Write-Host "Package contents:" -ForegroundColor Cyan
    Write-Host "  - tpcesimbuild.exe" -ForegroundColor White
    Write-Host "  - sql/ ($sqlFileCount stored procedure files)" -ForegroundColor White
    Write-Host "  - tpcesimbuild.md" -ForegroundColor White
    if ($htmlPath -and (Test-Path $htmlPath)) {
        Write-Host "  - tpcesimbuild.html" -ForegroundColor White
    }
    Write-Host "  - examples/" -ForegroundColor White
    Write-Host ""
}
catch {
    Write-Host ""
    Write-Host "ERROR: Failed to publish files" -ForegroundColor Red
    Write-Host $_.Exception.Message -ForegroundColor Red
    exit 1
}

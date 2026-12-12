#!/usr/bin/env pwsh
<#
.SYNOPSIS
    Publish both tpcesim and tpcesimbuild to release directory

.DESCRIPTION
    Calls the publish scripts for both tpcesim and tpcesimbuild projects.
    Also generates tpcesimtools.html from tpcesimtools.md.
    Can publish one or both projects.

.PARAMETER All
    Publish both projects (default if no specific project is selected)

.PARAMETER TpceSim
    Publish tpcesim only

.PARAMETER TpceSimBuild
    Publish tpcesimbuild only

.PARAMETER ReleaseDir
    Isolated staging directory (default: <suite>/artifacts/win-x64-private-preview)

.PARAMETER SkipBuild
    Skip building before publishing (use existing executables)

.EXAMPLE
    .\publish.ps1
    # Publishes both projects

.EXAMPLE
    .\publish.ps1 -TpceSim
    # Publishes only tpcesim

.EXAMPLE
    .\publish.ps1 -TpceSimBuild -SkipBuild
    # Publishes only tpcesimbuild without rebuilding

.EXAMPLE
    .\publish.ps1 -ReleaseDir "D:\releases\tpcesimtools"
    # Publishes both projects to custom directory
#>

param(
    [switch]$All,
    [switch]$TpceSim,
    [switch]$TpceSimBuild,
    [string]$ReleaseDir = (Join-Path $PSScriptRoot 'artifacts\win-x64-private-preview'),
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"

throw "Packaging is disabled pending redistribution permission review for the imported Microsoft TPC-E Benchmark Kit SQL. See tpcesimtools\README.md, Redistribution status. No files have been staged."

Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "TPCESIMTOOLS UBER PUBLISH SCRIPT" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$tpcesimDir = Join-Path $scriptDir "tpcesim"
$tpcesimbuildDir = Join-Path $scriptDir "tpcesimbuild"

# Default to All if no specific project selected
if (-not $TpceSim -and -not $TpceSimBuild) {
    $All = $true
}

if ($All) {
    $TpceSim = $true
    $TpceSimBuild = $true
}

$results = @()
$startTime = Get-Date

# Ensure pandoc is in PATH
$pandocPath = "C:\Users\$env:USERNAME\AppData\Local\Pandoc"
if (Test-Path $pandocPath) {
    $env:PATH += ";$pandocPath"
}

# Generate tpcesimtools.html from tpcesimtools.md
Write-Host "----------------------------------------" -ForegroundColor Cyan
Write-Host "GENERATING TPCESIMTOOLS DOCUMENTATION" -ForegroundColor Cyan
Write-Host "----------------------------------------" -ForegroundColor Cyan
Write-Host ""

$tpcesimtoolsMd = Join-Path $scriptDir "tpcesimtools.md"
$tpcesimtoolsHtml = Join-Path $scriptDir "tpcesimtools.html"

if (Test-Path $tpcesimtoolsMd) {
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
        Write-Host "Generating tpcesimtools.html from tpcesimtools.md..." -ForegroundColor Yellow
        Push-Location $scriptDir
        & pandoc $tpcesimtoolsMd -o $tpcesimtoolsHtml `
            --standalone `
            --from=gfm `
            --css=temp-style.css `
            --embed-resources `
            --metadata pagetitle="TPC-E Simulation Tools"
        Pop-Location
        
        # Inject logo into HTML after the opening <body> tag
        $logoPath = Join-Path $scriptDir "assets\tpcesimtools-logo.svg"
        $toolsIconPath = Join-Path $scriptDir "assets\tools image.png"
        
        if (Test-Path $logoPath) {
            $svgContent = Get-Content $logoPath -Raw
            
            # Embed tools icon PNG as base64 if it exists
            if (Test-Path $toolsIconPath) {
                $toolsIconBytes = [System.IO.File]::ReadAllBytes($toolsIconPath)
                $toolsIconBase64 = [System.Convert]::ToBase64String($toolsIconBytes)
                $toolsIconDataUri = "data:image/png;base64,$toolsIconBase64"
                $svgContent = $svgContent -replace 'TOOLS_ICON_PLACEHOLDER', $toolsIconDataUri
                Write-Host "  Tools icon embedded in logo" -ForegroundColor Green
            }
            
            # Create logo header div with the SVG embedded (grey gradient box like sqlsim)
            $logoHtml = @"
<div style="text-align: center; margin: 20px 0 30px 0; padding: 20px; background: linear-gradient(135deg, #f8f9fa 0%, #e9ecef 100%); border-radius: 8px;">
$svgContent
</div>
"@
            $htmlContent = Get-Content $tpcesimtoolsHtml -Raw
            # Insert logo after <body> tag
            $htmlContent = $htmlContent -replace '(<body[^>]*>)', "`$1`n$logoHtml"
            
            # Replace .md links with .html links for the HTML version
            $htmlContent = $htmlContent -replace 'tpcesimbuild\.md', 'tpcesimbuild.html'
            $htmlContent = $htmlContent -replace 'tpcesim\.md', 'tpcesim.html'
            
            $htmlContent | Out-File -Encoding UTF8 $tpcesimtoolsHtml
            Write-Host "  Logo embedded in HTML" -ForegroundColor Green
        }
        
        Remove-Item $cssPath -ErrorAction SilentlyContinue
        Write-Host "✓ Generated: tpcesimtools.html" -ForegroundColor Green
        $results += @{ Project = "tpcesimtools.html"; Status = "SUCCESS"; Error = $null }
    }
    catch {
        Write-Host "Warning: pandoc not found. HTML generation skipped." -ForegroundColor Yellow
        Write-Host "Install pandoc for HTML documentation: winget install --id JohnMacFarlane.Pandoc" -ForegroundColor Yellow
        Remove-Item $cssPath -ErrorAction SilentlyContinue
        $results += @{ Project = "tpcesimtools.html"; Status = "SKIPPED"; Error = "pandoc not found" }
    }
}
else {
    Write-Host "Warning: tpcesimtools.md not found, skipping HTML generation" -ForegroundColor Yellow
    $results += @{ Project = "tpcesimtools.html"; Status = "SKIPPED"; Error = "tpcesimtools.md not found" }
}
Write-Host ""

# Publish tpcesim
if ($TpceSim) {
    Write-Host "----------------------------------------" -ForegroundColor Cyan
    Write-Host "PUBLISHING TPCESIM" -ForegroundColor Cyan
    Write-Host "----------------------------------------" -ForegroundColor Cyan
    Write-Host ""
    
    $tpcesimPublish = Join-Path $tpcesimDir "publish.ps1"
    $tpcesimRelease = Join-Path $ReleaseDir "tpcesim"
    
    if (-not (Test-Path $tpcesimPublish)) {
        Write-Host "ERROR: tpcesim publish.ps1 not found at $tpcesimPublish" -ForegroundColor Red
        $results += @{ Project = "tpcesim"; Status = "FAILED"; Error = "publish.ps1 not found" }
    }
    else {
        try {
            # Build first if not skipping
            if (-not $SkipBuild) {
                Write-Host "Building tpcesim..." -ForegroundColor Yellow
                Push-Location $tpcesimDir
                & .\build.ps1
                if ($LASTEXITCODE -ne 0) {
                    throw "Build failed with exit code $LASTEXITCODE"
                }
                Pop-Location
                Write-Host ""
            }
            
            # Run publish script
            & $tpcesimPublish -ReleaseDir $tpcesimRelease
            if ($LASTEXITCODE -ne 0) {
                throw "Publish failed with exit code $LASTEXITCODE"
            }
            $results += @{ Project = "tpcesim"; Status = "SUCCESS"; Error = $null }
        }
        catch {
            Write-Host "ERROR: tpcesim publish failed: $($_.Exception.Message)" -ForegroundColor Red
            $results += @{ Project = "tpcesim"; Status = "FAILED"; Error = $_.Exception.Message }
            Pop-Location -ErrorAction SilentlyContinue
        }
    }
    Write-Host ""
}

# Publish tpcesimbuild
if ($TpceSimBuild) {
    Write-Host "----------------------------------------" -ForegroundColor Cyan
    Write-Host "PUBLISHING TPCESIMBUILD" -ForegroundColor Cyan
    Write-Host "----------------------------------------" -ForegroundColor Cyan
    Write-Host ""
    
    $tpcesimbuildPublish = Join-Path $tpcesimbuildDir "publish.ps1"
    $tpcesimbuildRelease = Join-Path $ReleaseDir "tpcesimbuild"
    
    if (-not (Test-Path $tpcesimbuildPublish)) {
        Write-Host "ERROR: tpcesimbuild publish.ps1 not found at $tpcesimbuildPublish" -ForegroundColor Red
        $results += @{ Project = "tpcesimbuild"; Status = "FAILED"; Error = "publish.ps1 not found" }
    }
    else {
        try {
            # Build first if not skipping
            if (-not $SkipBuild) {
                Write-Host "Building tpcesimbuild..." -ForegroundColor Yellow
                Push-Location $tpcesimbuildDir
                & .\build.ps1
                if ($LASTEXITCODE -ne 0) {
                    throw "Build failed with exit code $LASTEXITCODE"
                }
                Pop-Location
                Write-Host ""
            }
            
            # Run publish script
            & $tpcesimbuildPublish -ReleaseDir $tpcesimbuildRelease
            if ($LASTEXITCODE -ne 0) {
                throw "Publish failed with exit code $LASTEXITCODE"
            }
            $results += @{ Project = "tpcesimbuild"; Status = "SUCCESS"; Error = $null }
        }
        catch {
            Write-Host "ERROR: tpcesimbuild publish failed: $($_.Exception.Message)" -ForegroundColor Red
            $results += @{ Project = "tpcesimbuild"; Status = "FAILED"; Error = $_.Exception.Message }
            Pop-Location -ErrorAction SilentlyContinue
        }
    }
    Write-Host ""
}

# Copy tpcesimtools files to release directory
Write-Host "----------------------------------------" -ForegroundColor Cyan
Write-Host "COPYING TPCESIMTOOLS FILES" -ForegroundColor Cyan
Write-Host "----------------------------------------" -ForegroundColor Cyan
Write-Host ""

# Create release directory if it doesn't exist
if (-not (Test-Path $ReleaseDir)) {
    Write-Host "Creating release directory: $ReleaseDir" -ForegroundColor Yellow
    New-Item -ItemType Directory -Path $ReleaseDir -Force | Out-Null
}

try {
    # Copy tpcesimtools.md
    if (Test-Path $tpcesimtoolsMd) {
        Copy-Item -Path $tpcesimtoolsMd -Destination $ReleaseDir -Force
        Write-Host "✓ Copied: tpcesimtools.md" -ForegroundColor Green
    }
    
    # Copy tpcesimtools.html
    if (Test-Path $tpcesimtoolsHtml) {
        Copy-Item -Path $tpcesimtoolsHtml -Destination $ReleaseDir -Force
        Write-Host "✓ Copied: tpcesimtools.html" -ForegroundColor Green
    }
    
    $results += @{ Project = "tpcesimtools files"; Status = "SUCCESS"; Error = $null }
}
catch {
    Write-Host "ERROR: Failed to copy tpcesimtools files: $($_.Exception.Message)" -ForegroundColor Red
    $results += @{ Project = "tpcesimtools files"; Status = "FAILED"; Error = $_.Exception.Message }
}

Write-Host ""

# Summary
$endTime = Get-Date
$duration = $endTime - $startTime

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "PUBLISH SUMMARY" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

$successCount = ($results | Where-Object { $_.Status -eq "SUCCESS" }).Count
$failCount = ($results | Where-Object { $_.Status -eq "FAILED" }).Count
$skipCount = ($results | Where-Object { $_.Status -eq "SKIPPED" }).Count

foreach ($result in $results) {
    if ($result.Status -eq "SUCCESS") {
        Write-Host "✓ $($result.Project): $($result.Status)" -ForegroundColor Green
    }
    elseif ($result.Status -eq "SKIPPED") {
        Write-Host "○ $($result.Project): $($result.Status) - $($result.Error)" -ForegroundColor Yellow
    }
    else {
        Write-Host "✗ $($result.Project): $($result.Status) - $($result.Error)" -ForegroundColor Red
    }
}

Write-Host ""
Write-Host "Duration: $($duration.TotalSeconds.ToString('F2')) seconds" -ForegroundColor Gray
Write-Host "Release directory: $ReleaseDir" -ForegroundColor Cyan
Write-Host ""
Write-Host "Package contents:" -ForegroundColor Cyan
Write-Host "  - tpcesimtools.md" -ForegroundColor White
Write-Host "  - tpcesimtools.html" -ForegroundColor White
Write-Host "  - tpcesim/ (exe, md, html, examples)" -ForegroundColor White
Write-Host "  - tpcesimbuild/ (exe, sql, md, examples)" -ForegroundColor White
Write-Host ""

if ($failCount -eq 0) {
    Write-Host "========================================" -ForegroundColor Green
    Write-Host "ALL PROJECTS PUBLISHED SUCCESSFULLY!" -ForegroundColor Green
    Write-Host "========================================" -ForegroundColor Green
    exit 0
}
else {
    Write-Host "========================================" -ForegroundColor Red
    Write-Host "PUBLISH COMPLETED WITH ERRORS" -ForegroundColor Red
    Write-Host "========================================" -ForegroundColor Red
    Write-Host "$successCount succeeded, $failCount failed, $skipCount skipped" -ForegroundColor Yellow
    exit 1
}

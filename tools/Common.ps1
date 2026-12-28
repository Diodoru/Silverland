# Shared by the scripts of this folder. Messages stay in ASCII: Windows PowerShell 5.1 misreads
# UTF-8 files without a byte order mark.

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Artefacts = Join-Path $Root 'build\windows\plugin\Silverland_artefacts\Release'
$Plugin = Join-Path $Artefacts 'VST3\Silverland.vst3'
$Application = Join-Path $Artefacts 'Standalone\Silverland.exe'
$Checked = Join-Path $Artefacts 'checked.txt'

# The fingerprint of what would be installed: the plugin and the application.
function Get-ProductHashes {
    $files = @(Get-ChildItem $Plugin -Recurse -File) + @(Get-Item $Application)
    return $files | Sort-Object FullName | ForEach-Object { (Get-FileHash $_.FullName).Hash }
}

function Find-VisualStudio {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { throw 'Visual Studio Build Tools 2022 are not installed.' }
    $path = & $vswhere -latest -products * -version '[17,18)' `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $path) { throw 'The C++ tools of Visual Studio 2022 are not installed.' }
    return $path
}

function Find-CMakeFolder([string] $VisualStudio) {
    $bundled = Join-Path $VisualStudio 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
    if (Test-Path (Join-Path $bundled 'cmake.exe')) { return $bundled }
    $command = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($command) { return Split-Path -Parent $command.Source }
    throw 'CMake was not found.'
}

function Invoke-Step([string] $Name, [scriptblock] $Action) {
    Write-Host "== $Name" -ForegroundColor Cyan
    $global:LASTEXITCODE = 0
    & $Action
    if ($LASTEXITCODE -ne 0) { throw "$Name failed (exit code $LASTEXITCODE)." }
}

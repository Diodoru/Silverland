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
    $files = @(Get-ChildItem $Plugin -Recurse -File -Force) + @(Get-Item $Application)
    return $files | Sort-Object FullName | ForEach-Object { (Get-FileHash $_.FullName).Hash }
}

# Nothing leaves the build folder unless check.ps1 has seen it pass, to the byte.
function Assert-Checked {
    foreach ($product in $Plugin, $Application) {
        if (-not (Test-Path $product)) { throw 'Rien a installer : lancer d''abord tools\check.ps1.' }
    }
    if (-not (Test-Path $Checked) -or (Compare-Object @(Get-Content $Checked) @(Get-ProductHashes))) {
        throw 'Refus : cette version n''a pas passe tous les controles. Lancer tools\check.ps1, puis recommencer.'
    }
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

# The compiler of the installer: Inno Setup, pinned and checked by hash like the other dependencies. It
# stays in .deps: the portable mode writes nothing in Windows.
function Get-InnoSetup {
    $version = '7.1.1'
    $address = 'https://github.com/jrsoftware/issrc/releases/download/is-7_1_1/innosetup-7.1.1-x64.exe'
    $hash = '8A5A6711C3766A6E5FB74F280BA0E3551E719CE94538D901FDBD1F8F9920B3F0'
    $downloads = Join-Path $Root '.deps'
    $archive = Join-Path $downloads "innosetup-$version-x64.exe"
    $folder = Join-Path $downloads "innosetup-$version"
    $compiler = Join-Path $folder 'ISCC.exe'
    if (Test-Path $compiler) { return $compiler }

    New-Item -ItemType Directory -Force $downloads | Out-Null
    if (-not (Test-Path $archive)) {
        Write-Host "== Download Inno Setup $version" -ForegroundColor Cyan
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $ProgressPreference = 'SilentlyContinue' # the bar of PowerShell 5.1 slows the download down
        Invoke-WebRequest -UseBasicParsing $address -OutFile $archive
    }
    if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne $hash) {
        Remove-Item $archive
        throw "Inno Setup $version does not have the expected hash: it was not run."
    }
    $setup = Start-Process $archive -Wait -PassThru -ArgumentList `
        '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', '/PORTABLE=1', "/DIR=`"$folder`""
    if ($setup.ExitCode -ne 0 -or -not (Test-Path $compiler)) {
        throw "Inno Setup could not be unpacked (exit code $($setup.ExitCode))."
    }
    return $compiler
}

function Invoke-Step([string] $Name, [scriptblock] $Action) {
    Write-Host "== $Name" -ForegroundColor Cyan
    $global:LASTEXITCODE = 0
    & $Action
    if ($LASTEXITCODE -ne 0) { throw "$Name failed (exit code $LASTEXITCODE)." }
}

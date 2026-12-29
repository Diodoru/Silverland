# Copies the Release VST3 to the user folder that REAPER scans, and the standalone application next to
# the other programs of the user. No administrator rights needed.
. (Join-Path $PSScriptRoot 'Common.ps1')

foreach ($product in $Plugin, $Application) {
    if (-not (Test-Path $product)) { throw 'Rien a installer : lancer d''abord tools\check.ps1.' }
}
if (-not (Test-Path $Checked) -or (Compare-Object @(Get-Content $Checked) @(Get-ProductHashes))) {
    throw 'Refus : cette version n''a pas passe tous les controles. Lancer tools\check.ps1, puis recommencer.'
}
foreach ($process in 'reaper', 'Silverland') {
    if (Get-Process $process -ErrorAction SilentlyContinue) {
        throw "$process est ouvert : le fermer, puis recommencer."
    }
}

$pluginFolder = Join-Path $env:LOCALAPPDATA 'Programs\Common\VST3'
$applicationFolder = Join-Path $env:LOCALAPPDATA 'Programs\Silverland'
New-Item -ItemType Directory -Force $pluginFolder, $applicationFolder | Out-Null
Copy-Item $Plugin $pluginFolder -Recurse -Force
Copy-Item $Application $applicationFolder -Force
$version = (Get-Item $Application).VersionInfo.ProductVersion
Write-Host "Silverland $version est installe." -ForegroundColor Green
Write-Host "VST3:        $(Join-Path $pluginFolder 'Silverland.vst3')" -ForegroundColor Green
Write-Host "Application: $(Join-Path $applicationFolder 'Silverland.exe')" -ForegroundColor Green

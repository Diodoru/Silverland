# Copies the Release VST3 to the user folder that REAPER scans. No administrator rights needed.
. (Join-Path $PSScriptRoot 'Common.ps1')

if (-not (Test-Path $Plugin)) { throw 'Nothing to install yet: run tools\check.ps1 first.' }
if (Get-Process reaper -ErrorAction SilentlyContinue) {
    throw 'REAPER is running and keeps the plugin file open: close it, then run this again.'
}

$destination = Join-Path $env:LOCALAPPDATA 'Programs\Common\VST3'
New-Item -ItemType Directory -Force $destination | Out-Null
Copy-Item $Plugin $destination -Recurse -Force
Write-Host "Installed: $(Join-Path $destination 'Silverland.vst3')" -ForegroundColor Green

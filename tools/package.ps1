# Makes the installer, build\installer\Silverland-<version>-installeur.exe, from what has passed every
# check (docs/adr/0010-installeur.md).
. (Join-Path $PSScriptRoot 'Common.ps1')
Set-Location $Root
Assert-Checked

Invoke-Step 'Installer' { & (Get-InnoSetup) /Qp (Join-Path $Root 'installer\Silverland.iss') }
Get-ChildItem (Join-Path $Root 'build\installer\*.exe') | Sort-Object LastWriteTime | Select-Object -Last 1 |
    ForEach-Object { Write-Host "$($_.FullName) ($([math]::Round($_.Length / 1MB, 1)) Mo)" -ForegroundColor Green }

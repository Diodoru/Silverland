# Installs, updates and removes Silverland for real, where it goes but under another name: the one of
# the player is left alone.
. (Join-Path $PSScriptRoot 'Common.ps1')
Assert-Checked

$identity = 'SilverlandEssai'
$folder = Join-Path ([IO.Path]::GetTempPath()) "silverland-installeur-$([guid]::NewGuid())"
$programs = Join-Path $env:LOCALAPPDATA 'Programs'
$appFolder = Join-Path $programs $identity
$app = Join-Path $appFolder 'Silverland.exe'
$bundle = Join-Path $programs "Common\VST3\$identity.vst3" # where REAPER looks
$binary = Join-Path $bundle 'Contents\x86_64-win\Silverland.vst3'
$shortcut = Join-Path ([Environment]::GetFolderPath('Programs')) "$identity.lnk"
$key = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\${identity}_is1"

function Confirm-That([string] $What, [bool] $IsTrue) {
    if (-not $IsTrue) { throw "Not true: $What" }
    Write-Host "  $What"
}
function Install {
    $setup = Start-Process $installer -Wait -PassThru -ArgumentList `
        '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/LOG=`"$folder\install.log`""
    return $setup.ExitCode
}
function Uninstall {
    $command = (Get-ItemProperty $key).UninstallString.Trim('"')
    $process = Start-Process $command -Wait -PassThru -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'
    return $process.ExitCode
}
function Get-Hash([string] $Path) { return (Get-FileHash $Path).Hash }

Add-Type -Namespace Silverland -Name Native -MemberDefinition @'
[DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] public static extern IntPtr LoadLibraryEx(string path, IntPtr file, uint flags);
[DllImport("kernel32")] public static extern bool FreeLibrary(IntPtr module);
'@

New-Item -ItemType Directory -Force $folder | Out-Null
$module = [IntPtr]::Zero
$refused = 7 # it said why, and began nothing; a copy that fails gives another code
try {
    Invoke-Step 'Installer under another name' {
        & (Get-InnoSetup) /Qp "/DName=$identity" "/O$folder" `
            (Join-Path $Root 'installer\Silverland.iss')
    }
    $installer = (Get-Item (Join-Path $folder "$identity-*.exe")).FullName

    Write-Host '== First installation' -ForegroundColor Cyan
    Confirm-That 'it succeeds' ((Install) -eq 0)
    Confirm-That 'the application is the one that was checked' ((Get-Hash $app) -eq (Get-Hash $Application))
    foreach ($file in Get-ChildItem $Plugin -Recurse -File -Force) {
        $relative = $file.FullName.Substring($Plugin.Length)
        Confirm-That "the plugin too: $relative" ((Get-Hash ($bundle + $relative)) -eq (Get-Hash $file.FullName))
    }
    Confirm-That 'it is in the start menu' (Test-Path $shortcut)
    $expected = (Get-Item $Application).VersionInfo.ProductVersion
    Confirm-That "Windows lists version $expected" ((Get-ItemProperty $key).DisplayVersion -eq $expected)

    Write-Host '== Update' -ForegroundColor Cyan
    Set-Content $app 'an older version'
    Set-Content $binary 'an older version'
    Confirm-That 'it succeeds' ((Install) -eq 0)
    Confirm-That 'both files are replaced' (
        (Get-Hash $app) -eq (Get-Hash $Application) -and
        (Get-Hash $binary) -eq (Get-Hash (Join-Path $Plugin 'Contents\x86_64-win\Silverland.vst3')))

    Write-Host '== Over a newer version' -ForegroundColor Cyan
    # Any program with a greater version will do.
    $newer = Get-Item (Join-Path $env:SystemRoot 'System32\notepad.exe')
    Copy-Item $newer.FullName $app -Force
    Confirm-That 'silently, it refuses' ((Install) -eq $refused)
    Confirm-That 'the newer one is kept' ((Get-Hash $app) -eq (Get-Hash $newer.FullName))

    Write-Host '== While a host has loaded the plugin' -ForegroundColor Cyan
    Set-Content $app 'an older version'
    $older = Get-Hash $app
    # Mapped as an image, without running anything of it: it is locked as in REAPER.
    $module = [Silverland.Native]::LoadLibraryEx($binary, [IntPtr]::Zero, 0x20)
    Confirm-That 'the plugin is loaded' ($module -ne [IntPtr]::Zero)
    Remove-Item $shortcut
    Confirm-That 'the installation refuses' ((Install) -eq $refused)
    Confirm-That 'nothing has changed' ((Get-Hash $app) -eq $older -and -not (Test-Path $shortcut))
    Confirm-That 'the removal refuses' ((Uninstall) -ne 0)
    Confirm-That 'nothing is removed' ((Test-Path $app) -and (Test-Path $binary))
    [void] [Silverland.Native]::FreeLibrary($module)
    $module = [IntPtr]::Zero

    Write-Host '== Removal' -ForegroundColor Cyan
    $neighbour = Join-Path (Split-Path $bundle) "$identity-voisin.txt"
    Set-Content $neighbour 'the plugin of someone else'
    Confirm-That 'it succeeds' ((Uninstall) -eq 0)
    # The program that removes also removes itself, a moment later.
    for ($i = 0; $i -lt 40 -and (Test-Path $appFolder); $i++) { Start-Sleep -Milliseconds 250 }
    Confirm-That 'nothing is left' (-not (Test-Path $appFolder) -and -not (Test-Path $bundle) -and -not (Test-Path $key))
    Confirm-That 'its neighbours stay' (Test-Path $neighbour)
} finally {
    if ($module -ne [IntPtr]::Zero) { [void] [Silverland.Native]::FreeLibrary($module) }
    if (Test-Path $key) { [void] (Uninstall) }
    Remove-Item $folder, $appFolder, $bundle, "$bundle\..\$identity-voisin.txt" -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host 'The installer works.' -ForegroundColor Green
exit 0

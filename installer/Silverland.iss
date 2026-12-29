; The installer of the plugin and of the application (docs/adr/0010-installeur.md).
; Made by tools\package.ps1. The test of the installer gives it another name.

#define Artefacts AddBackslash(SourcePath) + "..\build\windows\plugin\Silverland_artefacts\Release"
#define Application Artefacts + "\Standalone\Silverland.exe"
#define Version GetStringFileInfo(Application, PRODUCT_VERSION)
#ifndef Name
  #define Name "Silverland"
#endif
#define Bundle "{usercf}\VST3\" + Name + ".vst3"

[Setup]
; Never change it: Windows would keep the former version beside the new one.
#if Name == "Silverland"
AppId={{BA9CE409-28A2-451F-98A8-9BFC50DC02CB}
#else
AppId={#Name}
#endif
AppName={#Name}
AppVersion={#Version}
AppVerName={#Name} {#Version}
AppPublisher=Silverland
VersionInfoVersion={#Version}
; For the player alone, without administrator rights, where install.ps1 already puts them.
PrivilegesRequired=lowest
DefaultDirName={autopf}\{#Name}
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; Windows would offer to close REAPER by itself, with a project that may not be saved.
CloseApplications=no
RestartApplications=no
UninstallDisplayIcon={app}\Silverland.exe
WizardStyle=modern dark
WizardImageFile=image.png
WizardSmallImageFile=small.png
SetupIconFile={#Artefacts}\..\JuceLibraryCode\icon.ico
Compression=lzma2/max
SolidCompression=yes
OutputDir=..\build\installer
OutputBaseFilename={#Name}-{#Version}-installeur

[Languages]
Name: "french"; MessagesFile: "compiler:Languages\French.isl"

[Messages]
ReadyLabel1=Le plugin VST3 et l'application Silverland vont être installés pour ce compte Windows.
ReadyLabel2a=Cliquer sur Installer pour continuer. La version déjà installée, s'il y en a une, sera remplacée ; les sons enregistrés et les réglages sont gardés.
ReadyLabel2b=Cliquer sur Installer pour continuer. La version déjà installée, s'il y en a une, sera remplacée ; les sons enregistrés et les réglages sont gardés.
FinishedLabelNoIcons=[name] est installé.
FinishedLabel=[name] est installé.%n%nDans REAPER, ajouter l'effet « VST3: Silverland ». S'il n'apparaît pas, fermer REAPER et le rouvrir.
UninstalledAll=%1 a été désinstallé.%n%nLes sons enregistrés et les réglages sont gardés dans le dossier AppData\Roaming\Silverland.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[Files]
; The plugin first: if a copy fails, it is not the application alone that is new.
Source: "{#Artefacts}\VST3\Silverland.vst3\*"; DestDir: "{#Bundle}"; Flags: ignoreversion recursesubdirs
Source: "{#Application}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\THIRD-PARTY.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{userprograms}\{#Name}"; Filename: "{app}\Silverland.exe"
Name: "{userdesktop}\{#Name}"; Filename: "{app}\Silverland.exe"; Tasks: desktopicon

[UninstallDelete]
; Folders that were there before, made by install.ps1, would stay empty where REAPER looks.
Type: filesandordirs; Name: "{#Bundle}"
Type: dirifempty; Name: "{app}"

[Run]
Filename: "{app}\Silverland.exe"; Description: "{cm:LaunchProgram,Silverland}"; Flags: nowait postinstall skipifsilent unchecked

[Code]
{ A program that runs, or a plugin that a host has loaded, cannot be opened for writing. }
function IsInUse(const Path: String): Boolean;
var
  Stream: TFileStream;
begin
  Result := False;
  if not FileExists(Path) then
    Exit;
  try
    Stream := TFileStream.Create(Path, fmOpenReadWrite or fmShareExclusive);
    Stream.Free;
  except
    Result := True;
  end;
end;

{ Asks to close what uses Silverland, as long as needed. False if the player gives up. }
function IsFree(): Boolean;
begin
  Result := True;
  while IsInUse(ExpandConstant('{app}\Silverland.exe')) or
        IsInUse(ExpandConstant('{#Bundle}\Contents\x86_64-win\Silverland.vst3')) do
    if SuppressibleMsgBox('Silverland est ouvert, seul ou dans REAPER, ou un autre programme lit ses fichiers.' + #13#10 + #13#10 +
                          'Enregistrer le projet, fermer REAPER et Silverland, puis cliquer sur Réessayer.',
                          mbError, MB_RETRYCANCEL, IDCANCEL) <> IDRETRY then
    begin
      Result := False;
      Exit;
    end;
end;

{ An older version might misread a project saved by the newer one. }
function IsOlderWanted(): Boolean;
var
  Installed, Mine: Int64;
begin
  Result := True;
  if GetPackedVersion(ExpandConstant('{app}\Silverland.exe'), Installed) and
     StrToVersion('{#Version}', Mine) and (ComparePackedVersion(Installed, Mine) > 0) then
    Result := SuppressibleMsgBox('Une version plus récente de Silverland est déjà installée.' + #13#10 + #13#10 +
                                 'La remplacer par la {#Version} ? Un projet enregistré avec la plus récente pourrait être mal relu.',
                                 mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  if not IsOlderWanted() then
    Result := 'La version plus récente a été gardée : rien n''a été installé.'
  else if not IsFree() then
    Result := 'Silverland est encore ouvert : rien n''a été installé.';
end;

function InitializeUninstall(): Boolean;
begin
  Result := IsFree();
end;

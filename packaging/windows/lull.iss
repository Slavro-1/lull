; Inno Setup 6 installer script for Lull (Living Canvas) on Windows x64
; Built automatically in GitHub Actions via: iscc /DAppVersion=2.0.0 /DStageDir=... packaging\windows\lull.iss

#ifndef AppVersion
  #define AppVersion "2.0.6"
#endif
#ifndef StageDir
  #define StageDir "..\..\dist\Lull-2.0.6-Windows-x64"
#endif
#ifndef OutDir
  #define OutDir "..\..\dist"
#endif

[Setup]
AppId={{7B6E2A14-9C41-4D8E-B5A2-8F3C91E04D21}
AppName=Lull
AppVersion={#AppVersion}
AppVerName=Lull {#AppVersion}
AppPublisher=Slavro-1
AppPublisherURL=https://github.com/Slavro-1/lull
AppSupportURL=https://github.com/Slavro-1/lull/issues
AppUpdatesURL=https://github.com/Slavro-1/lull/releases
DefaultDirName={autopf}\Lull
DefaultGroupName=Lull
AllowNoIcons=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile=..\..\LICENSE
SetupIconFile=..\..\assets\icons\lull.ico
UninstallDisplayIcon={app}\qt_studio\bin\lull-studio.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
OutputDir={#OutDir}
OutputBaseFilename=Lull-{#AppVersion}-Setup-x64

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Lull Studio"; Filename: "{app}\qt_studio\bin\lull-studio.exe"; IconFilename: "{app}\lull.ico"
Name: "{group}\Lull Fullscreen"; Filename: "{app}\qt_studio\bin\lull-stage.exe"; IconFilename: "{app}\lull.ico"
Name: "{group}\Uninstall Lull"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Lull Studio"; Filename: "{app}\qt_studio\bin\lull-studio.exe"; IconFilename: "{app}\lull.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\qt_studio\bin\lull-studio.exe"; Description: "{cm:LaunchProgram,Lull Studio}"; Flags: nowait postinstall skipifsilent

[Code]
procedure StopRunningLull();
var
  ResultCode: Integer;
begin
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /IM lull-stage.exe /IM lull-studio.exe /IM Lull.scr', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  StopRunningLull();
  Result := '';
end;

function InitializeUninstall(): Boolean;
begin
  StopRunningLull();
  Result := True;
end;

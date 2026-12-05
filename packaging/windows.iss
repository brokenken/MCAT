[Setup]
AppId=org.mcat.vpn
AppName=MCAT
AppVersion={#ReleaseVersion}
DefaultDirName={autopf}\MCAT
PrivilegesRequired=admin
UsePreviousAppDir=no
DisableDirPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\release
OutputBaseFilename=MCAT-Windows-x64-Setup
Compression=lzma2
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\bin\MCAT.exe
[Files]
Source: "..\dist\MCAT\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion createallsubdirs
[Icons]
Name: "{userprograms}\MCAT"; Filename: "{app}\bin\MCAT.exe"
[Run]
Filename: "{app}\bin\MCAT.exe"; Description: "Start MCAT"; Flags: nowait postinstall skipifsilent runasoriginaluser

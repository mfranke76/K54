; K-54 Synth · Keller54 · by Frank E. – Windows-Installer (Inno Setup 6)
; Wird von der GitHub-Action gebaut:  ISCC /DAppVersion=1.0.0 /DBuildDir=... K54S.iss

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build\K55_artefacts\Release"
#endif

[Setup]
AppId={{B3C1F5A2-54E5-4D11-9B54-0000004B5531}}
AppName=K-54 Synth
AppVersion={#AppVersion}
AppVerName=K-54 Synth {#AppVersion}
AppPublisher=Keller54 · by Frank E.
AppPublisherURL=https://keller54.de
AppCopyright=© Keller54 · Frank E.
VersionInfoCompany=Keller54 · Frank E.
VersionInfoDescription=K-54 Synth Setup (Keller54)
VersionInfoProductName=K-54 Synth
VersionInfoCopyright=© Keller54 · Frank E.
AppSupportURL=https://keller54.de
DefaultDirName={autopf}\Keller54\K-54 Synth
DefaultGroupName=Keller54
DisableProgramGroupPage=yes
OutputBaseFilename=K-54-Synth-{#AppVersion}-Setup
OutputDir=..\..\dist
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
UninstallDisplayName=K-54 Synth (Keller54)
CloseApplications=yes
MinVersion=10.0

[Languages]
Name: "de"; MessagesFile: "compiler:Languages\German.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Messages]
de.WelcomeLabel2=Dieses Programm installiert den Synthesizer K-54 Synth (Synth, Flügel, Orchester, Orgeln, eigene Samples).%n%nBitte schliesse vorher deine DAW (Ableton, Cubase, Bitwig, FL Studio ...).
en.WelcomeLabel2=This will install the K-54 Synth synthesizer (synth, grand piano, orchestra, organs, your own samples).%n%nPlease close your DAW before continuing.

[Types]
Name: "full"; Description: "VST3-Plugin + K-54 Synth App"
Name: "custom"; Description: "Benutzerdefiniert"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3-Plugin (Ableton, Cubase, Bitwig, FL Studio, Komplete Kontrol ...)"; Types: full custom; Flags: fixed
Name: "app";  Description: "K-54 Synth App (ohne DAW spielen)"; Types: full

[Files]
Source: "{#BuildDir}\VST3\K-54 Synth.vst3\*"; DestDir: "{commoncf64}\VST3\K-54 Synth.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\Standalone\K-54 Synth.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "Anleitung-Windows.txt"; DestDir: "{app}"; Flags: ignoreversion isreadme

[InstallDelete]
; bis 1.6 hiess das Plugin "K-54 S" (gleiche Kennung) - alte Fassung entfernen, Presets und Samples bleiben
Type: filesandordirs; Name: "{commoncf64}\VST3\K-54 S.vst3"
Type: files; Name: "{app}\K-54 S.exe"
Type: files; Name: "{group}\K-54 S.lnk"
Type: files; Name: "{group}\K-54 S Anleitung.lnk"
Type: files; Name: "{group}\K-54 S deinstallieren.lnk"

[Icons]
Name: "{group}\K-54 Synth"; Filename: "{app}\K-54 Synth.exe"; Components: app
Name: "{group}\K-54 Synth Anleitung"; Filename: "{app}\Anleitung-Windows.txt"
Name: "{group}\K-54 Synth deinstallieren"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Anleitung-Windows.txt"; Description: "Anleitung anzeigen"; Flags: postinstall shellexec skipifsilent unchecked

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\K-54 Synth.vst3"

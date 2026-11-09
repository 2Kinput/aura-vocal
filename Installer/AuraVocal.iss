; Instalador do AURA Vocal (Inno Setup 6)
; Gerar:  ISCC.exe Installer\AuraVocal.iss   (ou rode build-installer.ps1)

#define AppName      "AURA Vocal"
#define AppVersion   "1.0.0"
#define AppPublisher "Aura Audio"
#define BuildDir     "..\build\AuraVocal_artefacts\Release"

[Setup]
AppId={{AC65878C-852D-4DFB-9CFC-F833A97C4D83}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=AURA-Vocal-{#AppVersion}-Windows-Setup
SetupIconFile=..\Resources\icon.ico
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
PrivilegesRequired=admin
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\{#AppName}.exe
CloseApplications=yes

[Languages]
Name: "ptbr"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "en";   MessagesFile: "compiler:Default.isl"

[Types]
Name: "full";   Description: "Instalação completa"
Name: "custom"; Description: "Personalizada"; Flags: iscustom

[Components]
Name: "vst3";       Description: "Plugin VST3 (FL Studio, Ableton, Reaper, Cubase, Studio One...)"; Types: full custom; Flags: fixed
Name: "standalone"; Description: "Aplicativo Standalone (usa sem DAW)";                             Types: full custom

[Tasks]
Name: "desktopicon"; Description: "Criar atalho na Área de Trabalho"; Components: standalone

[Files]
; VST3 vai para a pasta padrão onde todas as DAWs procuram plugins
Source: "{#BuildDir}\VST3\AURA Vocal.vst3\*"; DestDir: "{commoncf64}\VST3\AURA Vocal.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\Standalone\AURA Vocal.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; DestName: "LEIA-ME.md"; Flags: ignoreversion

[Icons]
Name: "{group}\{#AppName}";                Filename: "{app}\{#AppName}.exe"; Components: standalone
Name: "{group}\Desinstalar {#AppName}";    Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}";          Filename: "{app}\{#AppName}.exe"; Components: standalone; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppName}.exe"; Description: "Abrir o {#AppName} agora"; Components: standalone; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\AURA Vocal.vst3"

[Messages]
ptbr.FinishedLabel=O {#AppName} foi instalado.%n%nNa sua DAW, faça um novo escaneamento de plugins (ex.: FL Studio > Options > Manage plugins > Find plugins) e procure por "AURA Vocal".

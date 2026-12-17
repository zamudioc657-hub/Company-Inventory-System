#define AppName "Company Inventory System"
#define AppVersion "0.1.0"
#define AppPublisher "Company"
#define BuildDir "..\build\Release"

[Setup]
AppId={{A40B5B29-E7C0-4510-A24C-5854B801C45E}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\Company Inventory System
DefaultGroupName={#AppName}
UninstallDisplayIcon={app}\InventoryPrototype.exe
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=admin
OutputDir=..\build\installer
OutputBaseFilename=CompanyInventorySetup
Compression=lzma
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; \
    GroupDescription: "Additional shortcuts:"; Flags: unchecked

[Files]
Source: "{#BuildDir}\InventoryPrototype.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\WebView2Loader.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\mariadbcpp.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\provision_admin.exe"; DestDir: "{app}\tools"; Flags: ignoreversion
Source: "{#BuildDir}\frontend\*"; DestDir: "{app}\frontend"; \
    Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\database\migrations\*.sql"; DestDir: "{app}\database\migrations"; \
    Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; DestName: "README.md"; Flags: ignoreversion

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\InventoryPrototype.exe"
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\InventoryPrototype.exe"; \
    Tasks: desktopicon

[Run]
Filename: "{app}\InventoryPrototype.exe"; Description: "Launch {#AppName}"; \
    Flags: postinstall nowait skipifsilent

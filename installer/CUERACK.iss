; ==============================================================================
; CUE RACK — Windows Installer (Inno Setup)
; ==============================================================================
; Builds a signed-capable .exe installer that places the VST3 plugin in the
; system VST3 folder and the Standalone app under Program Files.
;
; Compile from the repo root with:
;   iscc /DAppVersion=0.1.0 installer\CUERACK.iss
;
; The build helper (build_installer.ps1) passes AppVersion automatically,
; single-sourced from CMakeLists.txt so the installer, the binary, and the
; GitHub release tag can never drift apart.
; ==============================================================================

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

; Path to the CMake Release artefacts (override with /DArtefactsDir=... ).
#ifndef ArtefactsDir
  #define ArtefactsDir "..\cmake-build-release\CUERACK_artefacts\Release"
#endif

#define AppName "CUE RACK"
#define AppPublisher "CUE"
#define AppExeName "CUE RACK.exe"
#define StandaloneAppPath ArtefactsDir + "\Standalone\" + AppExeName

[Setup]
AppId={{9B3C1E2A-7D64-4C5E-9F21-C0E7A6C50001}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
#ifexist StandaloneAppPath
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
#else
CreateAppDir=no
#endif
OutputDir=..\dist\output
OutputBaseFilename=CUERACK-{#AppVersion}-Windows
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
; VST3 goes to a machine-wide location, so admin rights are required.
PrivilegesRequired=admin
ArchitecturesInstallIn64BitMode=x64compatible
ArchitecturesAllowed=x64compatible

[Types]
Name: "full";   Description: "Full installation"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "vst3";       Description: "VST3 plugin (for your DAW)"; Types: full custom; Flags: fixed
#ifexist StandaloneAppPath
Name: "standalone"; Description: "Standalone application";     Types: full custom
#endif

[Files]
; VST3 is a bundle (folder). Recurse it into the common VST3 directory.
Source: "{#ArtefactsDir}\VST3\{#AppName}.vst3\*"; \
    DestDir: "{commoncf64}\VST3\{#AppName}.vst3"; \
    Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs

#ifexist StandaloneAppPath
; Standalone executable.
Source: "{#StandaloneAppPath}"; \
    DestDir: "{app}"; \
    Components: standalone; Flags: ignoreversion
#endif

[Icons]
#ifexist StandaloneAppPath
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExeName}"; Components: standalone
Name: "{commondesktop}\{#AppName}"; Filename: "{app}\{#AppExeName}"; Components: standalone; Tasks: desktopicon
#endif

[Tasks]
#ifexist StandaloneAppPath
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional shortcuts:"; Components: standalone
#endif

[Run]
#ifexist StandaloneAppPath
Filename: "{app}\{#AppExeName}"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent; Components: standalone
#endif

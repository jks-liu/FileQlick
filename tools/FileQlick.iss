#ifndef PublishDir
  #error PublishDir must point to the self-contained FileQlick build.
#endif
#ifndef AppVersion
  #error AppVersion must match VERSION.
#endif
[Setup]
AppId={{2F76617B-F583-4564-96B6-BE3608B48AF6}
AppName=FileQlick
AppVersion={#AppVersion}
AppVerName={cm:AppBrand} {#AppVersion}
VersionInfoVersion={#AppVersion}
VersionInfoProductTextVersion={#AppVersion}
DefaultDirName={localappdata}\Programs\FileQlick
DefaultGroupName=FileQlick
DisableProgramGroupPage=yes
UsePreviousGroup=no
PrivilegesRequired=lowest
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0.22000
UninstallDisplayIcon={app}\FileQlick.exe
UninstallDisplayName={cm:AppBrand}
ChangesAssociations=yes
RestartApplications=no
Compression=lzma2
SolidCompression=yes
OutputBaseFilename=FileQlick-Setup-v{#AppVersion}-win-x64
WizardStyle=modern
ShowLanguageDialog=yes

[Languages]
Name: "chinesesimplified"; MessagesFile: "..\third-party\InnoSetup-ChineseSimplified.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
chinesesimplified.AppBrand=码递 FileQlick
english.AppBrand=FileQlick
chinesesimplified.AppLanguageTag=zh-CN
english.AppLanguageTag=en
chinesesimplified.ShareTitle=生成二维码链接
english.ShareTitle=Generate QR Link
chinesesimplified.OpenApp=运行码递 FileQlick
english.OpenApp=Launch FileQlick
chinesesimplified.LegacyInstall=请先在 Windows 设置中卸载旧版码递，再安装原生版。这样可以同时移除旧版的 .NET 运行时文件。
english.LegacyInstall=Uninstall the previous version of FileQlick in Windows Settings before installing the native version. This also removes its bundled .NET runtime files.

[Files]
Source: "{#PublishDir}\*"; DestDir: "{app}"; Excludes: "*.pdb"; Flags: ignoreversion recursesubdirs

[InstallDelete]
Type: files; Name: "{userprograms}\码递 FileQlick\码递 FileQlick.lnk"
Type: dirifempty; Name: "{userprograms}\码递 FileQlick"

[Icons]
Name: "{group}\FileQlick"; Filename: "{app}\FileQlick.exe"

[Registry]
Root: HKA; Subkey: "Software\FileQlick\HiddenNetworks"; Flags: dontcreatekey uninsdeletekey
Root: HKA; Subkey: "Software\FileQlick"; ValueType: string; ValueName: "Language"; ValueData: "{cm:AppLanguageTag}"; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKA; Subkey: "Software\Classes\*\shell\FileQlick.Share"; ValueType: string; ValueName: "MUIVerb"; ValueData: "{cm:ShareTitle}"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\*\shell\FileQlick.Share"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Single"
Root: HKA; Subkey: "Software\Classes\*\shell\FileQlick.Share\command"; ValueType: string; ValueData: """{app}\FileQlick.exe"" --share ""%1"""
; The trailing \. keeps directory roots valid when Explorer substitutes a path that ends in a backslash.
Root: HKA; Subkey: "Software\Classes\Directory\shell\FileQlick.Share"; ValueType: string; ValueName: "MUIVerb"; ValueData: "{cm:ShareTitle}"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Directory\shell\FileQlick.Share"; ValueType: string; ValueName: "MultiSelectModel"; ValueData: "Single"
Root: HKA; Subkey: "Software\Classes\Directory\shell\FileQlick.Share\command"; ValueType: string; ValueData: """{app}\FileQlick.exe"" --share ""%1\."""
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\FileQlick.Share"; ValueType: string; ValueName: "MUIVerb"; ValueData: "{cm:ShareTitle}"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\FileQlick.Share\command"; ValueType: string; ValueData: """{app}\FileQlick.exe"" --share ""%V\."""

[Run]
Filename: "{app}\FileQlick.exe"; Description: "{cm:OpenApp}"; Flags: nowait postinstall skipifsilent

[Code]
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if FileExists(ExpandConstant('{app}\FileQlick.runtimeconfig.json')) then
    Result := ExpandConstant('{cm:LegacyInstall}');
end;

; Build using tools/Package-Windows-Update.py.
[Setup]
AppName=Saber Trials Update
AppVersion={#TargetVersion}
DefaultDirName={src}
DisableDirPage=no
DirExistsWarning=no
Uninstallable=no
CreateUninstallRegKey=no
UsePreviousAppDir=no
ArchitecturesAllowed=x64compatible
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=commandline
CloseApplications=no
RestartApplications=no
SetupMutex=SaberTrialsWindowsUpdateSetup
SetupIconFile={#BrandIcon}
OutputBaseFilename=SaberTrials-Windows-Update
Compression=lzma2/fast
SolidCompression=no
WizardStyle=modern

[Files]
#include FileList

[Run]
Filename: "{app}\SaberTrials.x86_64.exe"; WorkingDir: "{app}"; Flags: nowait runasoriginaluser; Check: ShouldRelaunch

[Code]
function OpenProcess(Access: LongWord; Inherit: Boolean; PID: LongWord): THandle;
  external 'OpenProcess@kernel32.dll stdcall';
function WaitForSingleObject(Handle: THandle; Timeout: LongWord): LongWord;
  external 'WaitForSingleObject@kernel32.dll stdcall';
function CloseHandle(Handle: THandle): Boolean;
  external 'CloseHandle@kernel32.dll stdcall';

function ShouldRelaunch: Boolean;
begin
  Result := ExpandConstant('{param:STRELAUNCH|0}') = '1';
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Engine: AnsiString;
  Parts: TArrayOfString;
  I, PID: Integer;
  Parent: THandle;
  Folder: String;
begin
  Folder := AddBackslash(WizardDirValue);
  Result := 'Choose an existing Jedi Academy GameData folder with Saber Trials installed.';
  for I := 0 to 3 do
    if not FileExists(Folder + 'base\assets' + IntToStr(I) + '.pk3') then Exit;
  if not LoadStringFromFile(Folder + 'SaberTrials\client\SaberTrials.x86_64.exe', Engine) then Exit;
  Result := 'This update requires Saber Trials {#SourceVersions}. Your existing files were kept.';
  Parts := StringSplit('{#SourceVersions}', [','], stExcludeEmpty);
  for I := 0 to GetArrayLength(Parts) - 1 do
    if Pos(AnsiString('Saber Trials Windows beta-' + Trim(Parts[I]) + #10), Engine) > 0 then
      Result := '';
  if Result <> '' then Exit;
  PID := StrToIntDef(ExpandConstant('{param:STWAITPID|0}'), 0);
  if PID > 0 then begin
    Parent := OpenProcess($100000, False, PID);
    if Parent <> 0 then begin
      if WaitForSingleObject(Parent, 30000) <> 0 then
        Result := 'The launcher is still open. Close it and try again.';
      CloseHandle(Parent);
    end;
  end;
end;

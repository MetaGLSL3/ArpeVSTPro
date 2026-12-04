[Setup]
AppId={{8F3C2A61-5B7E-4D19-9C44-2E6A1B0D7F53}
AppName=ArpeVST Pro
AppVersion=2.0.0
AppPublisher=Patrick JAILLET - MetaGLSL
AppCopyright=Copyright (c) 2026 Patrick JAILLET - MetaGLSL
DefaultDirName={autopf}\MetaGLSL\ArpeVST Pro
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE
OutputDir=..\dist
OutputBaseFilename=ArpeVSTPro-2.0.0-Setup
SetupIconFile=Art\icon.ico
UninstallDisplayIcon={app}\ArpeVST Pro.exe
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.14393
PrivilegesRequired=admin
WizardStyle=modern slate hidebevels
WizardBackImageFile=Art\back.png
WizardImageFile=Art\side.png
WizardSmallImageFile=Art\small.png
DisableWelcomePage=no
UsedUserAreasWarning=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Full installation"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plug-in"; Types: full custom
Name: "standalone"; Description: "Standalone application"; Types: full custom

[Files]
Source: "..\build\release\ArpeVSTPro_artefacts\Release\VST3\ArpeVST Pro.vst3\*"; DestDir: "{commoncf64}\VST3\ArpeVST Pro.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\build\release\ArpeVSTPro_artefacts\Release\Standalone\ArpeVST Pro.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\NOTICE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\Presets\*.arpepreset"; DestDir: "{commonappdata}\MetaGLSL\ArpeVST Pro\Factory Presets"; Attribs: readonly; Flags: ignoreversion overwritereadonly uninsremovereadonly
Source: "Art\button_*.bmp"; Flags: dontcopy

[Icons]
Name: "{autoprograms}\ArpeVST Pro"; Filename: "{app}\ArpeVST Pro.exe"; Components: standalone

[Code]
var
  BackPlate, NextPlate, CancelPlate: TBitmapImage;

procedure LoadPlate(Plate: TBitmapImage; Name: String);
begin
  ExtractTemporaryFile('button_' + Name + '.bmp');
  Plate.Bitmap.LoadFromFile(ExpandConstant('{tmp}\button_') + Name + '.bmp');
end;

function CreatePlate(Native: TNewButton; Name: String): TBitmapImage;
begin
  Result := TBitmapImage.Create(WizardForm);
  Result.Parent := Native.Parent;
  Result.SetBounds(Native.Left, Native.Top, Native.Width, Native.Height);
  Result.Stretch := True;
  Result.Cursor := crHand;
  LoadPlate(Result, Name);
  Native.Left := -4 * Native.Width;
end;

procedure PlateClick(Sender: TObject);
var
  Native: TNewButton;
begin
  if Sender = BackPlate then
    Native := WizardForm.BackButton
  else if Sender = NextPlate then
    Native := WizardForm.NextButton
  else
    Native := WizardForm.CancelButton;
  if Native.Enabled and Native.Visible then
    Native.OnClick(Native);
end;

procedure InitializeWizard;
begin
  BackPlate := CreatePlate(WizardForm.BackButton, 'back');
  NextPlate := CreatePlate(WizardForm.NextButton, 'next');
  CancelPlate := CreatePlate(WizardForm.CancelButton, 'cancel');
  BackPlate.OnClick := @PlateClick;
  NextPlate.OnClick := @PlateClick;
  CancelPlate.OnClick := @PlateClick;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpReady then
    LoadPlate(NextPlate, 'install')
  else if CurPageID = wpFinished then
    LoadPlate(NextPlate, 'finish')
  else
    LoadPlate(NextPlate, 'next');
  BackPlate.Visible := WizardForm.BackButton.Visible;
  NextPlate.Visible := WizardForm.NextButton.Visible;
  CancelPlate.Visible := WizardForm.CancelButton.Visible;
end;

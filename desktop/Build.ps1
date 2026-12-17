param([switch]$Test)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$fx=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Reference Assemblies\Microsoft\Framework\.NETFramework\v4.8'
if (!(Test-Path "$fx\PresentationFramework.dll")) { throw 'Install the .NET Framework 4.8 targeting pack.' }
$line=dotnet --list-sdks | Select-Object -Last 1
if ($line -notmatch '^(\S+) \[(.+)\]$') { throw 'Install the .NET SDK.' }
$csc=Join-Path $Matches[2] "$($Matches[1])\Roslyn\bincore\csc.dll"
$refs=@('mscorlib','System','System.Core','System.Xaml','WindowsBase','PresentationCore','PresentationFramework','System.Xml','System.Drawing','UIAutomationTypes')
$flags=@('/noconfig','/nostdlib+','/nologo','/langversion:latest','/utf8output','/codepage:65001','/deterministic','/optimize+','/platform:x64')
foreach($name in $refs){$flags+="/r:$fx\$name.dll"}
$build=Join-Path $root 'build'
New-Item -ItemType Directory -Force -Path $build | Out-Null
$files=(Get-ChildItem -LiteralPath $PSScriptRoot -Filter '*.cs').FullName
$flags+="/resource:$PSScriptRoot\Styles.xaml,Styles.xaml"
foreach($image in @('bundle','open')){$flags+="/resource:$root\art\$image.png,$image.png"}
$flags+="/win32manifest:$PSScriptRoot\app.manifest"
$probe=Join-Path $build 'DesktopTests.exe'
if(!(Test-Path -LiteralPath "$root\shitcore.dll")){throw 'Run mingw32-make first.'}
Copy-Item -LiteralPath "$root\shitcore.dll" -Destination "$build\shitcore.dll" -Force
dotnet $csc @flags /target:exe /main:Studio.Checks "/out:$probe" @files "$root\tests\DesktopTests.cs"
if($LASTEXITCODE){throw 'Test build failed.'}
& $probe icon "$build\Studio.ico"
if($LASTEXITCODE){throw 'Icon rendering failed.'}
dotnet $csc @flags /target:winexe /main:Studio.Shell "/win32icon:$build\Studio.ico" "/out:$root\SHIT Studio.exe" @files
if($LASTEXITCODE){throw 'Desktop build failed.'}
if($Test){
    & $probe test $root
    if($LASTEXITCODE){throw 'Desktop tests failed.'}
}

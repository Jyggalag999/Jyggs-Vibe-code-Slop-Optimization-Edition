# Builds NVGXPresetConverter.exe with the C# compiler that comes with Windows (.NET Framework 4.x). Nothing to install.
# The EXE carries resource\NewVegasReloaded.dll.defaults.toml and rules.tsv inside it: rebuild it for every release.
#   pwsh tools\PresetConvert\build.ps1 [-OutDir <dir>]      default: Source Code\ReleasePlain\PresetConvert
param([string]$OutDir)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$root = Split-Path (Split-Path $here)
if (-not $OutDir) { $OutDir = Join-Path $root 'ReleasePlain\PresetConvert' }
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path $csc)) { throw "C# compiler not found: $csc" }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$exe = Join-Path $OutDir 'NVGXPresetConverter.exe'
& $csc /nologo /target:winexe /optimize+ /warn:4 "/out:$exe" `
	"/resource:$(Join-Path $root 'resource\NewVegasReloaded.dll.defaults.toml'),defaults.toml" `
	"/resource:$(Join-Path $here 'rules.tsv'),rules.tsv" `
	"/win32icon:$(Join-Path $here 'NVGXPresetConverter.ico')" `
	"/resource:$(Join-Path $here 'NVGXPresetConverter.ico'),app.ico" `
	"/resource:$(Join-Path $here 'Rye.ttf'),Rye.ttf" `
	"/resource:$(Join-Path $here 'plank.jpg'),plank.jpg" `
	"/resource:$(Join-Path $here 'README.txt'),help.txt" `
	"/resource:$(Join-Path $here 'features.tsv'),features.tsv" `
	/r:System.dll /r:System.Core.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll `
	(Join-Path $here 'Converter.cs') (Join-Path $here 'App.cs') (Join-Path $here 'Theme.cs')
if ($LASTEXITCODE -ne 0) { throw "build failed" }
Copy-Item (Join-Path $here 'README.txt') $OutDir
Get-Item $exe | Select-Object FullName, Length

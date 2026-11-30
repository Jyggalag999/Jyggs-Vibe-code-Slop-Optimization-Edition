# Builds NVR_LUT_Converter.exe (one file, drag-and-drop) into dist\. Needs Python with numpy, Pillow, PyInstaller.
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$work = Join-Path $env:TEMP 'nvr_lut_convert_build'
python -m PyInstaller --noconfirm --onefile --console --name NVR_LUT_Converter `
    --distpath (Join-Path $here 'dist') --workpath $work --specpath $work `
    --exclude-module tkinter --exclude-module matplotlib `
    (Join-Path $here 'nvr_lut_convert.py')
if ($LASTEXITCODE -ne 0) { throw 'PyInstaller failed' }
Get-Item (Join-Path $here 'dist\NVR_LUT_Converter.exe') | Select-Object FullName, Length

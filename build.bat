@echo off

@REM Arguments passed: Project name to build, and deploy location
SET "PROJECT=%~1"
SET "DEPLOY_LOCATION=%~2"

@REM Check arguments validity
if "%PROJECT%" NEQ "NewVegasReloaded" (
    if "%PROJECT%" NEQ "OblivionReloaded" (
        echo "Project %PROJECT% invalid. Use 'NewVegasReloaded' or 'OblivionReloaded'."
        PAUSE
        exit /b %ERRORLEVEL%
    )
)

@REM DLL name: the NewVegasReloaded project builds NVGX.dll (config files and shader folder keep the project name)
SET "NAME=%PROJECT%"
if "%PROJECT%" == "NewVegasReloaded" SET "NAME=NVGX"

@REM build project (NVGX also builds NVGXCompat, a solution dependency)
msbuild -target:%PROJECT% /property:Configuration=Release /property:Platform=x86 -m

if %ERRORLEVEL% NEQ 0 (
    echo Build has failed. Deploy aborted.
    PAUSE
    exit /b %ERRORLEVEL%
)

@REM Cleanup in case of previous build
rmdir "build" /s /q

if "%PROJECT%" == "NewVegasReloaded" (
    SET "FOLDER=nvse"
)
if "%PROJECT%" == "OblivionReloaded" (
    SET "FOLDER=obse"
)

@REM Copy dll & pdb
xcopy "%PROJECT%\Release\%NAME%.dll" "build\%PROJECT%\%FOLDER%\Plugins\" /y /d
xcopy "%PROJECT%\Release\%NAME%.pdb" "build\%PROJECT%\%FOLDER%\Plugins\" /y /d
if "%PROJECT%" == "NewVegasReloaded" xcopy "NVGXCompat\Release\NewVegasReloaded.dll" "build\%PROJECT%\%FOLDER%\Plugins\" /y /d

@REM Copy config
xcopy "resource\%PROJECT%.dll.config" "build\%PROJECT%\%FOLDER%\Plugins\" /y /d
xcopy "resource\%PROJECT%.dll.defaults.toml" "build\%PROJECT%\%FOLDER%\Plugins\" /y /d
@REM NVGX ships no user toml: it would override the user's or a preset mod's NewVegasReloaded.dll.toml
if "%PROJECT%" == "OblivionReloaded" echo F|xcopy "resource\%PROJECT%.dll.defaults.toml" "build\%PROJECT%\%FOLDER%\Plugins\%PROJECT%.dll.toml" /y /d

@REM Copy Shaders
set GAME=%PROJECT:Reloaded=""%
robocopy /mir .\src\hlsl\%GAME%\Shaders .\build\%PROJECT%\Shaders\%PROJECT%\Shaders
robocopy /mir .\src\hlsl\%GAME%\Effects .\build\%PROJECT%\Shaders\%PROJECT%\Effects

@REM Copy Textures
robocopy /mir .\resource\Textures\ .\build\%PROJECT%\Textures\

if "%PROJECT%" == "NewVegasReloaded" (
    @REM Snow footstep sounds (Data\Sound\fx\NVR\...)
    robocopy /mir .\resource\Sound\ .\build\%PROJECT%\Sound\
    @REM Lightning bolt textures and tables (Data\Lightning\)
    robocopy /mir .\resource\Lightning\ .\build\%PROJECT%\Lightning\
    @REM Licence of the embedded Rye font
    echo F|xcopy "lib\fonts\Rye-OFL.txt" "build\%PROJECT%\OFL.txt" /y /d
    @REM Material list, read next to the DLL
    xcopy "resource\%PROJECT%.dll.materials.txt" "build\%PROJECT%\%FOLDER%\Plugins\" /y /d
    @REM Optional presets: not loaded from here, the user copies one into their presets folder
    robocopy /mir .\resource\Presets\ ".\build\%PROJECT%\NVGX Optional Presets\"
)

@REM Copy to deploy if 2nd arg was passed
if "%DEPLOY_LOCATION%" NEQ "" (
    echo deploying to "%DEPLOY_LOCATION%"
    robocopy /mir "build\%PROJECT%\." "%DEPLOY_LOCATION%"
) else (
    echo "No deploy stage."
)

PAUSE

@REM handle Robocopy weird error codes
if (%ERRORLEVEL% LSS 8) exit /b 0
exit /b %ERRORLEVEL%

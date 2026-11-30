@echo off
setlocal EnableExtensions
rem Builds the ShadowGodsArt content plugin outside the repository (Game/Docs/art-pipeline.md).
rem
rem   build_art.bat [art root]
rem
rem   Art root: first argument, else %SHADOWGODS_ART_ROOT%, else J:\ShadowGodsArt.
rem   Engine:   %UE_ROOT%, else J:\EpicGames\UE_5.8.
rem   Expects the generated textures in <art root>\Source\Textures (generate_textures.py).
rem
rem   The import runs in a throwaway builder project under <art root>\Builder, so it never touches
rem   the game project (an open editor is fine). Afterwards, mount the plugin for the game with
rem       setx UE_ADDITIONAL_PLUGIN_PATHS "<art root>\Plugins"
rem   and restart the editor.

set "ART_ROOT=%~1"
if "%ART_ROOT%"=="" set "ART_ROOT=%SHADOWGODS_ART_ROOT%"
if "%ART_ROOT%"=="" set "ART_ROOT=J:\ShadowGodsArt"
if "%UE_ROOT%"=="" set "UE_ROOT=J:\EpicGames\UE_5.8"

set "TOOLS=%~dp0"
rem The "meshes" step runs SGDE's importer (reads <art root>\Source\Design\Meshes\manifest.json).
set "SHADOWGODS_SGDE_IMPORT=%TOOLS%..\shadow-god-design-engine\ue\import_meshes.py"
set "PLUGIN_DIR=%ART_ROOT%\Plugins\ShadowGodsArt"
set "BUILDER_DIR=%ART_ROOT%\Builder"
set "BUILDER=%BUILDER_DIR%\ArtBuilder.uproject"
set "MANNEQUIN_SRC=%UE_ROOT%\Templates\TemplateResources\High\Characters\Content\Mannequins"
set "MANNEQUIN_STAGE=%BUILDER_DIR%\Content\Characters\Mannequins"

if not exist "%PLUGIN_DIR%\Content" mkdir "%PLUGIN_DIR%\Content"
if not exist "%PLUGIN_DIR%\ShadowGodsArt.uplugin" copy /y "%TOOLS%ShadowGodsArt.uplugin" "%PLUGIN_DIR%\ShadowGodsArt.uplugin" >nul
if not exist "%BUILDER_DIR%\Content" mkdir "%BUILDER_DIR%\Content"
if not exist "%BUILDER%" (
    > "%BUILDER%" echo {"FileVersion": 3, "EngineAssociation": "", "Category": "", "Description": "Throwaway project that builds the ShadowGodsArt plugin.", "Modules": [], "Plugins": [{"Name": "PythonScriptPlugin", "Enabled": true}, {"Name": "EditorScriptingUtilities", "Enabled": true}]}
)

rem The mannequin is moved into the plugin by import_art.py; stage it under the builder's /Game first
rem so its internal references resolve during the move.
if not exist "%PLUGIN_DIR%\Content\Characters\Mannequins\Meshes\SKM_Manny_Simple.uasset" (
    if not exist "%MANNEQUIN_SRC%" (echo build_art: engine mannequin not found: %MANNEQUIN_SRC% & exit /b 1)
    robocopy "%MANNEQUIN_SRC%" "%MANNEQUIN_STAGE%" /E /NFL /NDL /NJH /NJS /NP >nul
)

set "UE_ADDITIONAL_PLUGIN_PATHS=%ART_ROOT%\Plugins;%UE_ADDITIONAL_PLUGIN_PATHS%"
set "SHADOWGODS_ART_ROOT=%ART_ROOT%"
if "%UE-LocalDataCachePath%"=="" set "UE-LocalDataCachePath=J:\UEDDC"

"%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%BUILDER%" -run=pythonscript -script="%TOOLS%import_art.py" -unattended -nullrhi -nosplash -nop4 -log=build_art.log
set "RESULT=%ERRORLEVEL%"

rem Only redirectors are left in the staging folder after the move.
if exist "%PLUGIN_DIR%\Content\Characters\Mannequins\Meshes\SKM_Manny_Simple.uasset" (
    if exist "%BUILDER_DIR%\Content\Characters" rmdir /s /q "%BUILDER_DIR%\Content\Characters"
)

findstr /c:"[ShadowGodsArt] done" "%BUILDER_DIR%\Saved\Logs\build_art.log" >nul
if errorlevel 1 (echo build_art: FAILED - see %BUILDER_DIR%\Saved\Logs\build_art.log & exit /b 1)
echo build_art: OK - plugin at %PLUGIN_DIR%
exit /b %RESULT%

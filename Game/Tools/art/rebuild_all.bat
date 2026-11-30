@echo off
setlocal EnableExtensions EnableDelayedExpansion
rem Rebuilds the ShadowGodsArt plugin after the 2026-11 texture recalibration and material upgrade
rem (Game/Docs/art-pipeline.md, "Rebuilding the plugin after the 2026-11 recalibration").
rem
rem   rebuild_all.bat [art root]
rem
rem   Art root: first argument, else %SHADOWGODS_ART_ROOT%, else J:\ShadowGodsArt.
rem   Engine:   %UE_ROOT%, else J:\EpicGames\UE_5.8.
rem
rem   1. Refuses to start while an Unreal editor is running (-game runs are allowed) or while
rem      another art build or probe uses the builder project.
rem   2. Stages Game\Tools\art and Game\Tools\shadow-god-design-engine (next to this script) into
rem      <art root>\Tools-staging.
rem   3. Backs up the plugin and the SGDE manifest and airship meshes, once, into
rem      <art root>\Backups\ShadowGodsArt-before-2026-11 (SG_REBUILD_SKIP_BACKUP=1 skips it).
rem   4. In WSL: rebuilds the Kittiwake (its wale band is the new Paint_NavyWale family) and
rem      refreshes the SGDE manifest's material hints (SG_REBUILD_SKIP_SGDE=1 skips it, when both
rem      commands were run by hand).
rem   5. build_art.bat with SHADOWGODS_ART_STEPS=textures,sky,world,meshes and SGDE_FORCE_REIMPORT=recal-2026-11 (a re-run resumes an interrupted import).
rem   6. probe_materials.py, read-only, and its verdict.
rem
rem   Takes about 1.5 to 2 hours, most of it the forced re-import of every SGDE mesh.

set "ART_ROOT=%~1"
if "%ART_ROOT%"=="" set "ART_ROOT=%SHADOWGODS_ART_ROOT%"
if "%ART_ROOT%"=="" set "ART_ROOT=J:\ShadowGodsArt"
if "%UE_ROOT%"=="" set "UE_ROOT=J:\EpicGames\UE_5.8"
for %%I in ("%~dp0..") do set "TOOLS_SRC=%%~fI"
set "STAGE=%ART_ROOT%\Tools-staging"
set "PLUGIN_DIR=%ART_ROOT%\Plugins\ShadowGodsArt"
set "BUILDER=%ART_ROOT%\Builder\ArtBuilder.uproject"
set "LOGS=%ART_ROOT%\Builder\Saved\Logs"
set "BACKUP=%ART_ROOT%\Backups\ShadowGodsArt-before-2026-11"
set "MESHES=%ART_ROOT%\Source\Design\Meshes"
echo rebuild_all: started %date% %time%

rem --- 1. nothing may hold the plugin ---------------------------------------------------------
where wmic >nul 2>nul
if errorlevel 1 (
    echo rebuild_all: wmic is not available, so open editors cannot be checked. Close every Unreal editor and art build, then set SG_REBUILD_NO_PROCESS_CHECK=1.
    if not "%SG_REBUILD_NO_PROCESS_CHECK%"=="1" exit /b 1
) else (
    wmic process where "name='UnrealEditor.exe'" get commandline 2>nul | findstr /i "UnrealEditor.exe" | findstr /i /v /c:" -game" >nul
    if not errorlevel 1 (
        echo rebuild_all: an Unreal editor is running. Close every editor first: one with the plugin mounted keeps M_SG_Surface, M_SG_Kit and the instances locked, and their saves fail.
        wmic process where "name='UnrealEditor.exe'" get commandline 2>nul | findstr /i "UnrealEditor.exe" | findstr /i /v /c:" -game"
        exit /b 1
    )
    wmic process where "name='UnrealEditor-Cmd.exe'" get commandline 2>nul | findstr /i "ArtBuilder" >nul
    if not errorlevel 1 (
        echo rebuild_all: another art build or probe is running on the builder project; wait for it.
        exit /b 1
    )
    wmic process where "name='UnrealEditor.exe'" get commandline 2>nul | findstr /i /c:" -game" | findstr /i /v /c:"-nullrhi" >nul
    if not errorlevel 1 echo rebuild_all: note - a rendered -game run is up; it streams the plugin's textures, and a texture it holds open can fail to save. Let it finish if it is not needed.
)

rem --- 2. stage the tools -------------------------------------------------------------------
if /i "%TOOLS_SRC%"=="%STAGE%" (
    echo rebuild_all: running from the staging folder; not re-staged
) else (
    for %%D in (art shadow-god-design-engine) do (
        robocopy "%TOOLS_SRC%\%%D" "%STAGE%\%%D" /MIR /XD __pycache__ .pytest_cache /NFL /NDL /NJH /NJS /NP >nul
        if errorlevel 8 (echo rebuild_all: staging %%D failed & exit /b 1)
    )
    echo rebuild_all: staged %TOOLS_SRC% into %STAGE%
)
for %%F in (import_art.py material_layers.py shared_maps.py probe_materials.py build_art.bat) do (
    if not exist "%STAGE%\art\%%F" (echo rebuild_all: %STAGE%\art\%%F missing & exit /b 1)
)

rem --- 3. backup ----------------------------------------------------------------------------
if "%SG_REBUILD_SKIP_BACKUP%"=="1" (
    echo rebuild_all: backup skipped
) else if exist "%BACKUP%\ShadowGodsArt\ShadowGodsArt.uplugin" (
    echo rebuild_all: backup already in %BACKUP%; kept as it is
) else (
    echo rebuild_all: backing up the plugin to %BACKUP% ...
    robocopy "%PLUGIN_DIR%" "%BACKUP%\ShadowGodsArt" /E /NFL /NDL /NJH /NJS /NP >nul
    if errorlevel 8 (echo rebuild_all: plugin backup failed & exit /b 1)
    robocopy "%MESHES%\Airships" "%BACKUP%\Design\Meshes\Airships" /E /NFL /NDL /NJH /NJS /NP >nul
    if errorlevel 8 (echo rebuild_all: airship mesh backup failed & exit /b 1)
    copy /y "%MESHES%\manifest.json" "%BACKUP%\Design\Meshes\manifest.json" >nul
    if errorlevel 1 (echo rebuild_all: manifest backup failed & exit /b 1)
)

rem --- 4. SGDE: the Kittiwake and the manifest's material hints (WSL Python with numpy) -------------
if "%SG_REBUILD_SKIP_SGDE%"=="1" (
    echo rebuild_all: SGDE steps skipped
) else (
    where wsl >nul 2>nul
    if errorlevel 1 (echo rebuild_all: wsl.exe not found; run the two sgde commands of art-pipeline.md by hand, then set SG_REBUILD_SKIP_SGDE=1 & exit /b 1)
    set "WSLENV=SHADOWGODS_ART_ROOT"
    set "SHADOWGODS_ART_ROOT=%ART_ROOT%"
    wsl.exe --cd "%STAGE%\shadow-god-design-engine" bash -ic "python3 -m sgde build specs/airships/airship_kittiwake.json"
    if errorlevel 1 (echo rebuild_all: sgde build of the Kittiwake failed & exit /b 1)
    wsl.exe --cd "%STAGE%\shadow-god-design-engine" bash -ic "python3 -m sgde hints"
    if errorlevel 1 (echo rebuild_all: sgde hints failed & exit /b 1)
)

rem --- 5. the plugin ------------------------------------------------------------------------
set "SHADOWGODS_ART_STEPS=textures,sky,world,meshes"
set "SGDE_FORCE_REIMPORT=recal-2026-11"
echo rebuild_all: build_art.bat, steps %SHADOWGODS_ART_STEPS%, every SGDE mesh re-imported ... %time%
call "%STAGE%\art\build_art.bat" "%ART_ROOT%"
if errorlevel 1 (echo rebuild_all: the plugin build FAILED - see %LOGS%\build_art.log; roll back from %BACKUP% as art-pipeline.md says & exit /b 1)
findstr /i /l /c:"failed to compile" /c:"static switch overrides failed" "%LOGS%\build_art.log"
if not errorlevel 1 echo rebuild_all: WARNING - the lines above came from build_art.log; check them before using the plugin
set "SHADOWGODS_ART_STEPS="
set "SGDE_FORCE_REIMPORT="

rem --- 6. probe -----------------------------------------------------------------------------
echo rebuild_all: probing ... %time%
set "UE_ADDITIONAL_PLUGIN_PATHS=%ART_ROOT%\Plugins"
if "%UE-LocalDataCachePath%"=="" set "UE-LocalDataCachePath=J:\UEDDC"
"%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%BUILDER%" -run=pythonscript -script="%STAGE%\art\probe_materials.py" -unattended -nullrhi -nosplash -nop4 -log=probe_materials.log
findstr /l /c:"[probe]" "%LOGS%\probe_materials.log"
findstr /l /c:"[probe] RESULT: OK" "%LOGS%\probe_materials.log" >nul
if errorlevel 1 (echo rebuild_all: the probe found problems - see %LOGS%\probe_materials.log & exit /b 1)
echo rebuild_all: OK %date% %time%. Next: build the game (editor target) in every copy you run, then take the -SGArtReview shots (art-pipeline.md).
exit /b 0

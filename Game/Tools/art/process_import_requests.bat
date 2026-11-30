@echo off
setlocal EnableExtensions EnableDelayedExpansion
rem Runs the Unreal mesh import that the Control Plane's Design Engine tab requested
rem ("Request import into game"; see ControlPlane/README.md, "Design Engine tab").
rem
rem   process_import_requests.bat [art root]
rem
rem   Art root:  first argument, else %SHADOWGODS_ART_ROOT%, else J:\ShadowGodsArt.
rem   Requests:  %SGDE_IMPORT_REQUESTS_DIR%, else <art root>\Source\Design\import-requests.
rem
rem   When pending\ holds at least one request, every request there moves to running\, build_art.bat
rem   runs once with SHADOWGODS_ART_STEPS=meshes (it imports every manifest asset whose .glb changed,
rem   so one run serves all pending requests), and the requests move to done\ or failed\.
rem   A request's content is never read: the file is a trigger plus a note for people.
rem   Set SGDE_IMPORT_DRY_RUN=1 to move the files without starting Unreal. Run one copy at a time.

set "ART_ROOT=%~1"
if "%ART_ROOT%"=="" set "ART_ROOT=%SHADOWGODS_ART_ROOT%"
if "%ART_ROOT%"=="" set "ART_ROOT=J:\ShadowGodsArt"
set "REQUESTS=%SGDE_IMPORT_REQUESTS_DIR%"
if "%REQUESTS%"=="" set "REQUESTS=%ART_ROOT%\Source\Design\import-requests"

if not exist "%REQUESTS%\pending\*.json" (
    echo process_import_requests: no pending requests in %REQUESTS%\pending
    exit /b 0
)
for %%D in (running done failed) do if not exist "%REQUESTS%\%%D" mkdir "%REQUESTS%\%%D"

rem Claim the requests present now; any written meanwhile wait for the next run.
set "COUNT=0"
for %%F in ("%REQUESTS%\pending\*.json") do (
    move /y "%%~fF" "%REQUESTS%\running\" >nul && set /a COUNT+=1
)
echo process_import_requests: !COUNT! request(s) claimed

if "%SGDE_IMPORT_DRY_RUN%"=="1" (
    echo process_import_requests: dry run, Unreal not started
    set "RESULT=0"
) else (
    set "SHADOWGODS_ART_STEPS=meshes"
    call "%~dp0build_art.bat" "%ART_ROOT%"
    set "RESULT=!ERRORLEVEL!"
)

if "%RESULT%"=="0" (set "OUTCOME=done") else (set "OUTCOME=failed")
for %%F in ("%REQUESTS%\running\*.json") do move /y "%%~fF" "%REQUESTS%\%OUTCOME%\" >nul
echo process_import_requests: import %OUTCOME% (exit %RESULT%)
exit /b %RESULT%

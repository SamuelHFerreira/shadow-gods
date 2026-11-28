@echo off
rem Runs every ShadowGods.* automation test headless and exits with the result.
rem Usage (from Game\): Tools\run_tests.bat "C:\Program Files\Epic Games\UE_5.8"
if "%~1"=="" (
  echo Usage: %~nx0 ^<UE 5.8 install root^>
  exit /b 2
)
set PROJECT=%~dp0..\ShadowGods.uproject
"%~1\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJECT%" -ExecCmds="Automation RunTests ShadowGods; Quit" -TestExit="Automation Test Queue Empty" -unattended -nullrhi -nosound -nosplash -nop4 -log=ShadowGodsTests.log -ReportExportPath="%~dp0..\Saved\TestReport"
exit /b %ERRORLEVEL%

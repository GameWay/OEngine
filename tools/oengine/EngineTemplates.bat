@echo off
setlocal
rem OEngine export templates with a double click, no PowerShell console needed.
rem They are installed to %APPDATA%\Godot\export_templates\<version>\, where Godot looks
rem for them; without them the project export fails with "No export template found".
rem The build and the install are done by Godot.ps1 -Action InstallTemplates.
rem Usage: EngineTemplates.bat [jobs]   e.g. EngineTemplates.bat 16
set "JOBS=%~1"
if "%JOBS%"=="" set "JOBS=8"

rem Repository root: two levels above this script.
pushd "%~dp0..\.." || (echo Repository root not found & pause & exit /b 1)
git log -1 --format="Commit: %%h %%s"
powershell -NoProfile -ExecutionPolicy Bypass -File "tools\oengine\Godot.ps1" -Action InstallTemplates -Jobs %JOBS%
set "CODE=%ERRORLEVEL%"
popd

if not "%CODE%"=="0" (
    echo Build FAILED, exit code %CODE%.
) else (
    echo Done.
)
pause
exit /b %CODE%

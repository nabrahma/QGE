@echo off
rem Opens the editor. A folder dropped on this file opens as a project.
if exist "%~dp0build\qge.exe" goto start
echo Building QGE first. This happens once and takes a few minutes.
call "%~dp0check.cmd" fast
if exist "%~dp0build\qge.exe" goto start
echo.
echo QGE could not be built. The lines above say why.
pause
exit /b 1
:start
if "%~1"=="" (start "" "%~dp0build\qge.exe" edit) else (start "" "%~dp0build\qge.exe" edit "%~1")

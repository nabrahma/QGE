@echo off
rem Thin wrapper around tools\check.py.
where py >nul 2>nul && goto launcher
python "%~dp0tools\check.py" %*
exit /b %errorlevel%
:launcher
py -3 "%~dp0tools\check.py" %*
exit /b %errorlevel%

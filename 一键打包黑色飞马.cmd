@echo off
setlocal
chcp 65001 >nul
py -3 -X utf8 -B -u "%~dp0tools\build-standalone.py"
set "status=%ERRORLEVEL%"
if /i "%~1"=="--batch" exit /b %status%
if "%status%"=="0" start "" explorer.exe "%~dp0out\standalone"
pause
exit /b %status%

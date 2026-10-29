@echo off
setlocal
cd /d "%~dp0"
set "PATH=%SystemRoot%\System32\Npcap;%PATH%"
if not exist "%SystemRoot%\System32\Npcap\wpcap.dll" if not exist "%SystemRoot%\System32\wpcap.dll" (
  echo Please install Npcap first: https://npcap.com/#download
  pause
  exit /b 1
)
start "" /wait "%~dp0LiDAR_DataACQ.exe"
exit /b %errorlevel%

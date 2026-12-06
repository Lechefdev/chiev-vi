@echo off
rem Double-click to install or update Chiev VI (larp and Darner). "Install-Chiev-VI.cmd check" says what is installed.
setlocal
set "ACTION=install"
if /i "%~1"=="check" set "ACTION=check"
if not exist "%~dp0installer\Chiev-VI-Installer.ps1" (
  echo The installer files are missing. Unzip the WHOLE zip first ^(right click ^> Extract All^),
  echo then double-click Install-Chiev-VI.cmd in the unzipped folder.
  pause
  exit /b 1
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -STA -File "%~dp0installer\Chiev-VI-Installer.ps1" -Action %ACTION%

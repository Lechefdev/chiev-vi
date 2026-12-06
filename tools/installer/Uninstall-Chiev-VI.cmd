@echo off
rem Double-click to take Chiev VI out (your Chiev VI settings and logs stay in <game>\shvi).
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -STA -File "%~dp0installer\Chiev-VI-Installer.ps1" -Action uninstall

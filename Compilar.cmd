@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoProfile -File "%~dp0Compilar.ps1"
if errorlevel 1 echo No se pudo completar la compilacion. Consulta LEEME.txt.
pause

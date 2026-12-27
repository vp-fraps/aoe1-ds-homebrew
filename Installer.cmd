@echo off
setlocal
cd /d "%~dp0"
python -B installer.py "%~1"
if errorlevel 1 echo Echec de la preparation. Consulter le README.md.
pause

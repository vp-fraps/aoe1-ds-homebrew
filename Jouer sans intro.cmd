@echo off
setlocal
cd /d "%~dp0"
if exist ".venv\Scripts\python.exe" set "PATH=%CD%\.venv\Scripts;%PATH%"
if not exist "AoE1DS.nds" goto setup
if not exist ".local\py\libretro" goto setup
if not exist ".local\melon" goto setup
start "" pythonw.exe -B "jouer_pc.py" --sans-intro
exit /b
:setup
echo Lancez Installer.cmd avec votre copie du jeu. Consultez README.md.
pause

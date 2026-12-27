@echo off
setlocal
cd /d "%~dp0"
if exist ".venv\Scripts\python.exe" set "PATH=%CD%\.venv\Scripts;%PATH%"
if "%~1"=="" (
    echo Glisser votre ZIP de Age of Empires Gold sur ce raccourci.
) else (
    python -B importer_jeu.py "%~1"
)
pause

@echo off
setlocal
cd /d "%~dp0"
if not exist ".venv\Scripts\python.exe" (
    python -m venv .venv
    if errorlevel 1 goto fail
)
if not exist ".venv\fliptok-ready" (
    ".venv\Scripts\python.exe" -m pip install -r requirements.txt
    if errorlevel 1 goto fail
    type nul > ".venv\fliptok-ready"
)
start "" ".venv\Scripts\pythonw.exe" "tiktok_server_gui.py"
exit /b 0
:fail
echo Nie udalo sie przygotowac programu. Sprawdz instalacje Pythona i dostep do internetu.
pause
exit /b 1

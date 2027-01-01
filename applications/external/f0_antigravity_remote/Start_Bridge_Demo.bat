@echo off
chcp 65001 >nul
title Antigravity Flipper Bridge (Demo)

cd /d "%~dp0"

set "PY="
where python3 >nul 2>nul && set "PY=python3"
if not defined PY where python >nul 2>nul && set "PY=python"
if not defined PY (
    echo [!] Python wurde nicht gefunden. Bitte Python 3 installieren.
    pause
    exit /b 1
)

%PY% -c "import serial" >nul 2>nul
if errorlevel 1 (
    echo Installiere pyserial...
    %PY% -m pip install --quiet pyserial
)

%PY% "%~dp0companion\antigravity_flipper_bridge.py" --demo
pause

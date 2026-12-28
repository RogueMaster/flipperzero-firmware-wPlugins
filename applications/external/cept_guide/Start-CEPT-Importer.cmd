@echo off
setlocal
set "PYTHONHOME="
set "PYTHONPATH="
set "CEPT_PYTHON=%~dp0.venv\Scripts\python.exe"

if not exist "%CEPT_PYTHON%" (
    echo Richte .venv fuer den CEPT-Importer ein ...
    python -m venv "%~dp0.venv"
    if errorlevel 1 py -3 -m venv "%~dp0.venv"
    if errorlevel 1 goto setup_error
)

"%CEPT_PYTHON%" -c "import sys; sys.exit(sys.prefix == sys.base_prefix or sys.version_info < (3, 10))"
if errorlevel 1 goto setup_error
"%CEPT_PYTHON%" -c "import pdfplumber" >nul 2>&1
if errorlevel 1 (
    "%CEPT_PYTHON%" -m pip --version >nul 2>&1
    if errorlevel 1 (
        "%CEPT_PYTHON%" -m ensurepip
        if errorlevel 1 goto setup_error
    )
    "%CEPT_PYTHON%" -m pip --require-virtualenv install -r "%~dp0tools\requirements.txt"
    if errorlevel 1 goto setup_error
)

if not "%~1"=="" goto command_line
"%CEPT_PYTHON%" -c "import tkinter"
if errorlevel 1 goto setup_error
start "" "%~dp0.venv\Scripts\pythonw.exe" "%~dp0tools\import_cept.py"
if errorlevel 1 goto setup_error
exit /b 0

:command_line
"%CEPT_PYTHON%" "%~dp0tools\import_cept.py" %*
exit /b %errorlevel%

:setup_error
echo CEPT-Importer konnte die lokale .venv nicht einrichten oder starten.
echo Benoetigt wird Python 3.10 oder neuer mit Tcl/Tk.
if "%~1"=="" pause
exit /b 1

@echo off
setlocal
cd /d "%~dp0"
where py.exe >nul 2>nul
if errorlevel 1 goto try_python
py -3 private_pair.py
goto finished
:try_python
where python.exe >nul 2>nul
if errorlevel 1 goto no_python
python private_pair.py
goto finished
:no_python
echo Install Python 3.10 or later to run the private weather operator kit.
:finished
echo.
pause

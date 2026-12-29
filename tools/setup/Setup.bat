@echo off
rem Dynasty Warriors 3 PC port: setup. Makes this folder playable from your own discs (see SETUP.txt).
rem   Double-click it and pick your disc images, or drop them on it: Xbox image first, then the XL image (optional).
rem   Works from any drive and folder: everything is found from where this file is.
setlocal
cd /d "%~dp0"
title Dynasty Warriors 3 PC port - setup
if not exist "python\python.exe" goto missing
if not exist "python\pythonw.exe" goto missing
if not exist "tools\setup\setup.py" goto missing
if not exist "compiler\clang.exe" goto missing
if not "%~1"=="" goto run
start "" "python\pythonw.exe" -s -E "tools\setup\setup_gui.py" "%~dp0."
exit /b 0

:run
if "%~2"=="" goto base
"python\python.exe" -s -E "tools\setup\setup.py" "%~dp0." "%~1" "%~2"
goto result
:base
"python\python.exe" -s -E "tools\setup\setup.py" "%~dp0." "%~1"
:result
echo.
if errorlevel 1 goto stopped
echo Done. Start DW3.exe to play.
pause
exit /b 0
:stopped
echo The setup stopped. Fix what it says above and run it again: it continues where it stopped.
pause
exit /b 1

:missing
echo.
echo   Some of the release's files are not here.
echo.
echo   This usually means Setup.bat was started from inside the zip. Close this window, right-click the zip,
echo   choose "Extract All...", and run Setup.bat in the folder that makes. Any drive and folder name works.
echo.
echo   If you did extract it, extract the whole zip again: your antivirus or the unzip program may have
echo   left files out.
echo.
pause
exit /b 1

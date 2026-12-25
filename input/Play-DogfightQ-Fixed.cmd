@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "OPENMSX_SYSTEM_DATA=%CD%\runtime\share"
set "OPENMSX_HOME=%CD%\play-profile"
set "OPENMSX_USER_DATA=%OPENMSX_HOME%\share"
"runtime\openmsx.exe" -machine Panasonic_FS-A1GT_V9968 -ext geo3d -cart "%CD%\CitadelRun_ThreeOperations.rom"
if errorlevel 1 pause

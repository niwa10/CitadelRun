@echo off
setlocal
cd /d "%~dp0"
if not defined MSXGL_PATH set "MSXGL_PATH=..\.."
"%MSXGL_PATH%\tools\build\Node\node.exe" "%MSXGL_PATH%\engine\script\js\build.js" %*

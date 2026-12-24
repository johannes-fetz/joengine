@ECHO Off
REM Drop files on it (an image, a 3D model, a sound, a map...), or double-click it for the menu
SETLOCAL
TITLE Jo Tools
SET PYTHONDONTWRITEBYTECODE=1
SET TOOL=%~dp0Compiler\COMMON\jo_tools.py
SET PYTHON="%~dp0Compiler\WINDOWS\python\python.exe" -E -s -B
IF NOT EXIST "%~dp0Compiler\WINDOWS\python\python.exe" SET PYTHON=py -3
%PYTHON% "%TOOL%" %*
ECHO.
PAUSE

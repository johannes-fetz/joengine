@ECHO Off
REM Generate the documentation in output\html with the Doxyfile of this folder, make its pages clean for search engines
REM and put the content of output\html in output\doxygen.zip (seo.py)
REM make_documentation.bat          doxygen + seo.py
REM make_documentation.bat seo      seo.py only, on the pages already in output\html
SETLOCAL
TITLE Jo Engine documentation
CD /D "%~dp0"
SET PYTHONDONTWRITEBYTECODE=1
SET PYTHON="%~dp0..\Compiler\WINDOWS\python\python.exe" -E -s -B
IF NOT EXIST "%~dp0..\Compiler\WINDOWS\python\python.exe" SET PYTHON=py -3

IF /I "%~1"=="seo" GOTO seo

SET DOXYGEN=doxygen
WHERE doxygen >NUL 2>&1
IF NOT ERRORLEVEL 1 GOTO run_doxygen
SET DOXYGEN="%ProgramFiles%\doxygen\bin\doxygen.exe"
IF EXIST %DOXYGEN% GOTO run_doxygen
ECHO Doxygen not found: install Doxygen
ECHO or add its bin folder to the PATH.
GOTO end

:run_doxygen
IF EXIST "%~dp0output\html" RMDIR /S /Q "%~dp0output\html"
ECHO Generating the documentation...
%DOXYGEN% Doxyfile
IF ERRORLEVEL 1 (
  ECHO Doxygen failed.
  GOTO end
)

:seo
ECHO.
%PYTHON% "%~dp0seo.py" "%~dp0output\html" "%~dp0output\doxygen.zip"

:end
ECHO.
PAUSE

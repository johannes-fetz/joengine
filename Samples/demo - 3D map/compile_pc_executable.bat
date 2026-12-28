@ECHO Off
CD /D "%~dp0"
"..\..\Compiler\WINDOWS\python\python.exe" -E -s -B "..\..\Compiler\COMMON\jo_pc.py" .

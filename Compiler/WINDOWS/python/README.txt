The Python of the tools of the engine on Windows ("Jo Tools.bat"). Nothing is installed on the computer.

To run a tool alone, from the root of the engine:
    Compiler\WINDOWS\python\python.exe -E -s Compiler\COMMON\jo_model.py

What is in it, reduced to what the tools need:
- Python 3.14.11 (embeddable package, 32 bits): LICENSE.txt
- numpy 2.5.5: Lib\site-packages\numpy-2.5.5.dist-info
- Pillow 13.0.0: Lib\site-packages\pillow-13.0.0.dist-info
- the Microsoft Visual C++ runtime (vcruntime140.dll, msvcp140.dll): LICENSE_vcruntime.txt

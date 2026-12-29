@echo off
cd /d C:\Users\micro\json-format
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cl.exe /EHsc /O2 /Fe:json-format.exe src\main.cpp

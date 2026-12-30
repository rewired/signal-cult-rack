@call "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cl /nologo /O2 /EHsc /std:c++17 /D_CRT_SECURE_NO_WARNINGS spring.cpp
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /std:c++17 /D_CRT_SECURE_NO_WARNINGS /DDUB /Fodub.obj /Fedub.exe spring.cpp

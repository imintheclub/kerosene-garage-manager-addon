@echo off
setlocal
cd /d "%~dp0"
set "K=vendor\Kerosene"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build mkdir build
set "FLAGS=/nologo /O2 /std:c++17 /W4 /wd4324 /EHsc /MT /utf-8 /Gy /Brepro /D_CRT_SECURE_NO_WARNINGS /I%K%\src /I%K%\sdk\vicehook\inc /Fobuild\"
python -B resources.py || exit /b 1
lib /nologo /machine:x64 /def:"%K%\sdk\vicehook\ViceHook.def" /out:build\ViceHook.lib || exit /b 1
set "STORE=build\Storage.obj build\Index.obj build\VehicleRecord.obj"
cl %FLAGS% /MP /c garage\Storage.cpp garage\Index.cpp garage\VehicleRecord.cpp RareRides.cpp "%K%\src\vehmods.cpp" || exit /b 1
link /nologo /DLL build\RareRides.obj build\vehmods.obj %STORE% build\ViceHook.lib /OPT:REF /Brepro /IMPLIB:build\RareRides.lib /OUT:build\RareRides.asi || exit /b 1
if /i not "%1"=="test" exit /b 0
if not exist build\simulation mkdir build\simulation
cl %FLAGS% /MP /c tests.cpp tests\StorageTests.cpp tests\TestHook.cpp tests\BinarySmoke.cpp || exit /b 1
link /nologo build\tests.obj %STORE% /IMPLIB:build\tests.lib /OUT:build\tests.exe || exit /b 1
link /nologo build\StorageTests.obj %STORE% /OUT:build\storage.exe || exit /b 1
link /nologo /DLL build\TestHook.obj /OUT:build\simulation\ViceHook.dll || exit /b 1
link /nologo build\BinarySmoke.obj build\VehicleRecord.obj /OUT:build\simulation\smoke.exe || exit /b 1
build\simulation\smoke.exe || exit /b 1
build\tests.exe || exit /b 1
build\storage.exe %2 || exit /b 1

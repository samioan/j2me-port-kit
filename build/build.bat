@echo off
rem Configure, build and test one configuration of a port with Ninja and MSVC.
rem Usage:  kit\build\build.bat <id>\port [Debug|Release]      Output: <id>\port\build\<config>\
setlocal
set "PORT=%~f1"
if not exist "%PORT%\CMakeLists.txt" (echo usage: build.bat ^<port dir^> [Debug^|Release] & exit /b 2)
call "%~dp0vcvars.bat"
if errorlevel 1 exit /b 1
set "CONFIG=%~2"
if not defined CONFIG set "CONFIG=Debug"
if /I not "%CONFIG%"=="Debug" if /I not "%CONFIG%"=="Release" exit /b 2
rem Extra configure options: set J2PK_CMAKE_ARGS=-DNAME=VALUE ... . When the options differ from the
rem last configure of this build folder the CMake cache is deleted, so a dropped option does not
rem linger in it (objects are kept; Ninja rebuilds what the new flags change).
set "BDIR=%PORT%\build\%CONFIG%"
set "OPTS=-DCMAKE_BUILD_TYPE=%CONFIG% %J2PK_CMAKE_ARGS%"
set "OLDOPTS="
if exist "%BDIR%\j2pk-options.txt" set /p OLDOPTS=<"%BDIR%\j2pk-options.txt"
if exist "%BDIR%\CMakeCache.txt" if not "%OLDOPTS%"=="%OPTS%" (echo build options changed: fresh CMake cache & del /q "%BDIR%\CMakeCache.txt")
cmake -G Ninja -S "%PORT%" -B "%BDIR%" %OPTS%
if errorlevel 1 exit /b 1
>"%BDIR%\j2pk-options.txt" echo %OPTS%
cmake --build "%PORT%\build\%CONFIG%"
if errorlevel 1 exit /b 1
ctest --test-dir "%PORT%\build\%CONFIG%" --output-on-failure
exit /b %errorlevel%

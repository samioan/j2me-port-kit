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
cmake -G Ninja -S "%PORT%" -B "%PORT%\build\%CONFIG%" -DCMAKE_BUILD_TYPE=%CONFIG%
if errorlevel 1 exit /b 1
cmake --build "%PORT%\build\%CONFIG%"
if errorlevel 1 exit /b 1
ctest --test-dir "%PORT%\build\%CONFIG%" --output-on-failure
exit /b %errorlevel%

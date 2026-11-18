@echo off
rem This port's build: kit\build\build.bat [Debug|Release]
call "%~dp0..\..\kit\build\build.bat" "%~dp0." %*
exit /b %errorlevel%

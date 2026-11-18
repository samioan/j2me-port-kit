@echo off
rem This port's package: kit\build\build_dist.bat [version]
call "%~dp0..\..\kit\build\build_dist.bat" "%~dp0." %*
exit /b %errorlevel%

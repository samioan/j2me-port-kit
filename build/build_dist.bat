@echo off
rem The shipping build, and then the folder that gets zipped. Release with the static CRT, so no
rem Visual C++ redistributable is needed; GAME_VERSION is what the launcher prints in its corner and
rem compares with GitHub releases.
rem
rem Usage:  kit\build\build_dist.bat <id>\port [version]
rem Output: <id>\port\dist\  (ready to zip)  and  <id>\port\build-dist\  (objects)
setlocal
set "PORT=%~f1"
if not exist "%PORT%\CMakeLists.txt" (echo usage: build_dist.bat ^<port dir^> [version] & exit /b 2)
call "%~dp0vcvars.bat"
if errorlevel 1 exit /b 1
set "GAME_VER=%~2"
if not defined GAME_VER set "GAME_VER=0.0.0-local"
cmake -G Ninja -S "%PORT%" -B "%PORT%\build-dist" -DCMAKE_BUILD_TYPE=Release -DGAME_VERSION=%GAME_VER%
if errorlevel 1 exit /b 1
cmake --build "%PORT%\build-dist"
if errorlevel 1 exit /b 1
ctest --test-dir "%PORT%\build-dist" --output-on-failure
if errorlevel 1 exit /b 1
rem The layout the launcher expects: itself at the top, the game in bin\. game\ (the player's JAR)
rem and launcher.cfg are created by the launcher on first run, never shipped.
if exist "%PORT%\dist" rmdir /s /q "%PORT%\dist"
cmake --install "%PORT%\build-dist" --prefix "%PORT%\dist"
if errorlevel 1 exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0check_dist.ps1" -Port "%PORT%"
if errorlevel 1 exit /b 1
echo Built %GAME_VER% into %PORT%\dist\ -- zip that folder.
exit /b 0

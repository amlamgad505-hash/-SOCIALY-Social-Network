@echo off
REM ===== SOCIALY build for Windows (no CMake needed) =====
REM Works with MinGW-w64 / MSYS2 (gcc + g++ on PATH)  OR  Visual Studio Build Tools (run from "x64 Native Tools Command Prompt").
setlocal
cd /d "%~dp0"
if not exist build mkdir build

where g++ >nul 2>nul
if %errorlevel%==0 goto :mingw
where cl >nul 2>nul
if %errorlevel%==0 goto :msvc
echo No C++ compiler found.
echo Install MSYS2 (https://www.msys2.org) then run:  pacman -S mingw-w64-ucrt-x86_64-gcc
echo and add C:\msys64\ucrt64\bin to PATH.  Or install Visual Studio Build Tools (C++ workload).
exit /b 1

:mingw
echo [1/4] Compiling SQLite...
if not exist build\sqlite3.o gcc -O2 -DSQLITE_THREADSAFE=1 -c third_party\sqlite3.c -o build\sqlite3.o || goto :fail
echo [2/4] Compiling server...
g++ -std=c++17 -O2 -Wall -Wextra server\main.cpp core\SocialNetwork.cpp build\sqlite3.o -o build\socialy_server.exe -lws2_32 || goto :fail
echo [3/4] Compiling tests + console app...
g++ -std=c++17 -O2 core\SocialNetwork.cpp tests\test_core.cpp -o build\socialy_tests.exe || goto :fail
g++ -std=c++17 -O2 core\SocialNetwork.cpp cli\main_cli.cpp -o build\socialy_cli.exe || goto :fail
goto :test

:msvc
echo [1/4] Compiling SQLite...
if not exist build\sqlite3.obj cl /nologo /O2 /DSQLITE_THREADSAFE=1 /c third_party\sqlite3.c /Fobuild\sqlite3.obj || goto :fail
echo [2/4] Compiling server...
cl /nologo /std:c++17 /EHsc /O2 /utf-8 server\main.cpp core\SocialNetwork.cpp build\sqlite3.obj /Fobuild\ /Fe:build\socialy_server.exe || goto :fail
echo [3/4] Compiling tests + console app...
cl /nologo /std:c++17 /EHsc /O2 /utf-8 core\SocialNetwork.cpp tests\test_core.cpp /Fobuild\ /Fe:build\socialy_tests.exe || goto :fail
cl /nologo /std:c++17 /EHsc /O2 /utf-8 core\SocialNetwork.cpp cli\main_cli.cpp /Fobuild\ /Fe:build\socialy_cli.exe || goto :fail

:test
echo [4/4] Running core tests...
build\socialy_tests.exe || goto :fail
echo.
echo Build OK. Start the website with:  run_windows.bat
exit /b 0

:fail
echo BUILD FAILED
exit /b 1

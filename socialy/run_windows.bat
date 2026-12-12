@echo off
REM Starts SOCIALY on http://localhost:8080   (run from this folder)
REM   run_windows.bat          -> normal start (empty database on first run)
REM   run_windows.bat demo     -> first run only: also creates 8 demo accounts (password: demo1234)
cd /d "%~dp0"
if not exist build\socialy_server.exe (
  echo Server not built yet. Running build_windows.bat first...
  call build_windows.bat || exit /b 1
)
start "" "http://localhost:8080"
if /I "%1"=="demo" (build\socialy_server.exe --demo) else (build\socialy_server.exe)

@echo off
setlocal
cd /d "%~dp0"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release || exit /b 1
cmake --build build --config Release --parallel || exit /b 1
set "app=build\Release\ajazz-configurator.exe"
if not exist "%app%" set "app=build\ajazz-configurator.exe"
where windeployqt >nul 2>nul
if errorlevel 1 (
    echo windeployqt was not found. Run the application with the Qt bin folder on PATH.
    exit /b 0
)
windeployqt --release "%app%"

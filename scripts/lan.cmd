@echo off
setlocal
set "game=%~dp0..\build\win32\Release\CoopDeckbuilder.exe"
if not exist "%game%" set "game=%~dp0..\build\gui\CoopDeckbuilder.exe"
if not exist "%game%" (
    echo Build CoopDeckbuilder first: powershell -File scripts\build.ps1
    pause
    exit /b 1
)
for %%I in ("%game%") do pushd "%%~dpI"
start "" "%game%" --lan
if /I "%~1"=="--pair" start "" "%game%" --lan
popd

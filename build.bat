@echo off
setlocal
if "%~1"=="" ( set "PRESET=dev" ) else ( set "PRESET=%~1" )
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cmake --preset %PRESET%
if errorlevel 1 exit /b 1
cmake --build --preset %PRESET%

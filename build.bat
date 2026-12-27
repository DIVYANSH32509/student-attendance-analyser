@echo off
setlocal

cd /d "%~dp0"

set "GCC=gcc"
where gcc >nul 2>&1
if errorlevel 1 (
    if exist "C:\MinGW\bin\gcc.exe" (
        set "GCC=C:\MinGW\bin\gcc.exe"
    ) else (
        echo Error: gcc was not found in PATH or C:\MinGW\bin\gcc.exe.
        exit /b 1
    )
)

echo Compiling attendance_analyzer.c...
"%GCC%" -g -Wall -Wextra "attendance_analyzer.c" -o "attendance_analyzer.exe"
if errorlevel 1 (
    echo Build failed!
    exit /b 1
)

echo Build succeeded: "%CD%\attendance_analyzer.exe"
exit /b 0

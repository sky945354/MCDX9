@echo off
chcp 65001 >nul
setlocal

rem ============================================================
rem  编译 mcdx9 的 Direct3D 9 原生层
rem  产物: src\main\resources\natives\mcdx9_native.dll
rem
rem  需要:
rem    - JDK 17（提供 jni.h）
rem    - MSYS2 mingw64 的 g++
rem
rem  路径可通过环境变量覆盖，不写死:
rem    set MCDX9_JDK=D:\dev\jdk17
rem    set MINGW=C:\dev\msys64\mingw64\bin
rem ============================================================

if not defined MCDX9_JDK set "MCDX9_JDK=D:\dev\jdk17"
if not defined MINGW set "MINGW=C:\dev\msys64\mingw64\bin"

if not exist "%MCDX9_JDK%\include\jni.h" (
    echo [ERROR] jni.h not found under "%MCDX9_JDK%\include"
    echo         set MCDX9_JDK=your_jdk17_path  then run again
    pause
    exit /b 1
)

if not exist "%MINGW%\g++.exe" (
    echo [ERROR] g++ not found at "%MINGW%\g++.exe"
    echo         set MINGW=your_mingw64_bin  then run again
    pause
    exit /b 1
)

rem 必须把 mingw 加进 PATH，否则 g++ 会静默失败（退出码 1、无输出）
set "PATH=%MINGW%;%PATH%"

set "OUT=%~dp0..\src\main\resources\natives"
if not exist "%OUT%" mkdir "%OUT%"

echo [1/2] compiling mcdx9_native.cpp ...
g++ -O2 -shared -o "%OUT%\mcdx9_native.dll" "%~dp0mcdx9_native.cpp" ^
    -I"%MCDX9_JDK%\include" -I"%MCDX9_JDK%\include\win32" ^
    -ld3d9 -lgdi32 -luser32 -static-libgcc -static-libstdc++

if errorlevel 1 (
    echo.
    echo [ERROR] compile failed
    pause
    exit /b 1
)

echo [2/2] done
dir /b "%OUT%\mcdx9_native.dll"
echo.
echo output: %OUT%\mcdx9_native.dll
pause
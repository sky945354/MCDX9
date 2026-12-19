@echo off
chcp 65001 >nul
setlocal

rem ============================================================
rem  一键构建 mcdx9
rem
rem  干的活:
rem    1. 检查原生 DLL 在不在（不在就提醒你先编译）
rem    2. 跑 gradle build
rem    3. 把新 jar 复制到 mods 目录
rem
rem  路径全部可通过环境变量覆盖:
rem    set MCDX9_JDK=D:\dev\jdk17
rem    set GRADLE=E:\mc_dev\gradle-8.6\bin\gradle.bat
rem    set GRADLE_USER_HOME=E:\mc_dev\.gradle
rem    set MCDX9_MODS=C:\Users\user-op\Desktop\.minecraft\versions\1.20.1-Fabric\mods
rem ============================================================

if not defined MCDX9_JDK set "MCDX9_JDK=D:\dev\jdk17"
if not defined GRADLE set "GRADLE=E:\mc_dev\gradle-8.6\bin\gradle.bat"
if not defined GRADLE_USER_HOME set "GRADLE_USER_HOME=E:\mc_dev\.gradle"
if not defined MCDX9_MODS set "MCDX9_MODS=C:\Users\user-op\Desktop\.minecraft\versions\1.20.1-Fabric\mods"

if not exist "%MCDX9_JDK%\bin\javac.exe" (
    echo [ERROR] JDK not found: "%MCDX9_JDK%"
    echo         set MCDX9_JDK=your_jdk17_path  then run again
    pause
    exit /b 1
)

if not exist "%GRADLE%" (
    echo [ERROR] gradle not found: "%GRADLE%"
    echo         set GRADLE=your_gradle.bat  then run again
    pause
    exit /b 1
)

set "JAVA_HOME=%MCDX9_JDK%"
set "PROJ=%~dp0"

echo [1/3] check native layer ...
if not exist "%PROJ%src\main\resources\natives\mcdx9_native.dll" (
    echo [WARN] mcdx9_native.dll not found.
    echo        run native\build-native.bat first,
    echo        otherwise D3D9 will fail at runtime.
    echo.
)

echo [2/3] gradle build ...
call "%GRADLE%" -p "%PROJ%" -Dorg.gradle.java.home="%JAVA_HOME%" build --no-daemon --console=plain
if errorlevel 1 (
    echo.
    echo [ERROR] build failed
    pause
    exit /b 1
)

echo [3/3] install to mods ...
if exist "%MCDX9_MODS%" (
    for %%f in ("%PROJ%build\libs\mcdx9-*.jar") do (
        copy /Y "%%f" "%MCDX9_MODS%\" >nul
        echo installed: %%~nxf
    )
) else (
    echo [WARN] mods dir not found: "%MCDX9_MODS%"
)

echo.
echo done.
pause
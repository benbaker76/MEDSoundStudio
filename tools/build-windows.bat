@echo off
rem Builds MED SoundStudio with Visual Studio 2022 (x64) and Ninja into build-win\.
rem   tools\build-windows.bat [path\to\slint\install]
rem Without an argument it uses the prebuilt static Slint beside Vortex
rem Tracker 3's checkout when there is one, else CMake fetches and builds
rem Slint (needs Rust).
setlocal
set ROOT=%~dp0..
set SLINT=%~1
if "%SLINT%"=="" if exist "D:\Projects\GitHub\slint\install\v1.19.0\windows-x64-static" set SLINT=D:\Projects\GitHub\slint\install\v1.19.0\windows-x64-static
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set PREFIX=
if not "%SLINT%"=="" set PREFIX=-DCMAKE_PREFIX_PATH=%SLINT%
cmake -G Ninja -S "%ROOT%" -B "%ROOT%\build-win" -DCMAKE_BUILD_TYPE=Release -DMED_BUILD_TESTS=OFF %PREFIX% || exit /b 1
cmake --build "%ROOT%\build-win" --target MED med_help med_demos || exit /b 1
echo.
echo Built: %ROOT%\build-win\app\MED.exe

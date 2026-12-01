@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
if "%~1"=="" (
 echo Usage: build.bat "C:\Qt\6.8.3\msvc2022_64" ["C:\Tools\Xray"]
 exit /b 1
)
set "QT=%~1"
if not exist "%QT%\bin\windeployqt.exe" exit /b 2
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="%QT%" || exit /b 3
cmake --build build --config Release --parallel || exit /b 4
set "PATH=%QT%\bin;%PATH%"
ctest --test-dir build -C Release --output-on-failure || exit /b 5
if not exist dist\MCAT mkdir dist\MCAT
copy /y build\Release\MCAT.exe dist\MCAT\MCAT.exe >nul || exit /b 6
"%QT%\bin\windeployqt.exe" --release --qmldir "%~dp0ui" --no-translations dist\MCAT\MCAT.exe || exit /b 7
if not "%~2"=="" (
 if not exist "%~2\xray.exe" exit /b 8
 if not exist "%~2\wintun.dll" exit /b 8
 if not exist dist\MCAT\core mkdir dist\MCAT\core
 copy /y "%~2\xray.exe" dist\MCAT\core\ >nul || exit /b 8
 copy /y "%~2\wintun.dll" dist\MCAT\core\ >nul || exit /b 8
)
copy /y README.md dist\MCAT\README.md >nul
echo Done: dist\MCAT\MCAT.exe

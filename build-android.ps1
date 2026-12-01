param([Parameter(Mandatory=$true)][string]$QtAndroid, [Parameter(Mandatory=$true)][string]$QtHost, [Parameter(Mandatory=$true)][string]$Sdk, [Parameter(Mandatory=$true)][string]$Ndk)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if (!(Test-Path android/libs/libv2ray.aar)) { throw 'Run fetch-android-core.ps1 first' }
if (!$env:JAVA_HOME) { throw 'Set JAVA_HOME to JDK 17' }
$env:ANDROID_SDK_ROOT = $Sdk
$env:ANDROID_HOME = $Sdk
$env:ANDROID_NDK_ROOT = $Ndk
$qtCmake = Join-Path $QtAndroid 'bin/qt-cmake.bat'
if (!(Test-Path $qtCmake)) { throw 'Qt Android kit not found' }
& $qtCmake -S . -B build-android -G Ninja "-DQT_HOST_PATH=$QtHost" "-DANDROID_SDK_ROOT=$Sdk" "-DANDROID_NDK=$Ndk" '-DANDROID_ABI=arm64-v8a' '-DCMAKE_BUILD_TYPE=Debug' '-DANDROID_PLATFORM=android-26'
if ($LASTEXITCODE) { throw 'Configure failed' }
cmake --build build-android --target apk --parallel
if ($LASTEXITCODE) { throw 'APK build failed' }
Get-ChildItem build-android -Recurse -Filter *.apk | Select-Object FullName, Length

# MCAT

MCAT is a VLESS client for Windows and Android with profile import, automatic route selection, and per-app split tunneling. It does not provide VPN service: bring your own VLESS profile or use a personal HTTPS subscription link from your administrator.

[Download](https://github.com/brokenken/MCAT/releases/latest) · [Features](#features) · [First connection](#first-connection) · [Build from source](#build-from-source) · [Contributing](#contributing)

## Features

- Import `vless://` links from the clipboard, one profile per line. Supported configurations include WebSocket and XHTTP with TLS, and TCP/RAW with REALITY (Vision).
- Select a profile manually or use automatic route selection. TCP checks tell you whether the server is reachable; HTTPS checks test the path through the selected profile.
- Activate personal HTTPS subscriptions without creating an account in the app. Refresh subscription profiles manually; direct endpoint checks and subscription fetches require an explicit action.
- Choose which apps bypass the VPN, or route only selected apps through it. Reconnect for routing changes to take effect.
- **Windows:** TUN, system proxy, and local proxy modes. The system proxy affects only apps that honor system proxy settings. In local proxy mode, configure the apps you want to use it.
- **Android:** VPN through Android's `VpnService`, an **MCAT VPN** tile in Quick Settings, and a foreground notification with live VPN traffic rates and a Disconnect action.

## Installation

Open [GitHub Releases](https://github.com/brokenken/MCAT/releases/latest) and choose an asset:

| Platform | File | How to run it |
| --- | --- | --- |
| Windows x64 | `MCAT-Windows-x64-Setup.exe` | Run the installer (Program Files). TUN requires the installed app and administrator privileges. |
| Windows x64 (portable) | `MCAT-Windows-x64.zip` | Extract the entire archive and run `bin/MCAT.exe` inside the MCAT folder. Keep the executable with its dependencies. Portable mode supports Local/System Proxy, not elevated TUN. |
| Android ARM64 | `MCAT-Android-arm64.apk` | Install the APK and approve the Android VPN prompt on first connection. The VPN on `main` requires **Android 10 or later** (API 29). |

[GitHub Actions artifacts](https://github.com/brokenken/MCAT/actions) are builds from specific commits, not published releases.

## First connection

The labels in parentheses are what you will see in the Russian-language UI.

1. Copy your `vless://` link, open the server selection screen, and choose **Add from clipboard** (`Добавить из буфера обмена`). If you received a personal HTTPS subscription link instead, open **Subscriptions** (`Подписки`), paste it, and select **Activate** (`Активировать`).
2. Pick a profile or choose **Automatic route** (`Автоматический маршрут`). For tunneling on Windows, select **TUN** in **Routing** (`Маршрутизация`). Android uses TUN.
3. Return to the home screen and press the power button. On Android, approve the VPN prompt. On Windows in TUN mode, approve the administrator prompt if shown.
4. Wait for **Connected** (`Подключено`). If the connection is not confirmed, check your profile, then open **Routing → Connection diagnostics** (`Маршрутизация → Диагностика соединения`) or the log. A successful HTTPS check for one route does not establish that all device traffic goes through the VPN.

**Privacy:** Services routed outside the VPN see your regular IP address. This includes traffic sent directly by the **Route Russian services directly** option (`Российские сервисы напрямую`). Auto-reconnect and the optional WFP protection active during a Windows TUN session do not replace a system-wide kill switch. Android Always-on/Lockdown support is experimental (disable split and direct routes for Lockdown). An independent Windows kill switch is not implemented. Android notifications use private native counters; the old metrics HTTP listener is disabled on both platforms. Do not share VLESS links, subscription URLs, keys, or logs containing sensitive information.

### Connection modes and proxy recovery (4.6.1 candidate)

- If Windows has manual proxy, PAC or WPAD settings enabled, MCAT asks before disabling them persistently. Accepted settings are archived, not automatically restored on disconnect. MCAT does not terminate third-party processes or change WinHTTP/group policy.
- TUN and System Proxy can select a free loopback HTTP port if 10809 is occupied; unused SOCKS and metrics ports are ignored. Local Proxy requires HTTP 10809 and SOCKS5 TCP 10808, with username `mcat` and a fresh session password shown on demand in Settings. System Proxy remains unauthenticated for compatibility.
- Android 13+: allow notifications to see live Download/Upload rates and the Disconnect action. With system Always-on enabled, Android may restart the VPN after disconnecting.
- The security candidate requires Windows/Android integration testing before release. See `docs/SECURITY_TEST_MATRIX.md`.

## Technology and project layout

| Area | Stack |
| --- | --- |
| [`src/`](src/) | C++20 and Qt 6.8+ for client logic, profiles, diagnostics, and platform-specific code. |
| [`ui/`](ui/) | Qt Quick, QML, and Qt Quick Controls, with separate Windows and Android shells. |
| Windows | Xray-core and Wintun for TUN mode, DPAPI for local secrets, and Inno Setup for the installer. |
| [`android/`](android/) | Java, Android `VpnService`, Android Keystore, and AndroidLibXrayLite (`libv2ray.aar`). |
| Build and tests | CMake and vcpkg; MSVC 2022 on Windows; Ninja and the Android SDK/NDK for Android; CTest and GitHub Actions for builds and checks. |

## Build from source

Clone `https://github.com/brokenken/MCAT.git` or your fork and run these commands from the repository root.

### Windows x64

Install Git, **Visual Studio 2022 or Build Tools** with C++ support and a Windows SDK, **CMake 3.25+**, and vcpkg. Have **Node.js** on `PATH` for the full test suite (CI uses version 24). The installed MCAT app does not need Node.js. CI checks out the vcpkg revision in the `builtin-baseline` field of [`vcpkg.json`](vcpkg.json).

In PowerShell, set the path to your existing vcpkg installation:

```powershell
$env:VCPKG_ROOT = "C:\dev\vcpkg"
cmake --preset windows-vcpkg
cmake --build --preset windows-vcpkg
ctest --preset windows-vcpkg --output-on-failure --no-tests=error
cmake --install build/windows-vcpkg --config Release --prefix dist/MCAT
```

The packaged application is in `dist/MCAT`. The `windows-clion` preset (MSVC + Ninja) uses dependencies from the `windows-vcpkg` build directory.

### Android ARM64

To match CI, use Windows with vcpkg/MSVC, Ninja, **JDK 21**, Android SDK Platform **36**, Build Tools **37.0.0**, and NDK **30.0.16248370**. Set `JAVA_HOME`, `ANDROID_HOME`, `ANDROID_NDK_HOME`, and `VCPKG_ROOT` to your local paths for the [Android preset](CMakePresets.json), then run:

```powershell
cmake --preset android-vcpkg
cmake --build --preset android-vcpkg
Get-ChildItem build/android-vcpkg -Recurse -Filter *.apk
```

The preset uses Qt's Debug deployment mode by default for local development. The [Android workflow](.github/workflows/android.yml) produces the signed Release APK. You do not need the project's signing keys for local development.

## Contributing

1. Open a [GitHub issue](https://github.com/brokenken/MCAT/issues) for a bug or feature proposal. For a bug, include the MCAT version, platform, connection mode, steps to reproduce, and expected versus actual behavior. Remove sensitive information from logs. If you find a security issue, contact a maintainer privately before sharing sensitive details.
2. Fork the repo and create a focused branch, such as `fix/profile-import`. Follow [`.clang-format`](.clang-format) for C++ changes.
3. Run the relevant [tests](tests/) and add a regression test when changing behavior. For shared UI changes, check both shells. For Android changes, say whether you tested an APK on a device or emulator.
4. Open a pull request against `main`. Explain what changed and what you tested; include screenshots for visible changes. Update this README in the same PR if you change installation, settings, the UI, or platform support.

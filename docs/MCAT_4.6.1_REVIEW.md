# MCAT v4.6.1 — cumulative source overlay

Base: the user's MCAT-current-snapshot.zip. The snapshot still declared 4.5.3 and contained some new 4.6.0 helper files but did not integrate them into CMake or the client. It also still used qoffscreen in the Windows smoke test. This package includes complete files, not apply scripts. No GitHub writes.

## Installation

1. Review the files; create a backup or commit of the existing working tree first.
2. Extract this ZIP to the repository root, preserving paths (including hidden `.github`). Replace the corresponding files. No deletions are required. The included README is the updated project README, not installation instructions only.
3. Run `git diff --check`, `git status`, `git diff`; inspect new files too. Configure/build both platforms and run CTest before committing or tagging.
4. Install the Windows Setup in Program Files for TUN; the portable bundle is only for non-elevated Local/System Proxy. If another VPN keeps changing WinINet settings, disable its system-proxy option separately. MCAT does not terminate third-party processes or reset WinHTTP/group policies.

Version: 4.6.1; Android versionCode: 4006003.

## Actual validation of this overlay

PASS: 4 Java tests (McatUidPolicyTest, McatProxyProbeTest, McatUpdatePolicyTest, McatTrafficRateTest).
PASS: 2 standalone C++ policy executables (proxy_policy_test: 32 cases; recovery_policy_test).
PASS: 2 Node tests (connection_quality_test, speed_history_test).
PASS: synthetic RSA-3072 signing and wrong-tag rejection for each of EXE, APK and ZIP; bash syntax.
PASS: YAML parsing of all five workflows, JSON parsing, Android manifest XML parsing, selected cross-file consistency checks.
PASS: structural QML asset/module/component checks when excluding the pre-existing arbitrary Main.qml line limit. The unmodified original ui_structure_test.py fails on BOTH the uploaded snapshot and the overlay because Main.qml is 102 lines and the test requires fewer than 100. No unrelated QML rewrite or test relaxation was applied.
NOT RUN: full MSVC/Qt build, Android SDK/NDK build, Xray native config/HTTP auth tests, McatCoreConfigTest (org.json dependency unavailable locally), actual CTest GUI startup, GitHub Actions/CodeQL and runtime Windows/Android network tests. Therefore this is a release candidate, not a verified production release.

## Scope and known limitations

Includes all prior candidate source updates, Android notification and dynamic Windows HTTP ports, plus restored qwindows CI fix. Explicit UAC handoff resumes the requested TUN connection; normal startup still does not auto-connect. Android blocked-state notifications and policy invalidation are integrated. Independently privileged Windows service, independent WFP kill switch, Binder IPC separation and Android native packet firewall remain unimplemented; Always-on/Lockdown and TUN retention require platform validation. A port reservation still has a bind race; the code verifies actual listener ownership before use. System Proxy deliberately remains unauthenticated for compatibility. Direct endpoints, allowed apps and the destination service can still observe applicable IPs. No universal leak-prevention guarantee is claimed.

See docs/SECURITY_TEST_MATRIX.md for device acceptance criteria.

## Included source paths

- `.github/workflows/android.yml`
- `.github/workflows/ci.yml`
- `.github/workflows/release.yml`
- `.github/workflows/security.yml` (already present in snapshot; included for completeness)
- `.github/workflows/windows.yml`
- `CMakeLists.txt`
- `README.md`
- `android/AndroidManifest.xml`
- `android/src/org/mcat/vpn/McatActivity.java`
- `android/src/org/mcat/vpn/McatCoreConfig.java`
- `android/src/org/mcat/vpn/McatTrafficRate.java`
- `android/src/org/mcat/vpn/McatUpdatePolicy.java` (already present in snapshot; included for completeness)
- `android/src/org/mcat/vpn/McatVpnService.java`
- `cmake/core_hashes.h.in` (already present in snapshot; included for completeness)
- `docs/SECURITY_TEST_MATRIX.md`
- `packaging/sign-release.sh`
- `packaging/windows.iss`
- `src/controller.cpp`
- `src/controller.h`
- `src/engine.cpp`
- `src/engine.h`
- `src/engine_android.cpp`
- `src/healthprobe.cpp`
- `src/main.cpp`
- `src/proxy.cpp`
- `src/proxy.h`
- `src/routeprobe.cpp`
- `src/runtimepolicy.cpp`
- `src/runtimepolicy.h`
- `src/updater.cpp`
- `src/windowssecurity.cpp` (already present in snapshot; included for completeness)
- `src/windowssecurity.h` (already present in snapshot; included for completeness)
- `tests/android/McatCoreConfigTest.java`
- `tests/android/McatTrafficRateTest.java`
- `tests/android/McatUpdatePolicyTest.java` (already present in snapshot; included for completeness)
- `tests/runtime_policy_test.cpp`
- `ui/pages/RoutingPage.qml`
- `ui/pages/SettingsPage.qml`
- `vcpkg.json`

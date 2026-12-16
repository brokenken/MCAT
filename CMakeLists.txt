cmake_minimum_required(VERSION 3.21)
project(MCAT VERSION 4.6.4 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(mcat_vcpkg OFF)
if(VCPKG_MANIFEST_MODE AND VCPKG_TARGET_TRIPLET)
  set(mcat_vcpkg ON)
  set(mcat_vcpkg_target_dir "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}")
  if(ANDROID)
    if(NOT QT_HOST_PATH)
      set(QT_HOST_PATH "${VCPKG_INSTALLED_DIR}/${VCPKG_HOST_TRIPLET}")
    endif()
    if(NOT QT_HOST_PATH_CMAKE_DIR)
      set(QT_HOST_PATH_CMAKE_DIR "${QT_HOST_PATH}/share")
    endif()
  endif()
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 QuickDialogs2 Network)
qt_standard_project_setup(REQUIRES 6.8)
add_library(mcat_config STATIC src/config.cpp)
target_link_libraries(mcat_config PUBLIC Qt6::Core)
target_include_directories(mcat_config PUBLIC src)
qt_add_executable(MCAT MANUAL_FINALIZATION src/main.cpp src/updater.h src/updater.cpp src/controller.cpp src/controller.h src/engine.h src/healthprobe.cpp src/routeprobe.cpp src/routeprobe.h src/secretstore.cpp src/secretstore.h src/profilevault.cpp src/profilevault.h)
set(MCAT_RELEASE_REPOSITORY "brokenken/MCAT" CACHE STRING "Public GitHub owner/repository for updates")
if(NOT MCAT_RELEASE_REPOSITORY)
  set(MCAT_RELEASE_REPOSITORY "brokenken/MCAT")
endif()
if(NOT MCAT_RELEASE_REPOSITORY MATCHES "^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$")
  message(FATAL_ERROR "Expected MCAT_RELEASE_REPOSITORY in owner/repository format")
endif()
target_compile_definitions(MCAT PRIVATE MCAT_VERSION="${PROJECT_VERSION}" MCAT_REPO="${MCAT_RELEASE_REPOSITORY}")
set(MCAT_UPDATE_MODULUS "$ENV{MCAT_UPDATE_MODULUS}" CACHE STRING "3072-bit RSA release public modulus, hexadecimal")
if(MCAT_UPDATE_MODULUS)
  string(LENGTH "${MCAT_UPDATE_MODULUS}" modulus_length)
  if(NOT modulus_length EQUAL 768 OR NOT MCAT_UPDATE_MODULUS MATCHES "^[a-fA-F0-9]+$")
    message(FATAL_ERROR "MCAT_UPDATE_MODULUS must contain 768 hexadecimal digits")
  endif()
endif()
target_compile_definitions(MCAT PRIVATE MCAT_UPDATE_MODULUS="${MCAT_UPDATE_MODULUS}")
if(ANDROID)
  set(android_package_dir "${CMAKE_CURRENT_SOURCE_DIR}/android")
  set(android_min_sdk 29)
  if(mcat_vcpkg)
    set(android_package_dir "${CMAKE_CURRENT_BINARY_DIR}/mcat-android-package")
    set(android_min_sdk 29)
    file(GLOB_RECURSE android_package_files CONFIGURE_DEPENDS
      RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/android"
      "${CMAKE_CURRENT_SOURCE_DIR}/android/*")
    list(FILTER android_package_files EXCLUDE REGEX "^libs/")
    foreach(package_file IN LISTS android_package_files)
      configure_file("android/${package_file}" "${android_package_dir}/${package_file}" COPYONLY)
    endforeach()
    configure_file("${mcat_vcpkg_target_dir}/share/mcat-android-core/libv2ray.aar"
      "${android_package_dir}/libs/libv2ray.aar" COPYONLY)
    set_target_properties(MCAT PROPERTIES QT_ANDROID_COMPILE_SDK_VERSION 36)
  endif()
  # Verify the packaged bytes even when vcpkg restores the port from a binary cache.
  set(android_aar "${android_package_dir}/libs/libv2ray.aar")
  if(NOT EXISTS "${android_aar}")
    message(FATAL_ERROR "Run fetch-android-core.ps1 to download AndroidLibXrayLite v26.12.11.")
  endif()
  file(SHA512 "${android_aar}" android_aar_sha512)
  if(NOT android_aar_sha512 STREQUAL
      "5e6b7e0a24341d3a3fa969db2667229abcb946171172964f4dcc02725cb13668120cb33480123ac1302c398b0ded52cc5943d8200a2c81016a0b7c4099a6f981")
    if(mcat_vcpkg)
      message(FATAL_ERROR "Unexpected libv2ray.aar hash. Reinstall mcat-android-core from the pinned source without a binary cache.")
    endif()
    message(FATAL_ERROR "Unexpected libv2ray.aar hash. Run fetch-android-core.ps1 to install the pinned AAR.")
  endif()
  target_sources(MCAT PRIVATE src/engine_android.cpp)
  set(android_version_code 4006005)
  set_target_properties(MCAT PROPERTIES
    QT_ANDROID_VERSION_CODE "${android_version_code}"
    QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
    QT_ANDROID_PACKAGE_SOURCE_DIR "${android_package_dir}"
    QT_ANDROID_PACKAGE_NAME org.mcat.vpn
    QT_ANDROID_MIN_SDK_VERSION ${android_min_sdk}
    QT_ANDROID_TARGET_SDK_VERSION 35)
elseif(WIN32)
  find_package(Qt6 REQUIRED COMPONENTS Widgets)
  target_sources(MCAT PRIVATE src/engine.cpp src/proxy.cpp src/windowssecurity.cpp src/runtimepolicy.cpp src/reconnectguard.cpp)
  target_link_libraries(MCAT PRIVATE Qt6::Widgets wininet shell32 bcrypt crypt32 iphlpapi ws2_32 fwpuclnt ole32)
  if(mcat_vcpkg)
    set(_trusted_core "${mcat_vcpkg_target_dir}/tools/mcat-windows-core")
    file(SHA256 "${_trusted_core}/xray.exe" MCAT_XRAY_SHA256)
    file(SHA256 "${_trusted_core}/wintun.dll" MCAT_WINTUN_SHA256)
    file(SHA256 "${_trusted_core}/geoip.dat" MCAT_GEOIP_SHA256)
    file(SHA256 "${_trusted_core}/geosite.dat" MCAT_GEOSITE_SHA256)
  else()
    message(WARNING "No pinned core hashes: Windows core startup will be refused. Use windows-vcpkg.")
  endif()
  configure_file(cmake/core_hashes.h.in "${CMAKE_CURRENT_BINARY_DIR}/core_hashes.h" @ONLY)
  target_include_directories(MCAT PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  enable_language(RC)
  configure_file("${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/mcat.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/mcat.rc" @ONLY)
  set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/mcat.rc" PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/mcat.ico")
  target_sources(MCAT PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/mcat.rc")
  set_target_properties(MCAT PROPERTIES WIN32_EXECUTABLE TRUE)
else()
  message(FATAL_ERROR "Supported targets: Windows and Android")
endif()
if(MSVC)
  target_compile_options(MCAT PRIVATE /utf-8)
  target_compile_options(mcat_config PRIVATE /utf-8)
endif()
target_link_libraries(MCAT PRIVATE mcat_config Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::QuickDialogs2 Qt6::Network)
# Shared QML components and separate platform shells, one module.
set(mcat_qml_files
  ui/Main.qml
  ui/android/AndroidShell.qml
  ui/common/ActionButton.qml
  ui/common/AppDialogs.qml
  ui/common/Card.qml
  ui/common/Mascot.qml
  ui/common/McatField.qml
  ui/common/McatSwitch.qml
  ui/common/NavButton.qml
  ui/common/PageStack.qml
  ui/common/PowerButton.qml
  ui/common/ProfileRow.qml
  ui/common/RouteCard.qml
  ui/common/RouteChecks.qml
  ui/common/SectionNote.qml
  ui/common/SectionPanel.qml
  ui/common/Small.qml
  ui/common/SpeedChart.qml
  ui/common/TrafficHistory.qml
  ui/pages/HomePage.qml
  ui/pages/JournalPage.qml
  ui/pages/ProfilesPage.qml
  ui/pages/RoutingPage.qml
  ui/pages/SettingsPage.qml
  ui/pages/SubscriptionPage.qml
  ui/windows/WindowsShell.qml
)
foreach(qml_file IN LISTS mcat_qml_files)
  get_filename_component(qml_alias "${qml_file}" NAME)
  set_source_files_properties("${qml_file}" PROPERTIES QT_RESOURCE_ALIAS "${qml_alias}")
endforeach()
# Physical source folders stay separate; resource aliases are flat so all
# types share the same implicit import and existing loadFromModule works.
# Keep JS helpers as ordinary embedded resources so relative script imports
# always resolve to the original source at qrc:/qt/qml/Mcat/<name>.
set_source_files_properties(ui/ConnectionQuality.js PROPERTIES
  QT_RESOURCE_ALIAS ConnectionQuality.js)
set_source_files_properties(ui/common/SpeedHistory.js PROPERTIES
  QT_RESOURCE_ALIAS SpeedHistory.js)
qt_add_qml_module(MCAT URI Mcat VERSION 1.0
  RESOURCE_PREFIX /qt/qml
  NO_GENERATE_EXTRA_QMLDIRS
  QML_FILES ${mcat_qml_files}
  RESOURCES ui/ConnectionQuality.js ui/common/SpeedHistory.js)
qt_add_resources(MCAT "mcat_brand" PREFIX "/mcat" BASE "${CMAKE_CURRENT_SOURCE_DIR}/ui/assets"
  FILES
    ui/assets/mascot.png
    ui/assets/app.png
    ui/assets/capybara-mono.png
    ui/assets/world-dots.png
    ui/assets/icons/chevron.png
    ui/assets/icons/home-active.png
    ui/assets/icons/home.png
    ui/assets/icons/journal-active.png
    ui/assets/icons/journal.png
    ui/assets/icons/key-active.png
    ui/assets/icons/key.png
    ui/assets/icons/layers-active.png
    ui/assets/icons/layers.png
    ui/assets/icons/route-active.png
    ui/assets/icons/route.png
    ui/assets/icons/search.png
    ui/assets/icons/server.png
    ui/assets/icons/settings-active.png
    ui/assets/icons/settings.png
)
qt_finalize_executable(MCAT)

if(WIN32 AND mcat_vcpkg)
  include(GNUInstallDirs)
  # Keep configurations isolated, including for single-config Ninja in CLion.
  set_target_properties(MCAT PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/runtime/$<CONFIG>")

  set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
  include(InstallRequiredSystemLibraries)
  configure_file(cmake/DeployWindows.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/DeployWindows.cmake" @ONLY)
  set_property(TARGET MCAT APPEND PROPERTY LINK_DEPENDS
    "${CMAKE_CURRENT_BINARY_DIR}/DeployWindows.cmake")
  add_custom_command(TARGET MCAT POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
      "-DMCAT_DEPLOY_DIR=$<TARGET_FILE_DIR:MCAT>"
      "-DMCAT_DEPLOY_CONFIG=$<CONFIG>"
      -P "${CMAKE_CURRENT_BINARY_DIR}/DeployWindows.cmake"
    COMMENT "Preparing Qt, QML, vcpkg DLLs and Xray for MCAT"
    VERBATIM)

  install(TARGETS MCAT RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
  # Evaluate the install prefix at install time, honoring --prefix and DESTDIR.
  configure_file(cmake/InstallWindows.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/InstallWindows.cmake" @ONLY)
  install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/InstallWindows.cmake")
  add_custom_target(mcat_dist
    COMMAND "${CMAKE_COMMAND}" --install "${CMAKE_BINARY_DIR}"
      --config "$<CONFIG>" --prefix "${CMAKE_SOURCE_DIR}/dist/MCAT"
    DEPENDS MCAT
    COMMENT "Installing standalone MCAT into dist/MCAT"
    VERBATIM)
endif()

if(NOT ANDROID)
  enable_testing()
  add_executable(config_test tests/config_test.cpp)
  target_link_libraries(config_test PRIVATE mcat_config)
  if(MSVC)
    target_compile_options(config_test PRIVATE /utf-8)
  endif()
  add_test(NAME config_test COMMAND config_test)
  add_executable(runtime_policy_test tests/runtime_policy_test.cpp src/runtimepolicy.cpp)
  target_link_libraries(runtime_policy_test PRIVATE mcat_config Qt6::Network)
  if(MSVC)
    target_compile_options(runtime_policy_test PRIVATE /utf-8)
  endif()
  if(mcat_vcpkg)
    add_test(NAME runtime_policy_test COMMAND runtime_policy_test "$<TARGET_FILE_DIR:MCAT>/core/xray.exe")
  else()
    add_test(NAME runtime_policy_test COMMAND runtime_policy_test)
  endif()
  set_tests_properties(runtime_policy_test PROPERTIES TIMEOUT 65)
  add_executable(proxy_policy_test tests/proxy_policy_test.cpp)
  target_include_directories(proxy_policy_test PRIVATE src)
  add_test(NAME proxy_policy_test COMMAND proxy_policy_test)
  add_executable(recovery_policy_test tests/recovery_policy_test.cpp)
  target_include_directories(recovery_policy_test PRIVATE src)
  add_test(NAME recovery_policy_test COMMAND recovery_policy_test)
  add_executable(profile_vault_test tests/profile_vault_test.cpp src/profilevault.cpp src/secretstore.cpp)
  target_link_libraries(profile_vault_test PRIVATE mcat_config crypt32)
  if(MSVC)
    target_compile_options(profile_vault_test PRIVATE /utf-8)
  endif()
  add_test(NAME profile_vault_test COMMAND profile_vault_test)
  add_test(NAME qml_smoke_test COMMAND $<TARGET_FILE:MCAT> --qml-smoke-test)
  add_test(NAME qml_mobile_shell_test COMMAND $<TARGET_FILE:MCAT> --qml-smoke-test --qml-smoke-mobile)
  set_tests_properties(qml_smoke_test qml_mobile_shell_test PROPERTIES
    RUN_SERIAL TRUE TIMEOUT 25
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:MCAT>"
    ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_QUICK_BACKEND=software;QSG_RENDER_LOOP=basic;QT_FORCE_STDERR_LOGGING=1;QML_DISABLE_DISK_CACHE=1;QT_DEBUG_PLUGINS=1")
  find_program(MCAT_NODE_EXECUTABLE node)
  if(MCAT_NODE_EXECUTABLE)
    add_test(NAME connection_quality_test COMMAND "${MCAT_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/connection_quality_test.js")
    add_test(NAME speed_history_test COMMAND "${MCAT_NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/speed_history_test.js")
  endif()
endif()

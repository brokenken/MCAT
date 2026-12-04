cmake_minimum_required(VERSION 3.21)
project(MCAT VERSION 4.5.0 LANGUAGES CXX)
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
qt_add_executable(MCAT MANUAL_FINALIZATION src/main.cpp src/updater.h src/updater.cpp src/controller.cpp src/controller.h src/engine.h src/routeprobe.cpp src/routeprobe.h src/secretstore.cpp src/secretstore.h)
set(MCAT_RELEASE_REPOSITORY "brokenken/MCAT" CACHE STRING "Public GitHub owner/repository for updates")
if(NOT MCAT_RELEASE_REPOSITORY)
  set(MCAT_RELEASE_REPOSITORY "brokenken/MCAT")
endif()
if(NOT MCAT_RELEASE_REPOSITORY MATCHES "^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$")
  message(FATAL_ERROR "Expected MCAT_RELEASE_REPOSITORY in owner/repository format")
endif()
target_compile_definitions(MCAT PRIVATE MCAT_VERSION="${PROJECT_VERSION}" MCAT_REPO="${MCAT_RELEASE_REPOSITORY}")
if(ANDROID)
  set(android_package_dir "${CMAKE_CURRENT_SOURCE_DIR}/android")
  set(android_min_sdk 26)
  if(mcat_vcpkg)
    set(android_package_dir "${CMAKE_CURRENT_BINARY_DIR}/mcat-android-package")
    set(android_min_sdk 28)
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
  elseif(NOT EXISTS "${android_package_dir}/libs/libv2ray.aar")
    message(FATAL_ERROR "Download AndroidLibXrayLite v26.11.9 libv2ray.aar into android/libs (see README).")
  endif()
  target_sources(MCAT PRIVATE src/engine_android.cpp)
  math(EXPR android_version_code "${PROJECT_VERSION_MAJOR} * 1000000 + ${PROJECT_VERSION_MINOR} * 1000 + ${PROJECT_VERSION_PATCH}")
  set_target_properties(MCAT PROPERTIES
    QT_ANDROID_VERSION_CODE "${android_version_code}"
    QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
    QT_ANDROID_PACKAGE_SOURCE_DIR "${android_package_dir}"
    QT_ANDROID_PACKAGE_NAME org.mcat.vpn
    QT_ANDROID_MIN_SDK_VERSION ${android_min_sdk}
    QT_ANDROID_TARGET_SDK_VERSION 35)
elseif(WIN32)
  set(MCAT_UPDATE_MODULUS "$ENV{MCAT_UPDATE_MODULUS}" CACHE STRING "3072-bit RSA release public modulus, hexadecimal")
  if(MCAT_UPDATE_MODULUS)
    string(LENGTH "${MCAT_UPDATE_MODULUS}" modulus_length)
    if(NOT modulus_length EQUAL 768 OR NOT MCAT_UPDATE_MODULUS MATCHES "^[a-fA-F0-9]+$")
      message(FATAL_ERROR "MCAT_UPDATE_MODULUS must contain 768 hexadecimal digits")
    endif()
  endif()
  target_compile_definitions(MCAT PRIVATE MCAT_UPDATE_MODULUS="${MCAT_UPDATE_MODULUS}")
  find_package(Qt6 REQUIRED COMPONENTS Widgets)
  target_sources(MCAT PRIVATE src/engine.cpp src/proxy.cpp)
  target_link_libraries(MCAT PRIVATE Qt6::Widgets wininet shell32 bcrypt crypt32)
  set_target_properties(MCAT PROPERTIES WIN32_EXECUTABLE TRUE)
else()
  message(FATAL_ERROR "Supported targets: Windows and Android")
endif()
if(MSVC)
  target_compile_options(MCAT PRIVATE /utf-8)
  target_compile_options(mcat_config PRIVATE /utf-8)
endif()
target_link_libraries(MCAT PRIVATE mcat_config Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::QuickDialogs2 Qt6::Network)
set_source_files_properties(ui/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
qt_add_qml_module(MCAT URI Mcat VERSION 1.0 QML_FILES ui/Main.qml)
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
endif()

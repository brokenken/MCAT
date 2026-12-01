# MCAT: сборка и запуск в CLion на Windows

## Обновление существующего проекта

Распакуйте исходники поверх `D:\dev\MCAT_CrossPlatform_v4` с заменой файлов.
Сохраните существующие `build/windows-vcpkg/vcpkg_installed` и каталог vcpkg:
повторно скачивать Qt не требуется, если манифест и triplet не менялись.
Изменены `CMakeLists.txt`, `CMakePresets.json`, добавлены `cmake/DeployWindows.cmake.in`,
`cmake/InstallWindows.cmake.in` и эта инструкция. В архиве сохранено исправление Shlobj.h.

## Настройка IDE без PowerShell

1. В Windows откройте «Изменение переменных среды текущего пользователя».
   Добавьте `VCPKG_ROOT` с вашим фактическим путём, например `D:\dev\mcat-vcpkg`.
   В нём должен существовать `scripts/buildsystems/vcpkg.cmake`.
   Полностью закройте и снова запустите CLion, чтобы он получил переменную.
2. Откройте корень проекта как CMake-проект.
3. Settings → Build, Execution, Deployment → Toolchains:
   добавьте **Visual Studio**, задайте имя **MSVC** (именно так, его использует preset),
   выберите Visual Studio 2022 и архитектуру **amd64/x64**.
   Используйте Bundled CMake (не ниже 3.25), Bundled Ninja и обнаруженный MSVC debugger.
4. Settings → Build, Execution, Deployment → CMake:
   включите импортированный профиль **windows-clion**; ненужные профили выключите.
   Он использует Ninja, MSVC, RelWithDebInfo и `build/windows-clion`.
   Выполните Reload CMake Project. Если доступно поле Build options, задайте `-j 2`:
   CLI build presets уже ограничены двумя заданиями, но IDE может использовать свои параметры.
5. В верхнем списке конфигураций выберите **MCAT**, профиль **windows-clion**.
   Если конфигурация не создалась: Run → Edit Configurations → + → CMake Application,
   Target = MCAT, Executable = MCAT, Before launch = Build.
   Working directory можно оставить корнем проекта. Не указывайте старый EXE из dist вручную.
6. Run собирает MCAT, автоматически копирует зависимости и запускает приложение.
   Debug запускает то же приложение с отладчиком. RelWithDebInfo содержит символы,
   но оптимизация может влиять на пошаговую отладку и видимость локальных переменных.

Новый EXE: `build/windows-clion/runtime/RelWithDebInfo/MCAT.exe`.
Для существующего MSBuild preset: `build/windows-vcpkg/runtime/Release/MCAT.exe`.

Удалите вручную добавленные QT_PLUGIN_PATH, QT_QPA_PLATFORM_PLUGIN_PATH,
QML_IMPORT_PATH и QML2_IMPORT_PATH из Run/Debug configuration, если они указывают на другой Qt.
Не добавляйте Qt из Installer в CMAKE_PREFIX_PATH или Qt6_DIR.
Приложение использует относительный qt.conf рядом с EXE.

Для TUN нужны права администратора. Для проверки интерфейса и режима прокси они не нужны.
Если отлаживаете TUN, запустите CLion от администратора или отдельно запустите собранный EXE
от администратора. Это не требуется для исправления загрузки DLL.

## Готовая папка для переноса

В списке CMake targets выберите **mcat_dist** и выполните Build.
Цель сначала собирает MCAT, затем устанавливает его в `dist/MCAT` вместе с runtime.
Запускаемый файл: `dist/MCAT/bin/MCAT.exe`. Переносите всю папку `dist/MCAT`.
Если ранее смешивали Debug и Release в dist, удалите только `dist/MCAT` перед новой упаковкой.

Альтернативные команды в терминале (копирование DLL вручную не требуется):

```text
cmake --preset windows-vcpkg
cmake --build --preset windows-dist
```

Для CLI-профиля Ninja нужен терминал с окружением MSVC x64:

```text
cmake --preset windows-clion
cmake --build --preset windows-clion
ctest --preset windows-clion
cmake --build --preset windows-clion-dist
```

CLI-сборка windows-clion без --target собирает также config_test.
В IDE перед запуском config_test нужно собрать соответствующую цель.

## Как устроено исправление

Один CMake-скрипт выполняется после линковки MCAT и при установке.
Он копирует DLL из bin нужной конфигурации vcpkg, Qt plugins и qml,
Xray/Wintun и обнаруженные runtime DLL MSVC. qt.conf задаёт относительные пути.
Файлы из debug/bin используются только для Debug; для Release и RelWithDebInfo — из bin.
Скрипт проверяет наличие qwindows, QtQuick и xray и останавливает сборку при их отсутствии.

Копируется весь установленный набор runtime этого triplet, поэтому папка больше,
чем при выборочном windeployqt. Это включает сторонние зависимости Qt и QML-плагинов,
которые прежняя установка пропускала. DLL сторонних библиотек не нужно добавлять вручную.

Профиль CLion использует уже существующий
`build/windows-vcpkg/vcpkg_installed`. Не запускайте одновременно конфигурацию vcpkg
из двух профилей. Кэш компиляции самого приложения у CLion отдельный.
Debug предназначен для разработки с установленным MSVC; для распространения используйте
Release или RelWithDebInfo.

Проверка этой правки: синтаксис presets, сценарии копирования Release/RelWithDebInfo/Debug,
проверка отсутствующих зависимостей и install с другим prefix на тестовых файлах.
Полную сборку MSVC и запуск GUI нужно подтвердить на Windows.

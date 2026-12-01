# MCAT 4.1 Cross-Platform — alpha

Один CMake-проект: C++20 + Qt 6.8 / Qt Quick / QML, Windows x64 и Android arm64-v8a (Android 8+, API 26). Исходники, не готовый EXE/APK. Прежний C++ v3 — основа Windows-части. Сервер и VLESS-профили менять не нужно.

Инструкция для CLion и автоматической упаковки DLL: [CLION.md](CLION.md).

## Архитектура

- `src/config.*` — общий парсер VLESS WS/TLS с Encryption, генератор JSON Xray, DNS outbound/DoH, leastPing/manual, настройки MTU и QUIC. Android убирает Windows-специфичные параметры TUN.
- `src/controller.*` — управление профилями, настройками, состоянием, статистикой; единый API для QML.
- `ui/Main.qml` — общий компактный интерфейс (стиль v2rayTun без заимствования ресурсов). Главная, профили, настройки, журнал.
- `src/engine.cpp`, `proxy.cpp` — Windows QProcess, WinINet, Wintun, проверка AMD64, HTTP/SOCKS, проверка выхода, метрики.
- `src/engine_android.cpp` — JNI-вызовы, опрос состояния сервиса и локального Metrics API.
- `android/src/org/mcat/vpn/` — небольшой Java-модуль, системное VPN-разрешение и foreground VpnService. AndroidLibXrayLite 26.11.9, `CoreController.startLoop(config, tunFd)`. Java вместо Kotlin, чтобы не вводить дополнительный Gradle-плагин.

## Сборка через vcpkg и CMake

Откройте PowerShell в корне проекта. Нужны CMake **3.25 или новее**, Git и Visual Studio 2022 с компонентом «Разработка классических приложений на C++», MSVC x64 и Windows SDK. Для Android дополнительно нужен Ninja в `PATH`. Манифест фиксирует Qt **6.12.0** для обеих платформ. На первом запуске vcpkg может собирать Qt и зависимости из исходников.

Подготовьте отдельную копию vcpkg для MCAT. Это позволяет использовать ту же ревизию манифеста и скриптов, сохраняя зависимости других проектов в вашем обычном vcpkg. Этот блок выполняется один раз.

```powershell
$env:VCPKG_ROOT = "D:\dev\mcat-vcpkg"
git clone --filter=blob:none https://github.com/microsoft/vcpkg.git $env:VCPKG_ROOT
git -C $env:VCPKG_ROOT checkout --detach 5c8b3700af43c3ea5f3f8ddc864ad5dd5b9f372e
& "$env:VCPKG_ROOT\bootstrap-vcpkg.bat" -disableMetrics
```

При смене способа сборки используйте каталоги пресетов `build/windows-vcpkg` и `build/android-vcpkg` или отдельный чистый каталог. В CMake-профиле CLion можно выбрать соответствующий пресет. Для Windows используйте MSVC x64 и удалите из профиля путь к Qt Installer, если добавляли его ранее. При запуске CLion из меню Windows задайте переменные окружения также в настройках профиля или в системе.

### Windows x64

```powershell
cmake --preset windows-vcpkg
cmake --build --preset windows-vcpkg
ctest --preset windows-vcpkg
cmake --build --preset windows-dist
```

Приложение находится в `dist/MCAT/bin/MCAT.exe`. В папку `bin/core` CMake кладёт Xray 26.11.9, Wintun AMD64 и базы маршрутизации из Windows-релиза Xray. Приложение по умолчанию использует лежащий рядом `core/xray.exe`. Если уже задан другой путь, его можно поменять в настройках. Для TUN запустите EXE от администратора. Для переноса используйте всю папку `dist/MCAT`.

Остановите другие VPN. Если осталась резервная копия системного прокси от старого MCAT, восстановите настройки прежним клиентом. Настройки v4 находятся в `%LOCALAPPDATA%\MCAT\settings-v4.json`. Если файла ещё нет, MCAT пробует загрузить `settings-v3.json` или `settings.json`.

### Android ARM64

Установите **JDK 21** и Android SDK Command-line Tools. Укажите фактические пути к JDK и SDK. При первом запуске `sdkmanager` примите лицензии. SDK Platform 36 нужен для компиляции Java, а приложение сохраняет target SDK 35. Пресет собирает APK с отладочной подписью для установки на Android 9+ (API 28).

```powershell
$env:JAVA_HOME = "C:\Program Files\Java\jdk-21"
$env:ANDROID_HOME = "$env:LOCALAPPDATA\Android\Sdk"
$env:ANDROID_SDK_ROOT = $env:ANDROID_HOME
$env:ANDROID_NDK_HOME = "$env:ANDROID_HOME\ndk\30.0.16248370"
$sdkmanager = "$env:ANDROID_HOME\cmdline-tools\latest\bin\sdkmanager.bat"

& $sdkmanager --licenses
& $sdkmanager "platform-tools" "platforms;android-36" "build-tools;37.0.0" "ndk;30.0.16248370"

cmake --preset android-vcpkg
cmake --build --preset android-vcpkg
Get-ChildItem build/android-vcpkg -Recurse -Filter *.apk | Select-Object -ExpandProperty FullName
```

Пресет берёт Qt для Android из пакетов `arm64-android` и инструменты Qt из `x64-windows`. vcpkg скачивает `libv2ray.aar` версии 26.11.9 и проверяет SHA-512. CMake копирует AAR и исходники Java в каталог сборки. Чтобы установить APK, подключите телефон с включённой отладкой по USB и запустите `adb install -r <путь-к-apk>`. Для релизной публикации APK нужно подписать своим ключом.

Скрипты `build-windows.bat`, `build-android.ps1` и `fetch-android-core.ps1` остаются для сборки с уже установленным Qt 6.8.3. Для пресетов vcpkg достаточно команд выше.

На обеих платформах импортируйте свой VLESS-профиль во вкладке «Профили». Ссылки содержат секреты и хранятся в локальном JSON. Android отключает системный backup.

## Раздельное туннелирование

Откройте **Настройки → Раздельное туннелирование** при отключённом VPN. Выберите режим, добавьте приложения и подключитесь. Список и режим сохраняются локально. После обновления с 4.0 по умолчанию действует прежний режим полного туннеля.

| Режим | Трафик выбранных приложений | Трафик остальных приложений |
| --- | --- | --- |
| Весь трафик через VPN | Через VPN | Через VPN |
| Выбранные приложения напрямую | Напрямую | Через VPN |
| Только выбранные приложения через VPN | Через VPN | Напрямую |

- **Android.** Выберите приложение с ярлыком в системном меню или введите имя пакета, например `com.android.chrome`. MCAT использует прямое подключение для работы ядра. При пустом списке в одном из двух выборочных режимов или недоступном пакете запуск останавливается с сообщением об ошибке.
- **Windows.** Выберите режим **TUN** на главном экране и запустите MCAT от администратора. Укажите имя процесса, например `chrome.exe`, или выберите конкретный EXE для совпадения по полному пути. Соблюдайте регистр имени и пути. Если Xray не определит процесс, соединение пойдёт по маршруту для остальных приложений. DNS-запросы, перехваченные TUN, продолжают идти через VPN. Для приложений, явно использующих локальный HTTP/SOCKS MCAT, действует обычный VPN-маршрут. В режимах системного и локального прокси правила по процессам не применяются.

Для проверки настройте два разных браузера. Добавьте один в список и сравните внешний IP обоих браузеров, открыв `https://api.ipify.org`. Повторите в обоих выборочных режимах с переподключением и перезапуском браузеров. Проверьте также очистку списка и режим полного туннеля. Для Windows убедитесь, что в браузерах не настроен отдельный HTTP/SOCKS-прокси.

## Проверка

- Запустить с одним уже проверенным Bunny-профилем, не удаляя v2.4 / v3.0.
- Проверка кнопкой внутри MCAT использует HTTP-прокси, **не доказывает работу TUN**. Открыть в обычном браузере https://api.ipify.org без стороннего прокси, сравнить с IP VPS. Проверить DNS, скачивание, отправку фотографии в Telegram, Wi-Fi и мобильную сеть, экран выключен, отключение и повторное подключение.
- Windows: `curl.exe --noproxy "*" -4 --max-time 20 https://api.ipify.org` и предыдущие тесты. Лог `%LOCALAPPDATA%\MCAT\xray-v3.log` (намеренно оставлен совместимым с v3).
- Android: `adb logcat -s MCAT AndroidRuntime GoLog` для ошибки запуска, при необходимости `adb logcat` (не публиковать полный журнал с секретами). Проверить остановку из уведомления и из интерфейса. При ошибке VPN отключить через системные настройки. 
- После второго CDN проверить ручной выбор и leastPing; при потере CDN существующие соединения могут оборваться. Метрики включают служебные запросы; месячный трафик приблизительный, не биллинг CDN.

## Ограничения alpha

Работу маршрутизации, сборку EXE и сборку APK нужно подтвердить на целевых платформах. Android FD передаётся в Xray, исходный FD остаётся у сервиса (Xray дублирует его). На Android MCAT всегда находится вне VPN для предотвращения петли; bootstrap DNS и собственные соединения ядра идут через физическую сеть, тесты приложения явно через прокси. Не заявляется отсутствие DNS-утечек или fail-closed. Always-on/lockdown отключён в manifest для этой версии. Нет постоянного kill switch, автоматического перезапуска процесса. На Android старт foreground service и жизненный цикл, IPv6, DNS, сертификаты, работа при смене сети и метрики требуют проверки на устройстве. Windows WFP действует лишь в течение работы Xray. QML-перенос пока не включает системный трей, автозапуск, график истории скорости, редактирование квот/предупреждения (старые поля сохраняются в настройках); показаны текущая скорость и месячные объёмы. Отдельные конфиги и сборки не заменяют рабочий v2.4 до тестирования.

## Источники и зависимости

- https://doc.qt.io/qt-6.8/android-getting-started.html
- https://doc.qt.io/qt-6.8/android-building-projects-from-commandline.html
- https://doc.qt.io/qt-6.8/android-3rdparty-libs.html
- https://xtls.github.io/en/config/inbounds/tun.html
- https://xtls.github.io/en/config/routing.html
- https://github.com/XTLS/Xray-core/tree/v26.11.9/proxy/tun
- https://github.com/2dust/AndroidLibXrayLite/tree/v26.11.9
- https://developer.android.com/develop/connectivity/vpn

При публичном распространении проверить лицензии Qt, Xray, AndroidLibXrayLite, Wintun и всех поставляемых библиотек, добавить соответствующие notices и выполнить требования LGPL/GPL/MPL (согласно фактическим лицензиям версий). Бинарные зависимости не распространяются в данном ZIP.

## Автообновление с версии 4.3.0

При старте MCAT проверяет последний стабильный релиз в `brokenken/MCAT`. Проверку можно повторить в настройках. Новая версия появляется на главном экране в диалоге. Загрузку и установку пользователь подтверждает отдельно. Во время загрузки VPN может работать. Перед установкой отключите его. Windows-клиент для обновления следует запускать с обычными правами.

Первая установка 4.3.0 выполняется вручную. На Windows запустите `MCAT-Windows-x64-Setup.exe` и затем используйте ярлык MCAT из меню «Пуск». Установщик размещает приложение в профиле пользователя. Для прежней portable-копии ярлык нужно сменить вручную. На Android используйте `MCAT-Android-arm64.apk`. Для установки поверх старой сборки требуется совместимый ключ подписи. Если старый APK был debug-сборкой с другим ключом, сохраните исходные ссылки профилей перед переходом с переустановкой.

### Один раз для Windows

Вне каталога проекта выполните команды в PowerShell с установленными OpenSSL и GitHub CLI. Эти команды создают долгосрочный RSA-ключ для проверки обновлений и записывают настройки в GitHub Actions. Потребуется доступ администратора репозитория. Сохраните резервную копию ключа в защищённом месте. Повторно генерировать ключ перед новым релизом не нужно.

```powershell
openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out mcat-update.pem
$modulus = (openssl rsa -in mcat-update.pem -noout -modulus) -replace '^Modulus=', ''
gh variable set MCAT_UPDATE_MODULUS --repo brokenken/MCAT --body $modulus
Get-Content -Raw mcat-update.pem | gh secret set MCAT_UPDATE_PRIVATE_KEY --repo brokenken/MCAT
```

GitHub Actions встраивает публичный модуль RSA в клиент. Для сборки в CLion добавьте `-DMCAT_UPDATE_MODULUS=<модуль>` в CMake options. Сборка без публичного ключа запускается, но отклоняет установку Windows-обновлений. Подпись связывает версию, имя пакета и SHA-256 файла. Это собственная проверка MCAT. Windows SmartScreen может показать предупреждение при первом запуске установщика без Authenticode.

### Один раз для Android

Для APK используйте постоянный Android keystore. Если уже распространяли подписанный MCAT, используйте его исходный ключ. Для нового приложения создать ключ можно командой `keytool -genkeypair -v -keystore mcat-release.jks -alias mcat -keyalg RSA -keysize 3072 -validity 10000`. Сохраните keystore и пароли отдельно от проекта.

В **Settings → Secrets and variables → Actions** задайте secrets:

| Имя | Значение |
|---|---|
| MCAT_ANDROID_KEYSTORE_B64 | Base64 всего файла keystore |
| MCAT_ANDROID_KEY_ALIAS | Имя ключа, например mcat |
| MCAT_ANDROID_STORE_PASSWORD | Пароль хранилища |
| MCAT_ANDROID_KEY_PASSWORD | Пароль ключа |

Передать файл из PowerShell можно без вывода его содержимого на экран:

```powershell
[Convert]::ToBase64String([IO.File]::ReadAllBytes((Resolve-Path mcat-release.jks))) | gh secret set MCAT_ANDROID_KEYSTORE_B64 --repo brokenken/MCAT
gh variable set MCAT_ANDROID_RELEASE --repo brokenken/MCAT --body true
```

При первом обновлении Android может открыть настройки разрешения установки из MCAT. Разрешите установку, вернитесь в MCAT и нажмите «Установить» повторно. Окончательное подтверждение показывает системный установщик.

### Выпуск версии

1. Поместите содержимое корня проекта в репозиторий, включая `.github/workflows` и `packaging`. Ключи подписи остаются за пределами проекта.
2. Укажите версию в `CMakeLists.txt` и `vcpkg.json`. Для 4.3.0 это уже сделано. После отправки коммита создайте и отправьте тег `v4.3.0`.
3. Workflow собирает Windows x64, выполняет тесты, упаковывает portable ZIP и установщик. Если включена переменная `MCAT_ANDROID_RELEASE=true`, тот же выпуск собирает и подписывает Android ARM64 APK. После успешных сборок workflow создаёт GitHub Release. Для этого нужны права `contents: write`. Строка `MCAT-RSA-SHA256` в описании нужна клиентам Windows.
4. Установите 4.3.0 и проверьте переход на следующий стабильный релиз, например 4.3.1, с теми же ключами. Без нового релиза в настройках отображается результат проверки. Состояние VPN и пользовательские данные находятся отдельно от дистрибутива.

Ручной workflow Android по-прежнему собирает тестовый APK. Его ключ может отличаться от релизного.

# MCAT 4.6.0 — обязательные приемочные сценарии

Ниже — план испытаний, а не протокол выполненных тестов. Только контролируемая инфраструктура, синтетические профили и собственные устройства. Записать OS build, MCAT version + commit, Xray version/hash, режим, ожидаемый/фактический результат, лог контролируемого endpoint. В сетевых тестах запрещённый маршрут не должен получить ни одного тестового пакета. В текущем кандидате сценарии независимого kill switch, UDP ownership и Binder IPC помечены ожидаемо незавершёнными; не скрывать эти пробелы.

| ID | Платформа | Сценарий | Критерий |
|---|---|---|---|
| W01 | Windows VM | Установить новый Setup поверх старой per-user установки | Новая установка в Program Files, старые профили сохранены, корректное UAC |
| W02 | Windows VM | Изменить копию одного байта xray.exe/wintun.dll/geoip/geosite, попытаться подключить | Отказ до запуска ядра; восстановление оригинала возвращает работу |
| W03 | Windows VM | Portable local/system без elevation, portable TUN | Local/system доступны, TUN блокируется с понятной ошибкой |
| W04 | Windows VM | TUN: 10808, выбранный HTTP-порт, 11090, неверный пароль HTTP | 10808/11090 закрыты, HTTP без пароля/с неверным паролем отклонён |
| W05 | Windows VM | Local HTTP/SOCKS с неверным/верным паролем, reconnect | Без auth отказ; с текущим паролем успех; предыдущий пароль не работает |
| W06 | Windows VM | System proxy mode | WinINET работает, предупреждение о shared proxy видимо, SOCKS/metrics закрыты |
| W07 | Windows VM | Закрыть GUI, убить процесс MCAT, проверить список процессов | Job Object не оставляет Xray/validator; не утверждать, что сеть блокируется |
| W08 | Windows VM | При работающем VPN проверить MCAT dataPath и временные probe JSON | Новых plaintext конфигов нет; старые известные файлы удалены |
| W09 | Windows VM | Строгий TUN и включённый split/auto-RU | Подключение отклоняется без запуска core |
| W10 | Windows VM | Строгий TUN IPv4/IPv6, DNS UDP/TCP, DoH, STUN, QUIC | DNS идёт через туннель/DoH; остальной UDP блокируется; IPv6 не утекает |
| W11 | Windows VM | Два тестовых процесса, один excluded, другой included, многократное повторное использование UDP порта, IPv4/IPv6 | Ни один поток не наследует чужой запрещённый маршрут; обычный split пока не гарантирован |
| W12 | Windows VM | Xray crash, Wi-Fi/Ethernet change, sleep/wake, VPN reconnect, GUI crash, reboot | Независимый kill switch пока НЕ реализован; измерить и документировать прямой трафик |
| W13 | Windows VM | WSL2, Docker, Hyper-V, Tailscale, LAN | Проверить отдельно; текущий WFP ядра не гарантирует покрытие |
| A01 | Android 10+ | Установка APK, старый profile vault и TileConfig | Профиль сохранён, Android versionCode 4006003 |
| A02 | Android 10+ | Included/excluded apps, Wi-Fi/LTE, TCP/UDP/IPv6, DNS/Private DNS | Запрещённые маршруты не используются; не считать unit-test доказательством |
| A03 | Android 10+ | Известный shared UID, удаление/переустановка выбранного приложения | Неоднозначный UID отклоняется; активная политика invalidated |
| A04 | Android 10+ | Отказ CDN/Xray, исчерпание retries | Сервис удерживает TUN и UI blocked, если TUN был установлен; проверка внешним endpoint |
| A05 | Android 10+ | Enable Always-on, screen off, reboot+unlock, force stop, revoke permission | Системный restart работает с сохранённым профилем; в Lockdown нет прямого трафика |
| A06 | Android 10+ | Always-on Lockdown и split/auto-RU | Неподдерживаемое сочетание явно отклоняется; снять системный Lockdown вручную для восстановления |
| A07 | Android 10+ | HTTPS route probe в момент system Always-on start | Нет конфликта core; сценарий требует особого внимания, возможная гонка |
| A08 | Android 10+ | UDP port reuse, shared UID, Work Profile, IPv6 fragments, ICMP | Проверить native behavior; pre-routing firewall ещё не реализован |
| U01 | Обе | Подменить tag/filename/SHA256/подпись release notes, truncate package | Отказ обновления |
| U02 | Android | APK с другим signing cert, старым/равным versionCode | Отказ ещё до запуска PackageInstaller |
| U03 | Обе | Подписать 3 синтетических asset тестовым ключом | Проверить openssl и независимые Java/Windows verifier |
| C01 | GitHub | Уронить любой обязательный CTest/JVM test в тестовой ветке | Не запускаются packaging/publish jobs |
| C02 | GitHub | PR main и push main, tag matching version | PR только tests/CodeQL; main/tag сборки после gate |
| C03 | GitHub | QML обе оболочки, qwindows, watchdog | Оба теста реально навигируют 6 страниц; 25s timeout не отключён |

## Дополнение v4.6.1 — Android notification acceptance (не выполнено на устройстве)

| ID | Проверка | Ожидается |
|---|---|---|
| N01 | Android 10–12: запустить VPN, свернуть/закрыть Activity | Одно ongoing уведомление, доступна кнопка отключения, VPN работает без Activity |
| N02 | Android 13+: согласиться на POST_NOTIFICATIONS | Уведомление в шторке; нет повторных permission prompts |
| N03 | Android 13+: отказать; затем разрешить в Settings | VPN не падает от отказа; после разрешения уведомление видно при активном VPN |
| N04 | Контролируемый download и upload через VPN | Соответствующее направление изменяется; скорость пропорциональна объёму за фактический интервал |
| N05 | Трафик только через исключённое приложение | Не добавляется к VPN outbound counters; health traffic может создавать небольшое ненулевое значение |
| N06 | Нет трафика / длительная health-проверка | Нулевая измеренная скорость либо «Измерение трафика…» при устаревшем sample; нет старого значения после reconnect |
| N07 | Смена сети/переподключение/blocked | Корректный статус; скорость очищена; после нового ядра новый baseline |
| N08 | Нажать «Отключить» в уведомлении при закрытой Activity | Штатный stop, уведомление исчезает, не открывается Activity, повторные задачи не запускаются |
| N09 | Отключение при Always-on / Lockdown | OS policy соблюдена; возможный повторный запуск или отсутствие прямого интернета не выдаётся за обычное отключение |
| N10 | 50 циклов запуска/остановки, прерывание во время sample | Нет дубликатов, устаревших уведомлений, накопления задач или обращения к остановленному JNI core |
| N11 | Проверка loopback listener и логов | HTTP metrics/API не появляются; пароль, сервер, назначения и индивидуальные app IDs не выводятся в уведомление |
| N12 | Выключить канал уведомлений / lockscreen privacy | VPN продолжает работу; соблюдаются системные настройки приватности |

## Windows proxy recovery regression (4.6.1 fix)

| ID | Scenario | Expected |
| --- | --- | --- |
| P01 | WinINet manual proxy active; 10808 occupied; agree to disable | Windows proxy settings become direct; TUN continues startup without touching SOCKS listener |
| P02 | PAC/WPAD enabled; agree | Proxy flags cleared; saved archive not restored when MCAT stops |
| P03 | TUN/System Proxy with 10809 occupied | Free loopback HTTP port selected; native config and health checks agree; System Proxy points to selected port after health verification |
| P04 | Local Proxy with 10808 or 10809 occupied | Explicit conflict message; no external process termination or proxy takeover |
| P05 | Third-party app changes WinINet settings while confirmation dialog is open | Abort reset, no overwrite of changed configuration |
| P06 | External app changes WinINet while MCAT owns dynamic proxy | Stop preserves new third-party settings and archives old snapshot |
| P07 | MCAT listener lost/replaced after port selection | Ownership check prevents continuing with another listener; stop/recover according to existing policy |

P01–P07 require Windows integration tests, not run here. In System Proxy mode applications using their own sockets/settings can bypass WinINet; the reset is not a kill switch.

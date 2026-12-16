pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var ui
    readonly property var mcat: ui.backend
    readonly property var updater: ui.updateService
    readonly property string releaseRepository: ui.defaultRepository
    readonly property bool wide: availableWidth >= 730
    readonly property int inset: availableWidth < 360 ? 12 : 16
    readonly property bool tun: mcat.mode === "tun"
    clip: true
    contentWidth: availableWidth
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    ColumnLayout {
        width: page.availableWidth
        spacing: 14
        Label {
            text: "Настройки"
            font.pixelSize: 23
            font.bold: true
            Layout.leftMargin: page.inset
            Layout.topMargin: 16
        }
        GridLayout {
            columns: page.availableWidth >= 460 ? 2 : 1
            Layout.fillWidth: true
            Layout.leftMargin: page.inset
            Layout.rightMargin: page.inset
            columnSpacing: 14
            rowSpacing: 8
            Repeater {
                model: [2, 3]
                delegate: ActionButton {
                    id: link
                    ui: page.ui
                    required property int modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    text: ui.sections[modelData]
                    onClicked: ui.navigate(modelData)
                    contentItem: RowLayout {
                        spacing: 10
                        Image {
                            source: "qrc:/mcat/icons/" + link.ui.navigationIcons[link.modelData] + ".png"
                            Layout.preferredWidth: 20
                            Layout.preferredHeight: 20
                        }
                        Label {
                            text: link.text
                            font.pixelSize: 14
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                        }
                        Image {
                            source: "qrc:/mcat/icons/chevron.png"
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16
                        }
                    }
                }
            }
        }
        GridLayout {
            columns: page.wide ? 2 : 1
            Layout.fillWidth: true
            Layout.leftMargin: page.inset
            Layout.rightMargin: page.inset
            Layout.bottomMargin: 20
            rowSpacing: 14
            columnSpacing: 14
            SectionPanel {
                ui: page.ui
                heading: "Подключение"
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: 1
                McatSwitch {
                    ui: page.ui
                    Layout.fillWidth: true
                    text: "Автоматическое переподключение"
                    checked: page.mcat.autoReconnect
                    enabled: !page.mcat.busy
                    onToggled: page.mcat.autoReconnect = checked
                }
                SectionNote {
                    ui: page.ui
                    text: !page.mcat.android && page.tun
                        ? "При сбое ядра MCAT попытается восстановить подключение. Ошибки HTTPS-проверок сами по себе не перезапускают TUN. Ручное отключение отменяет повторы."
                        : "После нескольких неудачных HTTPS-проверок MCAT повторит подключение. Ручное отключение отменяет повторы. Это не Kill Switch."
                }
                Rectangle {
                    visible: page.tun
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    Layout.bottomMargin: 4
                    implicitHeight: 1
                    color: page.ui.outline
                }
                GridLayout {
                    columns: page.availableWidth < 360 ? 1 : 2
                    visible: page.tun
                    Layout.fillWidth: true
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Label { text: "MTU"; font.pixelSize: 14 }
                        SectionNote { ui: page.ui; text: "После переподключения" }
                    }
                    SpinBox {
                        Layout.fillWidth: page.availableWidth < 360
                        Accessible.name: "MTU"
                        from: 1280
                        to: 9000
                        stepSize: 20
                        value: page.mcat.mtu
                        editable: true
                        enabled: !page.mcat.busy
                        onValueModified: page.mcat.mtu = value
                    }
                }
                McatSwitch {
                    ui: page.ui
                    visible: page.tun
                    Layout.fillWidth: true
                    text: "Блокировать QUIC (UDP 443)"
                    checked: page.mcat.blockQuic
                    enabled: !page.mcat.busy
                    onToggled: page.mcat.blockQuic = checked
                }
                McatSwitch {
                    ui: page.ui
                    visible: page.tun
                    Layout.fillWidth: true
                    text: "DNS: только IPv4-ответы"
                    checked: page.mcat.ipv4Dns
                    enabled: !page.mcat.busy
                    onToggled: page.mcat.ipv4Dns = checked
                }
                McatSwitch {
                    ui: page.ui
                    visible: !page.mcat.android && page.tun
                    Layout.fillWidth: true
                    text: "Строгий TUN: WFP + DoH, без split/UDP"
                    checked: page.mcat.strict
                    enabled: !page.mcat.busy
                    onToggled: page.mcat.strict = checked
                }
                McatSwitch {
                    ui: page.ui
                    visible: !page.mcat.android && page.tun && page.mcat.strict
                    Layout.fillWidth: true
                    text: "Блокировать трафик при переподключении"
                    checked: page.mcat.reconnectGuard
                    enabled: !page.mcat.busy
                    onToggled: page.mcat.reconnectGuard = checked
                }
                SectionNote {
                    ui: page.ui
                    visible: !page.mcat.android && page.tun && page.mcat.strict && page.mcat.reconnectGuard
                    color: "#FFD18D"
                    text: "Экспериментально. Блокировка сохраняется, даже если автоповторы закончились. Чтобы снять блокировку, нажмите «Отключить» или закройте MCAT."
                }
                SectionNote {
                    ui: page.ui
                    visible: page.tun
                    text: page.mcat.android
                        ? "Android 10+: проверка UID, защищённый прокси. Always-on/Lockdown — экспериментальный режим Android. Для Lockdown отключите split и прямую маршрутизацию. Метрики временно недоступны."
                        : "TUN требует установки в Program Files и UAC. Строгий режим блокирует UDP, кроме перехваченного DNS. WFP ядра не является постоянным Kill Switch. Метрики временно недоступны."
                }
                SectionNote {
                    ui: page.ui
                    visible: !page.mcat.android && page.mcat.mode === "local"
                    text: "HTTP 10809 / SOCKS5 TCP 10808 · логин mcat · пароль меняется при каждом подключении"
                }
                McatSwitch {
                    id: showLocalSecret
                    ui: page.ui
                    Layout.fillWidth: true
                    visible: !page.mcat.android && page.mcat.mode === "local" && page.mcat.busy && page.mcat.localProxyPassword.length > 0
                    text: "Показать пароль текущего сеанса"
                    checked: false
                    onVisibleChanged: if (!visible) checked = false
                }
                McatField {
                    ui: page.ui
                    visible: showLocalSecret.visible && showLocalSecret.checked
                    Layout.fillWidth: true
                    readOnly: true
                    text: visible ? page.mcat.localProxyPassword : ""
                }
                SectionNote {
                    ui: page.ui
                    visible: !page.mcat.android && page.mcat.mode === "system"
                    text: "Совместимый системный HTTP-прокси: без авторизации, доступен другим локальным приложениям. Для изоляции используйте TUN."
                }
                Rectangle {
                    visible: !page.mcat.android
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    Layout.bottomMargin: 4
                    implicitHeight: 1
                    color: page.ui.outline
                }
                SectionNote { ui: page.ui; visible: !page.mcat.android; text: "Проверенное встроенное ядро Xray" }
                McatField {
                    ui: page.ui
                    visible: !page.mcat.android
                    Layout.fillWidth: true
                    text: page.mcat.xrayPath
                    readOnly: true
                }
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignTop
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 14
                SectionPanel {
                    ui: page.ui
                    heading: "Цвета интерфейса"
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: [
                                { label: "Фон", field: "backgroundColor" },
                                { label: "Карточки", field: "panelColor" },
                                { label: "Акцент", field: "accentColor" }
                            ]
                            delegate: ActionButton {
                                id: swatch
                                ui: page.ui
                                required property var modelData
                                readonly property color sample: ui.appearance[modelData.field]
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                leftPadding: 6
                                rightPadding: 6
                                text: modelData.label + " " + sample.toString()
                                Accessible.name: "Изменить цвет: " + text
                                onClicked: ui.dialogs.chooseColor(modelData.field)
                                contentItem: ColumnLayout {
                                    spacing: 4
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: 26
                                        radius: 6
                                        color: swatch.sample
                                        border.color: "#40FFFFFF"
                                    }
                                    Label {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: swatch.modelData.label
                                        font.pixelSize: 13
                                    }
                                    Small {
                                        ui: page.ui
                                        Layout.alignment: Qt.AlignHCenter
                                        text: swatch.sample.toString().toUpperCase()
                                        font.pixelSize: 11
                                    }
                                }
                            }
                        }
                    }
                    ActionButton {
                        ui: page.ui
                        text: "Вернуть исходные цвета"
                        Layout.fillWidth: true
                        onClicked: {
                            ui.appearance.backgroundColor = "#17102D"
                            ui.appearance.panelColor = "#2B1D50"
                            ui.appearance.accentColor = "#8B5CF6"
                        }
                    }
                    McatSwitch {
                        ui: page.ui
                        text: "Анимация капибары"
                        checked: ui.appearance.mascotAnimation
                        onToggled: ui.appearance.mascotAnimation = checked
                        Layout.fillWidth: true
                    }
                }
                SectionPanel {
                    ui: page.ui
                    heading: "Обновления · " + Qt.application.version
                    SectionNote { ui: page.ui; text: "GitHub: владелец/репозиторий" }
                    McatField {
                        ui: page.ui
                        id: repo
                        Layout.fillWidth: true
                        Accessible.name: "Репозиторий обновлений на GitHub"
                        text: ui.appearance.repository || page.releaseRepository
                        onEditingFinished: {
                            const source = text.trim() || page.releaseRepository
                            if (source !== ui.appearance.repository) {
                                ui.appearance.repository = source
                                page.updater.check(source)
                            }
                        }
                        enabled: !page.updater.busy
                    }
                    ActionButton {
                        ui: page.ui
                        text: "Проверить обновления"
                        Layout.fillWidth: true
                        enabled: !page.updater.busy
                        onClicked: page.updater.check(repo.text.trim() || page.releaseRepository)
                    }
                    SectionNote { ui: page.ui; text: page.updater.status; visible: text.length > 0 }
                    ActionButton {
                        ui: page.ui
                        visible: page.updater.version.length > 0
                        Layout.fillWidth: true
                        text: (page.updater.ready ? "Установить " : "Скачать ") + page.updater.version
                        enabled: !page.updater.busy && (!page.updater.ready || !page.mcat.busy)
                        onClicked: page.updater.ready ? page.updater.install() : page.updater.download()
                    }
                    SectionNote {
                        ui: page.ui
                        visible: page.updater.ready && page.mcat.busy
                        text: "Отключите VPN перед установкой."
                    }
                }
                SectionPanel {
                    ui: page.ui
                    heading: "Диагностика"
                    ActionButton {
                        ui: page.ui
                        text: "Тест Download / Upload (прокси)"
                        Layout.fillWidth: true
                        enabled: page.mcat.busy
                        onClicked: {
                            page.mcat.diagnose()
                            page.ui.navigate(5)
                        }
                    }
                    ActionButton {
                        ui: page.ui
                        visible: !page.mcat.android
                        text: "Проверить системный прокси"
                        Layout.fillWidth: true
                        enabled: !page.mcat.busy
                        onClicked: page.mcat.recoverProxy()
                    }
                }
                SectionPanel {
                    ui: page.ui
                    visible: page.mcat.android
                    heading: "Android"
                    SectionNote { ui: page.ui; text: "Добавьте MCAT VPN в шторке быстрых настроек. При включении откроется приложение." }
                    SectionNote { ui: page.ui; text: "Скорость и отключение доступны в уведомлении VPN. Android 13+: если уведомление скрыто, разрешите уведомления MCAT в системных настройках." }
                }
            }
        }
    }
}

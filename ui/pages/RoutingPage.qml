pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var ui
    readonly property var mcat: ui.backend
    readonly property bool wide: availableWidth >= 730
    readonly property int inset: availableWidth < 360 ? 12 : 16
    readonly property bool tun: mcat.mode === "tun"
    readonly property bool strictTun: tun && !mcat.android && mcat.strict
    readonly property bool manual: mcat.splitMode !== 0
    clip: true
    contentWidth: availableWidth
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    ColumnLayout {
        width: page.availableWidth
        spacing: 14
        Label {
            text: "Маршрутизация"
            font.pixelSize: 23
            font.bold: true
            Accessible.role: Accessible.Heading
            Layout.leftMargin: page.inset
            Layout.topMargin: 16
        }
        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: page.inset
            Layout.rightMargin: page.inset
            Layout.bottomMargin: 20
            columns: page.wide ? 2 : 1
            columnSpacing: 14
            rowSpacing: 14
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: 14
                SectionPanel {
                    ui: page.ui
                    heading: "Режим подключения"
                    SectionNote {
                        ui: page.ui
                        visible: page.mcat.android
                        text: "Android VPN · TUN"
                    }
                    ComboBox {
                        Layout.fillWidth: true
                        visible: !page.mcat.android
                        Accessible.name: "Режим подключения"
                        model: ["TUN", "Системный прокси", "Локальный прокси"]
                        currentIndex: page.tun ? 0 : page.mcat.mode === "system" ? 1 : 2
                        enabled: !page.mcat.busy
                        onActivated: function(index) { page.mcat.mode = ["tun", "system", "local"][index] }
                    }
                    SectionNote {
                        ui: page.ui
                        text: page.mcat.busy ? "Для изменения правил отключите VPN."
                            : page.tun ? "Правила применятся при следующем подключении."
                            : "В режиме прокси правила для приложений не действуют."
                    }
                    SectionNote {
                        ui: page.ui
                        visible: page.strictTun && (page.manual || page.mcat.autoRuSplit)
                        color: "#FFD18D"
                        text: "Строгий TUN не запустится с исключениями. Отключите прямые подключения и выберите «Без исключений» или измените режим в настройках."
                    }
                }
                SectionPanel {
                    ui: page.ui
                    heading: "Правила для сайтов"
                    McatSwitch {
                        ui: page.ui
                        Layout.fillWidth: true
                        text: "Российские сервисы напрямую"
                        checked: page.mcat.autoRuSplit
                        enabled: !page.mcat.busy
                        onToggled: page.mcat.autoRuSplit = checked
                    }
                    SectionNote {
                        ui: page.ui
                        text: "При включении .ru, .рф, .su и некоторые домены VK и Яндекса идут напрямую. Эти сайты видят ваш обычный IP."
                    }
                    SectionNote {
                        ui: page.ui
                        visible: page.mcat.autoRuSplit && page.tun
                        text: page.mcat.android ? "Правило действует для трафика, который проходит через MCAT."
                            : "Правило важнее исключений для приложений. DNS в TUN идёт через VPN."
                    }
                }
                SectionPanel {
                    ui: page.ui
                    visible: page.tun
                    heading: "Правила для приложений"
                    ComboBox {
                        Layout.fillWidth: true
                        Accessible.name: "Раздельное туннелирование"
                        model: ["Без исключений", "Выбранные напрямую", "Выбранные через VPN"]
                        currentIndex: page.mcat.splitMode
                        enabled: !page.mcat.busy
                        onActivated: function(index) { page.mcat.splitMode = index }
                    }
                    SectionNote {
                        ui: page.ui
                        text: !page.manual ? "Общие правила действуют для всех приложений."
                            : page.mcat.splitMode === 1 ? "Приложения из списка обходят VPN."
                            : "Только приложения из списка используют VPN. Остальные подключаются напрямую."
                    }
                    SectionNote {
                        ui: page.ui
                        visible: page.manual && page.mcat.splitApps.length === 0
                        color: "#FFD18D"
                        text: "Для подключения добавьте хотя бы одно приложение."
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        visible: page.manual
                        columns: page.availableWidth < 380 ? 1 : 2
                        columnSpacing: 8
                        rowSpacing: 6
                        McatField {
                            id: splitEntry
                            ui: page.ui
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            enabled: !page.mcat.busy
                            placeholderText: page.mcat.android ? "com.android.chrome" : "chrome.exe"
                            Accessible.name: page.mcat.android ? "Имя пакета" : "Имя или путь EXE"
                            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                            onAccepted: {
                                if (text.trim().length && page.mcat.addSplitApp(text))
                                    clear()
                            }
                        }
                        ActionButton {
                            ui: page.ui
                            Layout.fillWidth: page.availableWidth < 380
                            text: "Добавить"
                            enabled: !page.mcat.busy && splitEntry.text.trim().length > 0
                            onClicked: splitEntry.accepted()
                        }
                    }
                    ActionButton {
                        ui: page.ui
                        Layout.fillWidth: true
                        visible: page.manual
                        enabled: !page.mcat.busy
                        text: page.mcat.android ? "Выбрать приложение…" : "Выбрать EXE…"
                        onClicked: page.ui.dialogs.chooseSplitApp()
                    }
                    SectionNote {
                        ui: page.ui
                        visible: page.manual && text.length > 0
                        color: "#FFB4AB"
                        text: page.mcat.splitError
                    }
                    Repeater {
                        model: page.manual ? page.mcat.splitApps : []
                        delegate: RowLayout {
                            id: appRow
                            required property string modelData
                            required property int index
                            Layout.fillWidth: true
                            SectionNote {
                                ui: page.ui
                                wrapMode: Text.WrapAnywhere
                                text: appRow.modelData
                            }
                            ActionButton {
                                ui: page.ui
                                text: "Удалить"
                                Accessible.name: "Удалить " + appRow.modelData
                                enabled: !page.mcat.busy
                                onClicked: page.mcat.removeSplitApp(appRow.index)
                            }
                        }
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: 14
                SectionPanel {
                    ui: page.ui
                    heading: "Диагностика соединения"
                    SectionNote {
                        ui: page.ui
                        text: page.mcat.status
                        color: page.ui.statusColor
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    SectionNote { ui: page.ui; visible: text.length > 0; text: page.mcat.healthDetails }
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: page.ui.outline }
                    SectionNote {
                        ui: page.ui
                        text: "Задержка HTTPS: " + (page.mcat.probeLatencyMs >= 0 ? page.mcat.probeLatencyMs + " мс" : "—")
                    }
                    SectionNote {
                        ui: page.ui
                        text: "Последний подтверждённый IP прокси: " + (page.mcat.online ? page.mcat.ip : "—")
                    }
                    ActionButton {
                        ui: page.ui
                        visible: page.mcat.busy
                        Layout.fillWidth: true
                        text: "Повторить HTTPS-проверку"
                        onClicked: page.mcat.probe()
                    }
                    SectionNote {
                        ui: page.ui
                        text: "Проверка прокси не исключает утечки DNS или IPv6."
                    }
                    SectionNote {
                        ui: page.ui
                        visible: !page.mcat.android
                        color: page.mcat.reconnectGuardActive ? "#FFD18D" : page.ui.muted
                        text: page.mcat.reconnectGuardActive ? "Защита строгого TUN активна, пока работает MCAT."
                            : "После закрытия MCAT трафик не блокируется."
                    }
                }
                RouteChecks {
                    ui: page.ui
                    visible: !page.mcat.busy
                    allProfiles: false
                }
                ActionButton {
                    ui: page.ui
                    Layout.fillWidth: true
                    text: "Открыть настройки"
                    onClicked: page.ui.navigate(4)
                }
            }
        }
    }
}

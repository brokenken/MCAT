import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ScrollView {
    id: page
    required property var ui
    readonly property var mcat: ui.backend
    clip: true; contentWidth: availableWidth
    ColumnLayout {
        width: page.availableWidth; spacing: 12
        Label { text: "Маршрутизация"; font.pixelSize: 23; font.bold: true; Layout.leftMargin:16; Layout.topMargin:16 }
        Card {
            ui:page.ui; Layout.leftMargin:16; Layout.rightMargin:16; implicitHeight: connectionTools.implicitHeight+24
            ColumnLayout {
                id:connectionTools; anchors.fill:parent; anchors.margins:12; spacing:8
                Label { text:"Режим подключения"; font.bold:true }
                Small { ui:page.ui; visible:mcat.android; text:"Android VPN · TUN" }
                ComboBox { visible:!mcat.android; Layout.fillWidth:true; model:["TUN","Системный прокси","Локальный прокси"]; currentIndex:mcat.mode==="tun"?0:mcat.mode==="system"?1:2; enabled:!mcat.busy; onActivated:function(index){mcat.mode=["tun","system","local"][index]} }
                ActionButton { ui:page.ui; text:mcat.busy?"Проверить подключение":mcat.checkingEndpoints?"Проверяем серверы…":"Проверить серверы напрямую (TCP)"; Layout.fillWidth:true; enabled:mcat.busy || (!mcat.checkingEndpoints && mcat.profiles.length>0); onClicked:{ if(mcat.busy) mcat.probe(); else mcat.checkEndpoints() } }
                ActionButton { ui:page.ui; text:mcat.checkingRoutes?"Отменить HTTPS-проверку":"HTTPS-проверка до подключения"; Layout.fillWidth:true; enabled:!mcat.busy && mcat.profiles.length>0; onClicked:{ if(mcat.checkingRoutes) mcat.cancelRouteChecks(); else mcat.checkRoutes(mcat.selected-1) } }
            }
        }
        Card {
            ui:page.ui; Layout.leftMargin:16; Layout.rightMargin:16; implicitHeight: diagnosticCol.implicitHeight+24
            ColumnLayout {
                id:diagnosticCol; anchors.fill:parent; anchors.margins:12; spacing:8
                Label {text:"Диагностика соединения"; font.bold:true}
                Small {ui:page.ui; text:mcat.status; Layout.fillWidth:true}
                Small {ui:page.ui; text:mcat.healthDetails; Layout.fillWidth:true}
                Small {ui:page.ui; text:"Задержка HTTPS: "+(mcat.probeLatencyMs>=0?mcat.probeLatencyMs+" мс":"—"); Layout.fillWidth:true}
                Small {ui:page.ui; text:"Выходной IP прокси: "+mcat.ip; Layout.fillWidth:true}
                Small {ui:page.ui; text: mcat.reconnectGuardActive
                    ? "Защита строгого TUN активна, пока работает MCAT. HTTPS-проверка не подтверждает отсутствие утечек DNS/IPv6."
                    : "Проверка прокси не подтверждает отсутствие утечек DNS/IPv6. Постоянной блокировки вне сессии MCAT нет."; Layout.fillWidth:true}
                ActionButton {ui:page.ui; text:"Повторить HTTPS-проверку"; enabled:mcat.busy; Layout.fillWidth:true; onClicked:mcat.probe()}
            }
        }
        Small { ui: page.ui; text: "Выберите, какие подключения проходят через VPN. Изменения применяются после переподключения."; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16 }
                Card { ui: page.ui;
                    Layout.leftMargin: 16; Layout.rightMargin: 16
                    implicitHeight: autoSplitCol.implicitHeight + 24
                    ColumnLayout {
                        id: autoSplitCol; anchors.fill: parent; anchors.margins: 12; spacing: 6
                        Label { text: "Автоматический split tunneling"; font.bold: true; Layout.fillWidth: true; wrapMode: Text.Wrap }
                        RowLayout { Layout.fillWidth: true
                            Label { text: "Российские сервисы напрямую"; Layout.fillWidth: true; wrapMode: Text.Wrap }
                            McatSwitch { ui: page.ui; Accessible.name: "Российские сервисы напрямую"; checked: mcat.autoRuSplit; enabled: !mcat.busy; onToggled: mcat.autoRuSplit = checked }
                        }
                        Small { ui: page.ui; text: "Домены .ru, .рф, .su и известные домены VK/Яндекса идут напрямую (приоритет перед ручными правилами). Остальные — по настройкам VPN. Сервисы видят обычный IP. DNS в TUN остаётся через VPN. Применяется при следующем подключении."; Layout.fillWidth:true }
                    }
                }
                Card { ui: page.ui;
                    visible: mcat.mode === "tun"
                    Layout.leftMargin: 16; Layout.rightMargin: 16
                    implicitHeight: splitCol.implicitHeight + 24
                    ColumnLayout {
                        id: splitCol
                        anchors.fill: parent; anchors.margins: 12; spacing: 8

                        Label { text: "Раздельное туннелирование"; font.bold: true }
                        ComboBox {
                            Layout.fillWidth: true
                            model: ["Без ручных исключений", "Выбранные приложения напрямую",
                                    "Только выбранные приложения через VPN"]
                            currentIndex: mcat.splitMode
                            enabled: !mcat.busy
                            onActivated: function(index) { mcat.splitMode = index }
                        }
                        Small { ui: page.ui;
                            visible: mcat.splitMode !== 0
                            Layout.fillWidth: true
                            text: "Правила применятся при следующем подключении."
                        }
                        RowLayout {
                            visible: mcat.splitMode !== 0
                            Layout.fillWidth: true
                            McatField { ui: page.ui;
                                id: splitEntry
                                Layout.fillWidth: true
                                enabled: !mcat.busy
                                placeholderText: mcat.android ? "com.android.chrome" : "chrome.exe"
                                onAccepted: {
                                    if (text.trim().length && mcat.addSplitApp(text)) clear()
                                }
                            }
                            ActionButton { ui: page.ui;
                                text: "Добавить"
                                enabled: !mcat.busy && splitEntry.text.trim().length > 0
                                onClicked: splitEntry.accepted()
                            }
                        }
                        ActionButton { ui: page.ui;
                            visible: mcat.splitMode !== 0
                            enabled: !mcat.busy
                            text: mcat.android ? "Выбрать приложение…" : "Выбрать EXE…"
                            onClicked: {
                                ui.dialogs.chooseSplitApp()
                            }
                        }
                        Small { ui: page.ui;
                            visible: mcat.splitMode !== 0 && mcat.splitError.length > 0
                            Layout.fillWidth: true
                            color: "#ffb4ab"
                            text: mcat.splitError
                        }
                        Repeater {
                            model: mcat.splitMode === 0 ? [] : mcat.splitApps
                            delegate: RowLayout {
                                required property string modelData
                                required property int index
                                Layout.fillWidth: true
                                Small { ui: page.ui; text: modelData; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
                                ActionButton { ui: page.ui; text: "Удалить"; enabled: !mcat.busy; onClicked: mcat.removeSplitApp(index) }
                            }
                        }
                    }
                }
        Item { Layout.preferredHeight: 12 }
    }
}

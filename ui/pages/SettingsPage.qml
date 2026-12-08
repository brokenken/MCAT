import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ScrollView {
    id: page
    required property var ui
    readonly property var mcat: ui.backend
    readonly property var updater: ui.updateService
    readonly property string releaseRepository: ui.defaultRepository
     clip:true; contentWidth:availableWidth
    ColumnLayout { width:page.availableWidth; spacing:12
        Label {text:"Настройки"; font.pixelSize:23;font.bold:true; Layout.leftMargin:16;Layout.topMargin:16}
        ActionButton { ui:page.ui; text:"Маршрутизация →"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; onClicked:ui.navigate(2) }
        ActionButton { ui:page.ui; text:"Подписки →"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; onClicked:ui.navigate(3) }
        Card { ui: page.ui;
            Layout.leftMargin:16; Layout.rightMargin:16; implicitHeight: customization.implicitHeight+24
            ColumnLayout {
                id: customization
                anchors.fill: parent; anchors.margins:12
                Label { text: "Цвета интерфейса"; font.bold:true }
                Repeater {
                    model: [{label:"Фон", field:"backgroundColor"}, {label:"Карточки", field:"panelColor"}, {label:"Акцент", field:"accentColor"}]
                    delegate: ActionButton { ui: page.ui;
                        required property var modelData
                        Layout.fillWidth:true
                        text: modelData.label + "   " + ui.appearance[modelData.field].toString()
                        onClicked: {
                            ui.dialogs.chooseColor(modelData.field)
                        }
                    }
                }
                ActionButton { ui: page.ui;
                    text: "Вернуть исходные цвета"
                    onClicked: {
                        ui.appearance.backgroundColor = "#17102D"
                        ui.appearance.panelColor = "#2B1D50"
                        ui.appearance.accentColor = "#8B5CF6"
                    }
                }
                McatSwitch { ui:page.ui; text:"Анимация капибары"; checked:ui.appearance.mascotAnimation; onToggled:ui.appearance.mascotAnimation=checked; Layout.fillWidth:true }
                Label { text: "Обновления · " + Qt.application.version; font.bold:true }
                McatField { ui: page.ui;
                    id: repo
                    Layout.fillWidth:true
                    placeholderText: "GitHub: владелец/репозиторий"
                    text: ui.appearance.repository || releaseRepository
                    onEditingFinished: {
                        const source = text.trim() || releaseRepository
                        if (source !== ui.appearance.repository) {
                            ui.appearance.repository = source
                            updater.check(source)
                        }
                    }
                    enabled: !updater.busy
                }
                ActionButton { ui: page.ui;
                    text: "Проверить обновления"
                    enabled: !updater.busy
                    onClicked: updater.check(repo.text.trim() || releaseRepository)
                }
                Small { ui: page.ui; text: updater.status; Layout.fillWidth: true }
                ActionButton { ui: page.ui;
                    visible: updater.version.length > 0
                    text: updater.ready ? "Установить " + updater.version : "Скачать " + updater.version
                    enabled: !updater.busy && (!updater.ready || !mcat.busy)
                    onClicked: updater.ready ? updater.install() : updater.download()
                }
                Small { ui: page.ui;
                    visible: updater.ready && mcat.busy
                    text: "Отключите VPN перед установкой."
                }
            }
        }
        Card { ui: page.ui; Layout.leftMargin:16;Layout.rightMargin:16;implicitHeight:settingsCol.implicitHeight+24
            ColumnLayout {id:settingsCol;anchors.fill:parent;anchors.margins:12;spacing:8
                Small { ui: page.ui;visible:!mcat.android;text:"Проверенное встроенное ядро Xray"; Layout.fillWidth:true }
                McatField { ui: page.ui;visible:!mcat.android;Layout.fillWidth:true;text:mcat.xrayPath;readOnly:true }
                Small { ui: page.ui;visible:!mcat.android && mcat.mode === "local";text:"HTTP 10809 / SOCKS5 TCP 10808 · логин mcat · пароль меняется при каждом подключении";Layout.fillWidth:true }
                McatSwitch { id:showLocalSecret; ui:page.ui;visible:!mcat.android && mcat.mode === "local" && mcat.busy && mcat.localProxyPassword.length > 0;text:"Показать пароль текущего сеанса";checked:false;onVisibleChanged:if(!visible) checked=false;Layout.fillWidth:true }
                McatField { ui: page.ui;visible:showLocalSecret.visible && showLocalSecret.checked;Layout.fillWidth:true;readOnly:true;echoMode:TextInput.Normal;text:visible?mcat.localProxyPassword:"" }
                Small { ui: page.ui;visible:!mcat.android && mcat.mode === "system";text:"Совместимый системный HTTP-прокси: без авторизации, доступен другим локальным приложениям. Для изоляции используйте TUN.";Layout.fillWidth:true }
                Small { ui: page.ui;visible: mcat.mode === "tun";text:"MTU · изменение после переподключения"}
                SpinBox {visible: mcat.mode === "tun";from:1280;to:9000;stepSize:20;value:mcat.mtu;editable:true;enabled:!mcat.busy;onValueModified:mcat.mtu=value;Layout.fillWidth:true}
                McatSwitch { ui: page.ui;text:"Автоматическое переподключение";checked:mcat.autoReconnect;enabled:!mcat.busy;onToggled:mcat.autoReconnect=checked;Layout.fillWidth:true}
                Small { ui: page.ui;text:"Восстановление после нескольких неудачных HTTPS-проверок. Ручное отключение отменяет повторы. Не является Kill Switch.";Layout.fillWidth:true}
                Small { ui: page.ui;visible:mcat.android;text:"Android: добавьте MCAT VPN в шторке быстрых настроек. При включении откроется приложение.";Layout.fillWidth:true}
                Small { ui: page.ui;visible:mcat.android;text:"Скорость и отключение доступны в уведомлении VPN. Android 13+: если уведомление скрыто, разрешите уведомления MCAT в системных настройках.";Layout.fillWidth:true}
                McatSwitch { ui: page.ui;visible: mcat.mode === "tun";text:"Блокировать QUIC (UDP 443)";checked:mcat.blockQuic;enabled:!mcat.busy;onToggled:mcat.blockQuic=checked;Layout.fillWidth:true}
                McatSwitch { ui: page.ui;visible: mcat.mode === "tun";text:"DNS: только IPv4-ответы";checked:mcat.ipv4Dns;enabled:!mcat.busy;onToggled:mcat.ipv4Dns=checked;Layout.fillWidth:true}
                McatSwitch { ui: page.ui;visible: !mcat.android && mcat.mode === "tun";text:"Строгий TUN: WFP + DoH, без split/UDP";checked:mcat.strict;enabled:!mcat.busy;onToggled:mcat.strict=checked;Layout.fillWidth:true}
                McatSwitch {
                    ui: page.ui
                    visible: !mcat.android && mcat.mode === "tun" && mcat.strict
                    text: "Блокировать трафик при переподключении"
                    checked: mcat.reconnectGuard
                    enabled: !mcat.busy
                    onToggled: mcat.reconnectGuard = checked
                    Layout.fillWidth: true
                }
                Small {
                    ui: page.ui
                    visible: !mcat.android && mcat.mode === "tun" && mcat.strict && mcat.reconnectGuard
                    text: "Экспериментально. Блокировка сохраняется, даже если автоповторы закончились. Чтобы снять блокировку, нажмите «Отключить» или закройте MCAT."
                    Layout.fillWidth: true
                }
                Small { ui: page.ui;text:mcat.android?"Android 10+: проверка UID, защищённый прокси. Always-on/Lockdown — экспериментальный режим Android. Для Lockdown отключите split и прямую маршрутизацию. Метрики временно недоступны.":"TUN требует установки в Program Files и UAC. Строгий режим блокирует UDP, кроме перехваченного DNS. WFP ядра не является постоянным Kill Switch. Метрики временно недоступны.";Layout.fillWidth:true}
            }
        }
        ActionButton { ui: page.ui;text:"Тест Download / Upload (прокси)";Layout.fillWidth:true;Layout.leftMargin:16;Layout.rightMargin:16;enabled:mcat.busy;onClicked:{mcat.diagnose();ui.tab=5}}
        ActionButton { ui: page.ui;visible:!mcat.android;text:"Проверить системный прокси";Layout.fillWidth:true;Layout.leftMargin:16;Layout.rightMargin:16;enabled:!mcat.busy;onClicked:mcat.recoverProxy()}
    }
}

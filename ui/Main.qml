import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtCore
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: win
    visible: true
    width: 440; height: 780
    title: "MCAT " + Qt.application.version
    color: appearance.backgroundColor
    Material.theme: Material.Dark
    Material.accent: appearance.accentColor
    property color panel: appearance.panelColor
    property color muted: "#9aa8bd"
    Settings {
        id: appearance
        category: "interface"
        property color backgroundColor: "#10141e"
        property color panelColor: "#1c2331"
        property color accentColor: "#9aafff"
        property string repository: releaseRepository
    }
    ColorDialog {
        id: picker
        property string field
        title: "Выберите цвет"
        onAccepted: appearance[field] = selectedColor
    }
    Component.onCompleted: Qt.callLater(function() {
        updater.check(appearance.repository.trim() || releaseRepository)
    })
    Connections {
        target: updater
        function onAvailable() { updatePrompt.open() }
    }
    Dialog {
        id: updatePrompt
        anchors.centerIn: parent
        modal: true
        title: "Доступно обновление " + updater.version
        standardButtons: Dialog.Yes | Dialog.No
        Label { text: "Скачать обновление MCAT?" }
        onAccepted: { win.tab = 2; updater.download() }
    }
    property int tab: 0
    onClosing: function(event) { if (!mcat.android) mcat.stop() }
    header: ToolBar {
        background: Rectangle { color: Qt.darker(appearance.panelColor, 1.15) }
        RowLayout { anchors.fill: parent; anchors.leftMargin: 20; anchors.rightMargin: 20
            Label { text: "MCAT"; font.pixelSize: 24; font.bold: true; color: "#e7edff"; Layout.fillWidth: true }
            Label { text: Qt.application.version + "  /  " + (mcat.android ? "ANDROID" : "WINDOWS"); color: win.muted; font.pixelSize: 11 }
        }
    }
    component Card: Rectangle { color: win.panel; radius: 16; Layout.fillWidth: true }
    component Small: Label { color: win.muted; font.pixelSize: 12; wrapMode: Text.Wrap }
    StackLayout {
        anchors.fill: parent; currentIndex: win.tab
        ScrollView {
            id: home; clip: true; contentWidth: availableWidth
            ColumnLayout {
                width: home.availableWidth; spacing: 15
                Item { Layout.preferredHeight: 10 }
                Label { text: mcat.status; color: mcat.online ? "#87e7b9" : "#e1e8fa"; font.pixelSize: 22; font.bold: true; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; Layout.fillWidth: true; Layout.leftMargin: 12; Layout.rightMargin: 12 }
                Small { text: mcat.duration; Layout.alignment: Qt.AlignHCenter; font.pixelSize: 16 }
                Item {
                    Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 176; Layout.preferredHeight: 176
                    Rectangle { anchors.fill: parent; radius: width/2; color: "transparent"; border.color: mcat.online ? "#315b50" : Qt.darker(appearance.accentColor, 1.8); border.width: 1 }
                    Button {
                        id: power; anchors.centerIn: parent; width: 148; height: 148
                        text: mcat.busy ? "Отключить" : "Подключить"; Accessible.name: text; enabled: mcat.busy || (!mcat.checkingRoutes && !mcat.subscriptionBusy)
                        background: Rectangle { radius: width/2; color: mcat.online ? "#254e43" : Qt.tint(win.panel, Qt.rgba(appearance.accentColor.r, appearance.accentColor.g, appearance.accentColor.b, 0.18)); border.color: mcat.online ? "#86e6b6" : appearance.accentColor; border.width: 2 }
                        contentItem: Canvas {
                            id: powerGlyph
                            onPaint: { var c=getContext("2d"); c.clearRect(0,0,width,height); c.strokeStyle=mcat.online?"#b9f8d8":appearance.accentColor; c.lineWidth=7; c.lineCap="round"; var x=width/2; var y=height/2; c.beginPath(); c.arc(x,y,30,-Math.PI/3,4*Math.PI/3,false); c.stroke(); c.beginPath(); c.moveTo(x,y-40);c.lineTo(x,y-4);c.stroke() }
                            Connections { target:appearance; function onAccentColorChanged(){powerGlyph.requestPaint()} }
                            Connections { target:mcat; function onChanged(){powerGlyph.requestPaint()} }
                        }
                        onClicked: mcat.toggle()
                    }
                }
                Small { text: mcat.busy ? "Нажмите для отключения" : mcat.checkingRoutes ? "Идёт HTTPS-проверка профилей" : "Нажмите для подключения"; Layout.alignment: Qt.AlignHCenter }
                Card {
                    Layout.leftMargin: 16; Layout.rightMargin: 16; implicitHeight: routeCol.implicitHeight+26
                    ColumnLayout { id: routeCol; anchors.fill: parent; anchors.margins: 13; spacing: 5
                        Small { text: "МАРШРУТ" }
                        ComboBox { Layout.fillWidth: true; model: mcat.names; currentIndex: mcat.selected; enabled: !mcat.busy; onActivated: function(index){mcat.selected=index} }
                        Small { visible: mcat.selected > 0 && mcat.selected <= mcat.profiles.length; text: visible ? "TCP до сервера: " + mcat.profiles[mcat.selected - 1].endpoint : ""; Layout.fillWidth:true }
                        Small { visible: mcat.selected > 0 && mcat.selected <= mcat.profiles.length; text: visible ? "HTTPS до подключения: " + mcat.profiles[mcat.selected - 1].preflight : ""; Layout.fillWidth:true }
                        Small { text: mcat.android ? "Android VPN · TUN" : "Режим подключения" }
                        ComboBox { visible: !mcat.android; Layout.fillWidth: true; model: ["TUN", "Системный прокси", "Локальный прокси"]; currentIndex: mcat.mode==="tun"?0:mcat.mode==="system"?1:2; enabled: !mcat.busy; onActivated: function(index){mcat.mode=["tun","system","local"][index]} }
                    }
                }
                Card {
                    Layout.leftMargin: 16; Layout.rightMargin: 16; implicitHeight: speedCol.implicitHeight+28
                    ColumnLayout { id: speedCol; anchors.fill: parent; anchors.margins: 14; spacing: 12
                        RowLayout { Layout.fillWidth: true
                            ColumnLayout { Layout.fillWidth: true; Small {text:"↓ VPN · загрузка"} Label {text:mcat.speedDown; font.pixelSize:19;color:appearance.accentColor} }
                            ColumnLayout { Layout.fillWidth: true; Small {text:"↑ VPN · отдача"} Label {text:mcat.speedUp; font.pixelSize:19;color:"#86e7b7"} }
                        }
                        Rectangle { Layout.fillWidth: true; height: 1; color: "#364151" }
                        RowLayout { Layout.fillWidth: true; Small { text: "Выходной IP (прокси)"; Layout.fillWidth: true } Label { text:mcat.ip; font.pixelSize:14 } }
                    }
                }
                Button { text: mcat.busy ? "Проверить подключение" : mcat.checkingEndpoints ? "Проверяем серверы…" : "Проверить серверы (TCP)"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; enabled:mcat.busy || (!mcat.checkingEndpoints && mcat.profiles.length > 0); onClicked: { if (mcat.busy) mcat.probe(); else mcat.checkEndpoints() } }
                Button { text: mcat.checkingRoutes ? "Отменить HTTPS-проверку" : "HTTPS-проверка до подключения"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; enabled:!mcat.busy && mcat.profiles.length > 0; onClicked: { if (mcat.checkingRoutes) mcat.cancelRouteChecks(); else mcat.checkRoutes(mcat.selected - 1) } }
                Item { Layout.preferredHeight: 8 }
            }
        }
        ScrollView {
            id: routes; clip:true; contentWidth:availableWidth
            ColumnLayout { width:routes.availableWidth; spacing:12
                Label { text:"VPN-профили"; font.pixelSize:23; font.bold:true; Layout.leftMargin:16; Layout.topMargin:16 }
                Small { text:"VLESS: WS/XHTTP + TLS или TCP/RAW + REALITY (Vision). Один профиль на строку."; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16 }
                Card {
                    Layout.leftMargin:16; Layout.rightMargin:16; implicitHeight:subscriptionCol.implicitHeight+24
                    ColumnLayout { id:subscriptionCol; anchors.fill:parent; anchors.margins:12; spacing:6
                        Label { text:"Персональный доступ"; font.bold:true; Layout.fillWidth:true }
                        Small { text:mcat.subscriptionActive ? "Подписка активна · профили обновляются при запуске" : "Вставьте персональную HTTPS-ссылку от администратора"; Layout.fillWidth:true }
                        TextField { id:subscriptionInput; placeholderText:"HTTPS-ключ доступа"; echoMode:TextInput.Password; Layout.fillWidth:true; enabled:!mcat.busy && !mcat.subscriptionBusy && !mcat.checkingRoutes; inputMethodHints:Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase }
                        Button { text:"Активировать"; Layout.fillWidth:true; enabled:subscriptionInput.text.length>0 && !mcat.busy && !mcat.subscriptionBusy && !mcat.checkingRoutes; onClicked:{mcat.activateSubscription(subscriptionInput.text);subscriptionInput.clear()} }
                        Button { text:"Обновить подписку"; visible:mcat.subscriptionActive; Layout.fillWidth:true; enabled:!mcat.busy && !mcat.subscriptionBusy && !mcat.checkingRoutes; onClicked:mcat.refreshSubscription() }
                        Button { text:"Удалить подписку"; visible:mcat.subscriptionActive; Layout.fillWidth:true; enabled:!mcat.busy && !mcat.subscriptionBusy && !mcat.checkingRoutes; onClicked:mcat.removeSubscription() }
                        Small { text:mcat.subscriptionStatus; visible:text.length>0; Layout.fillWidth:true }
                    }
                }
                Button {
                    text: "Добавить из буфера обмена"
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    enabled: !mcat.busy && !mcat.checkingRoutes && !mcat.subscriptionBusy
                    onClicked: mcat.importClipboard()
                }
                Shortcut { sequence: StandardKey.Paste; enabled: win.tab === 1 && !mcat.busy && !mcat.checkingRoutes; onActivated: mcat.importClipboard() }
                Small { text: mcat.status; visible: !mcat.busy && (mcat.status.startsWith("Ошибка импорта") || mcat.status.startsWith("Добавлено профилей") || mcat.status === "Профили уже добавлены"); Layout.fillWidth: true; Layout.leftMargin:16; Layout.rightMargin:16 }
                Button { text: mcat.checkingEndpoints ? "Проверяем серверы…" : "Обновить TCP-отклик"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; enabled:!mcat.busy && !mcat.checkingEndpoints && mcat.profiles.length > 0; onClicked:mcat.checkEndpoints() }
                Button { text: mcat.checkingRoutes ? "Отменить HTTPS-проверку" : "HTTPS-проверка всех профилей"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; enabled:!mcat.busy && mcat.profiles.length > 0; onClicked: { if (mcat.checkingRoutes) mcat.cancelRouteChecks(); else mcat.checkRoutes(-1) } }
                Small { text: "TCP измеряется автоматически. HTTPS-проверка запускает отдельный Xray без TUN и проходит через весь выбранный маршрут. Профили проверяются по очереди; на Android отмена завершит текущий запрос."; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16 }
                Repeater { model:mcat.profiles
                    delegate: Card { required property var modelData; required property int index; Layout.leftMargin:16; Layout.rightMargin:16; implicitHeight:rowCol.implicitHeight+24
                        ColumnLayout { id:rowCol; anchors.fill:parent; anchors.margins:12; spacing:4
                            Label {text:modelData.title; font.bold:true; Layout.fillWidth:true; elide:Text.ElideRight }
                            Small {text:modelData.host+" · "+modelData.transport+(modelData.managed ? " · Подписка" : ""); Layout.fillWidth:true}
                            Small {text:"TCP до сервера: "+modelData.endpoint; Layout.fillWidth:true}
                            Small {text:"HTTPS до подключения: "+modelData.preflight; Layout.fillWidth:true}
                            Small {text:"HTTPS через активный маршрут: "+modelData.health+" · За месяц: "+modelData.traffic; Layout.fillWidth:true}
                            Button { text:"Проверить HTTPS"; enabled:!mcat.busy && !mcat.checkingRoutes; onClicked:mcat.checkRoutes(index) }
                            RowLayout { Button{text:"↑";enabled:!modelData.managed&&!mcat.busy&&index>0;onClicked:mcat.move(index,-1)} Button{text:"↓";enabled:!modelData.managed&&!mcat.busy&&index<mcat.profiles.length-1;onClicked:mcat.move(index,1)} Item{Layout.fillWidth:true} Button{text:"Удалить";enabled:!modelData.managed&&!mcat.busy && !mcat.checkingRoutes && !mcat.subscriptionBusy;onClicked:mcat.remove(index)} }
                        }
                    }
                }
                Item { Layout.preferredHeight: 12 }
            }
        }
        ScrollView {
            id: prefs; clip:true; contentWidth:availableWidth
            ColumnLayout { width:prefs.availableWidth; spacing:12
                Label {text:"Настройки"; font.pixelSize:23;font.bold:true; Layout.leftMargin:16;Layout.topMargin:16}
                Card {
                    Layout.leftMargin:16; Layout.rightMargin:16; implicitHeight: customization.implicitHeight+24
                    ColumnLayout {
                        id: customization
                        anchors.fill: parent; anchors.margins:12
                        Label { text: "Цвета интерфейса"; font.bold:true }
                        Repeater {
                            model: [{label:"Фон", field:"backgroundColor"}, {label:"Карточки", field:"panelColor"}, {label:"Акцент", field:"accentColor"}]
                            delegate: Button {
                                required property var modelData
                                Layout.fillWidth:true
                                text: modelData.label + "   " + appearance[modelData.field].toString()
                                onClicked: {
                                    picker.field = modelData.field
                                    picker.selectedColor = appearance[picker.field]
                                    picker.open()
                                }
                            }
                        }
                        Button {
                            text: "Вернуть исходные цвета"
                            onClicked: {
                                appearance.backgroundColor = "#10141e"
                                appearance.panelColor = "#1c2331"
                                appearance.accentColor = "#9aafff"
                            }
                        }
                        Label { text: "Обновления · " + Qt.application.version; font.bold:true }
                        TextField {
                            id: repo
                            Layout.fillWidth:true
                            placeholderText: "GitHub: владелец/репозиторий"
                            text: appearance.repository || releaseRepository
                            onEditingFinished: {
                                const source = text.trim() || releaseRepository
                                if (source !== appearance.repository) {
                                    appearance.repository = source
                                    updater.check(source)
                                }
                            }
                            enabled: !updater.busy
                        }
                        Button {
                            text: "Проверить обновления"
                            enabled: !updater.busy
                            onClicked: updater.check(repo.text.trim() || releaseRepository)
                        }
                        Small { text: updater.status; Layout.fillWidth: true }
                        Button {
                            visible: updater.version.length > 0
                            text: updater.ready ? "Установить " + updater.version : "Скачать " + updater.version
                            enabled: !updater.busy && (!updater.ready || !mcat.busy)
                            onClicked: updater.ready ? updater.install() : updater.download()
                        }
                        Small {
                            visible: updater.ready && mcat.busy
                            text: "Отключите VPN перед установкой."
                        }
                    }
                }
                Card { Layout.leftMargin:16;Layout.rightMargin:16;implicitHeight:settingsCol.implicitHeight+24
                    ColumnLayout {id:settingsCol;anchors.fill:parent;anchors.margins:12;spacing:8
                        Small {visible:!mcat.android;text:"Путь к xray.exe (Wintun AMD64 рядом)"}
                        TextField {visible:!mcat.android; Layout.fillWidth:true;text:mcat.xrayPath;enabled:!mcat.busy;onEditingFinished:mcat.xrayPath=text}
                        Button {visible:!mcat.android;text:"Выбрать Xray…";enabled:!mcat.busy;onClicked:chooser.open()}
                        Small {visible: mcat.mode === "tun";text:"MTU · изменение после переподключения"}
                        SpinBox {visible: mcat.mode === "tun";from:1280;to:9000;stepSize:20;value:mcat.mtu;editable:true;enabled:!mcat.busy;onValueModified:mcat.mtu=value;Layout.fillWidth:true}
                        Switch {text:"Автоматическое переподключение";checked:mcat.autoReconnect;enabled:!mcat.busy;onToggled:mcat.autoReconnect=checked;Layout.fillWidth:true}
                        Small {text:"Восстановление после нескольких неудачных HTTPS-проверок. Ручное отключение отменяет повторы. Не является Kill Switch.";Layout.fillWidth:true}
                        Small {visible:mcat.android;text:"Android: добавьте MCAT VPN в шторке быстрых настроек. При включении откроется приложение.";Layout.fillWidth:true}
                        Switch {visible: mcat.mode === "tun";text:"Блокировать QUIC (UDP 443)";checked:mcat.blockQuic;enabled:!mcat.busy;onToggled:mcat.blockQuic=checked;Layout.fillWidth:true}
                        Switch {visible: mcat.mode === "tun";text:"DNS: только IPv4-ответы";checked:mcat.ipv4Dns;enabled:!mcat.busy;onToggled:mcat.ipv4Dns=checked;Layout.fillWidth:true}
                        Switch {visible: !mcat.android && mcat.mode === "tun";text:"WFP: защита при активном TUN";checked:mcat.strict;enabled:!mcat.busy;onToggled:mcat.strict=checked;Layout.fillWidth:true}
                        Small {text:mcat.android?"Android: сам MCAT исключён из VPN. Always-on и постоянная блокировка не поддерживаются.":"Windows TUN требует прав администратора. WFP не является постоянным kill switch.";Layout.fillWidth:true}
                    }
                }
                Card {
                    Layout.leftMargin: 16; Layout.rightMargin: 16
                    implicitHeight: autoSplitCol.implicitHeight + 24
                    ColumnLayout {
                        id: autoSplitCol; anchors.fill: parent; anchors.margins: 12; spacing: 6
                        Label { text: "Автоматический split tunneling"; font.bold: true; Layout.fillWidth: true; wrapMode: Text.Wrap }
                        RowLayout { Layout.fillWidth: true
                            Label { text: "Российские сервисы напрямую"; Layout.fillWidth: true; wrapMode: Text.Wrap }
                            Switch { Accessible.name: "Российские сервисы напрямую"; checked: mcat.autoRuSplit; enabled: !mcat.busy; onToggled: mcat.autoRuSplit = checked }
                        }
                        Small { text: "Домены .ru, .рф, .su и известные домены VK/Яндекса идут напрямую (приоритет перед ручными правилами). Остальные — по настройкам VPN. Сервисы видят обычный IP. DNS в TUN остаётся через VPN. Применяется при следующем подключении."; Layout.fillWidth:true }
                    }
                }
                Card {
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
                        Small {
                            visible: mcat.splitMode !== 0
                            Layout.fillWidth: true
                            text: "Правила применятся при следующем подключении."
                        }
                        RowLayout {
                            visible: mcat.splitMode !== 0
                            Layout.fillWidth: true
                            TextField {
                                id: splitEntry
                                Layout.fillWidth: true
                                enabled: !mcat.busy
                                placeholderText: mcat.android ? "com.android.chrome" : "chrome.exe"
                                onAccepted: {
                                    if (text.trim().length && mcat.addSplitApp(text)) clear()
                                }
                            }
                            Button {
                                text: "Добавить"
                                enabled: !mcat.busy && splitEntry.text.trim().length > 0
                                onClicked: splitEntry.accepted()
                            }
                        }
                        Button {
                            visible: mcat.splitMode !== 0
                            enabled: !mcat.busy
                            text: mcat.android ? "Выбрать приложение…" : "Выбрать EXE…"
                            onClicked: {
                                if (mcat.android) {
                                    appPicker.apps = mcat.installedApps()
                                    appPicker.open()
                                } else {
                                    exePicker.open()
                                }
                            }
                        }
                        Small {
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
                                Small { text: modelData; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere }
                                Button { text: "Удалить"; enabled: !mcat.busy; onClicked: mcat.removeSplitApp(index) }
                            }
                        }
                    }
                }
                Button {text:"Тест Download / Upload (прокси)";Layout.fillWidth:true;Layout.leftMargin:16;Layout.rightMargin:16;enabled:mcat.busy;onClicked:{mcat.diagnose();win.tab=3}}
                Button {visible:!mcat.android;text:"Восстановить системный прокси";Layout.fillWidth:true;Layout.leftMargin:16;Layout.rightMargin:16;enabled:!mcat.busy;onClicked:mcat.recoverProxy()}
            }
        }
        ColumnLayout {
            id: journalPane
            property bool paused: false
            property string snapshot: ""
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 12
                Label { text: "Журнал"; font.pixelSize: 23; font.bold: true; Layout.fillWidth: true }
                Button {
                    text: journalPane.paused ? "Продолжить" : "Пауза"
                    onClicked: {
                        if (!journalPane.paused)
                            journalPane.snapshot = mcat.journal
                        journalPane.paused = !journalPane.paused
                    }
                }
                Button {
                    text: "Очистить"
                    onClicked: { mcat.clearLog(); journalPane.snapshot = "" }
                }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 12
                TextArea {
                    text: journalPane.paused ? journalPane.snapshot : mcat.journal
                    textFormat: TextEdit.PlainText
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    font.family: "monospace"
                    font.pixelSize: 12
                }
            }
        }
    }
    footer: TabBar { currentIndex:win.tab; onCurrentIndexChanged:win.tab=currentIndex; background:Rectangle{color:Qt.darker(appearance.panelColor, 1.15)} TabButton{text:"Главная"} TabButton{text:"Профили"} TabButton{text:"Настройки"} TabButton{text:"Журнал"} }
    FileDialog {id:chooser;title:"Выберите xray.exe";nameFilters:["Xray (xray.exe)"];onAccepted: mcat.pickXray(selectedFile)}
    FileDialog {
        id: exePicker
        title: "Выберите исполняемый файл приложения"
        nameFilters: ["Программы (*.exe)"]
        onAccepted: mcat.pickSplitExecutable(selectedFile)
    }
    Dialog {
        id: appPicker
        title: "Выберите приложение"
        modal: true
        standardButtons: Dialog.Cancel
        anchors.centerIn: parent
        width: Math.min(win.width - 28, 430)
        height: Math.min(win.height - 60, 560)
        property var apps: []
        onOpened: appSearch.clear()
        contentItem: ColumnLayout {
            TextField { id: appSearch; Layout.fillWidth: true; placeholderText: "Поиск"; onTextChanged: appList.positionViewAtBeginning() }
            ListView {
                id: appList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: {
                    const query = appSearch.text.trim().toLowerCase()
                    return appPicker.apps.filter(app => app.label.toLowerCase().includes(query)
                                                        || app.name.toLowerCase().includes(query))
                }
                delegate: ItemDelegate {
                    required property var modelData
                    width: ListView.view.width
                    text: modelData.label + "\n" + modelData.name
                    enabled: !mcat.busy && !mcat.splitApps.includes(modelData.name)
                    onClicked: { if (mcat.addSplitApp(modelData.name)) appPicker.close() }
                }
                Label { anchors.centerIn: parent; visible: appList.count === 0; text: "Приложения не найдены" }
            }
        }
    }
}

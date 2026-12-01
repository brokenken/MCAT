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
                        text: mcat.busy ? "Отключить" : "Подключить"; Accessible.name: text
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
                Small { text: mcat.busy ? "Нажмите для отключения" : "Нажмите для подключения"; Layout.alignment: Qt.AlignHCenter }
                Card {
                    Layout.leftMargin: 16; Layout.rightMargin: 16; implicitHeight: routeCol.implicitHeight+26
                    ColumnLayout { id: routeCol; anchors.fill: parent; anchors.margins: 13; spacing: 5
                        Small { text: "МАРШРУТ" }
                        ComboBox { Layout.fillWidth: true; model: mcat.names; currentIndex: mcat.selected; enabled: !mcat.busy; onActivated: function(index){mcat.selected=index} }
                        Small { text: mcat.android ? "Android VPN · TUN" : "Режим подключения" }
                        ComboBox { visible: !mcat.android; Layout.fillWidth: true; model: ["TUN", "Системный прокси", "Локальный прокси"]; currentIndex: mcat.mode==="tun"?0:mcat.mode==="system"?1:2; enabled: !mcat.busy; onActivated: function(index){mcat.mode=["tun","system","local"][index]} }
                    }
                }
                Card {
                    Layout.leftMargin: 16; Layout.rightMargin: 16; implicitHeight: speedCol.implicitHeight+28
                    ColumnLayout { id: speedCol; anchors.fill: parent; anchors.margins: 14; spacing: 12
                        RowLayout { Layout.fillWidth: true
                            ColumnLayout { Layout.fillWidth: true; Small {text:"↓ Загрузка"} Label {text:mcat.speedDown; font.pixelSize:19;color:appearance.accentColor} }
                            ColumnLayout { Layout.fillWidth: true; Small {text:"↑ Отдача"} Label {text:mcat.speedUp; font.pixelSize:19;color:"#86e7b7"} }
                        }
                        Rectangle { Layout.fillWidth: true; height: 1; color: "#364151" }
                        RowLayout { Layout.fillWidth: true; Small { text: "Выходной IP (прокси)"; Layout.fillWidth: true } Label { text:mcat.ip; font.pixelSize:14 } }
                    }
                }
                Button { text:"Проверить подключение"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; enabled:mcat.busy; onClicked:mcat.probe() }
                Item { Layout.preferredHeight: 8 }
            }
        }
        ScrollView {
            id: routes; clip:true; contentWidth:availableWidth
            ColumnLayout { width:routes.availableWidth; spacing:12
                Label { text:"CDN-профили"; font.pixelSize:23; font.bold:true; Layout.leftMargin:16; Layout.topMargin:16 }
                Small { text:"Импортируй VLESS + WebSocket + TLS + Encryption. Один профиль на строку."; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16 }
                TextArea { id: links; placeholderText:"vless://…"; wrapMode:TextEdit.WrapAnywhere; Layout.fillWidth:true; Layout.preferredHeight:110; Layout.leftMargin:16; Layout.rightMargin:16; enabled:!mcat.busy }
                Button { text:"Импортировать"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; enabled:!mcat.busy && links.text.trim().length>0; onClicked: { if (mcat.importLinks(links.text)) links.clear() } }
                Repeater { model:mcat.profiles
                    delegate: Card { required property var modelData; required property int index; Layout.leftMargin:16; Layout.rightMargin:16; implicitHeight:rowCol.implicitHeight+24
                        ColumnLayout { id:rowCol; anchors.fill:parent; anchors.margins:12; spacing:4
                            Label {text:modelData.title; font.bold:true; Layout.fillWidth:true; elide:Text.ElideRight }
                            Small {text:modelData.host; Layout.fillWidth:true}
                            Small {text:"HTTPS через CDN: "+modelData.health+" · За месяц: "+modelData.traffic; Layout.fillWidth:true}
                            RowLayout { Button{text:"↑";enabled:!mcat.busy&&index>0;onClicked:mcat.move(index,-1)} Button{text:"↓";enabled:!mcat.busy&&index<mcat.profiles.length-1;onClicked:mcat.move(index,1)} Item{Layout.fillWidth:true} Button{text:"Удалить";enabled:!mcat.busy;onClicked:mcat.remove(index)} }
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
                            text: appearance.repository
                            onEditingFinished: appearance.repository = text.trim()
                            onTextEdited: { releaseLink.visible = false; updateStatus.text = "" }
                            enabled: !checker.running
                        }
                        Button {
                            text: checker.running ? "Проверка…" : "Проверить обновления"
                            enabled: !checker.running && /^[a-z0-9-]+\/[a-z0-9_.-]+$/i.test(repo.text.trim())
                            onClicked: checker.check(repo.text.trim())
                        }
                        Small { id: updateStatus; Layout.fillWidth: true }
                        Button {
                            id: releaseLink
                            property string address
                            visible:false; text:"Открыть релиз"
                            onClicked: Qt.openUrlExternally(address)
                        }
                        Timer {
                            id: checker
                            interval:15000
                            property var pending
                            onTriggered: {
                                const old = pending
                                pending = null
                                if (old) old.abort()
                                updateStatus.text = "GitHub не ответил за 15 секунд"
                            }
                            function check(repository) {
                                releaseLink.visible = false
                                updateStatus.text = "Запрашиваем последний релиз…"
                                const xhr = new XMLHttpRequest()
                                pending = xhr
                                start()
                                xhr.onreadystatechange = function() {
                                    if (xhr.readyState !== XMLHttpRequest.DONE || pending !== xhr) return
                                    stop()
                                    pending = null
                                    if (xhr.status !== 200) {
                                        updateStatus.text = xhr.status === 404 ? "Публичный релиз не найден" : "Ошибка запроса GitHub (" + xhr.status + ")"
                                        return
                                    }
                                    try {
                                        const tag = JSON.parse(xhr.responseText).tag_name
                                        const match = /^v?(\d+)\.(\d+)\.(\d+)$/.exec(tag)
                                        if (!match) throw Error()
                                        const local = Qt.application.version.split(".")
                                        let newer = false
                                        for (let i=0; i<3; ++i) {
                                            const diff = Number(match[i+1]) - Number(local[i])
                                            if (diff !== 0) { newer = diff > 0; break }
                                        }
                                        updateStatus.text = newer ? "Доступно обновление " + tag : "Установлена актуальная версия"
                                        releaseLink.address = "https://github.com/" + repository + "/releases/tag/" + encodeURIComponent(tag)
                                        releaseLink.visible = newer
                                    } catch (_) { updateStatus.text = "Не удалось определить версию релиза" }
                                }
                                xhr.open("GET", "https://api.github.com/repos/" + repository + "/releases/latest")
                                xhr.send()
                            }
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
                        Switch {visible: mcat.mode === "tun";text:"Блокировать QUIC (UDP 443)";checked:mcat.blockQuic;enabled:!mcat.busy;onToggled:mcat.blockQuic=checked;Layout.fillWidth:true}
                        Switch {visible: mcat.mode === "tun";text:"DNS: только IPv4-ответы";checked:mcat.ipv4Dns;enabled:!mcat.busy;onToggled:mcat.ipv4Dns=checked;Layout.fillWidth:true}
                        Switch {visible: !mcat.android && mcat.mode === "tun";text:"WFP: защита при активном TUN";checked:mcat.strict;enabled:!mcat.busy;onToggled:mcat.strict=checked;Layout.fillWidth:true}
                        Small {text:mcat.android?"Android: сам MCAT исключён из VPN. Always-on и постоянная блокировка не поддерживаются.":"Windows TUN требует прав администратора. WFP не является постоянным kill switch.";Layout.fillWidth:true}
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
                            model: ["Весь трафик через VPN", "Выбранные приложения напрямую",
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
                Button {text:"Тест Download / Upload (прокси)";Layout.fillWidth:true;Layout.leftMargin:16;Layout.rightMargin:16;enabled:mcat.online;onClicked:{mcat.diagnose();win.tab=3}}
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

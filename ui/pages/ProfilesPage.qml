import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ScrollView {
    id: page
    required property var ui
    readonly property var mcat: ui.backend
    property int expandedIndex: -1
     clip:true; contentWidth:availableWidth
    ColumnLayout { width:page.availableWidth; spacing:12
        Label { text:"Выбор сервера"; font.pixelSize:23; font.bold:true; Layout.leftMargin:16; Layout.topMargin:16 }
        Small { ui: page.ui; text:"VLESS: WS/XHTTP + TLS или TCP/RAW + REALITY (Vision). Один профиль на строку."; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16 }
        ActionButton { ui: page.ui;
            text: "Добавить из буфера обмена"
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            enabled: !mcat.busy && !mcat.checkingRoutes && !mcat.subscriptionBusy
            onClicked: mcat.importClipboard()
        }
        Shortcut { sequences: [StandardKey.Paste]; enabled: ui.tab === 1 && !profileSearch.activeFocus && !mcat.busy && !mcat.checkingRoutes && !mcat.subscriptionBusy; onActivated: mcat.importClipboard() }
        Small { ui: page.ui; text: mcat.status; visible: !mcat.busy && (mcat.status.startsWith("Ошибка импорта") || mcat.status.startsWith("Добавлено профилей") || mcat.status === "Профили уже добавлены"); Layout.fillWidth: true; Layout.leftMargin:16; Layout.rightMargin:16 }
        ActionButton { ui: page.ui; text: mcat.checkingEndpoints ? "Проверяем серверы…" : "Обновить TCP-отклик"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; enabled:!mcat.busy && !mcat.checkingEndpoints && mcat.profiles.length > 0; onClicked:mcat.checkEndpoints() }
        ActionButton { ui: page.ui; text: mcat.checkingRoutes ? "Отменить HTTPS-проверку" : "HTTPS-проверка всех профилей"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; enabled:!mcat.busy && mcat.profiles.length > 0; onClicked: { if (mcat.checkingRoutes) mcat.cancelRouteChecks(); else mcat.checkRoutes(-1) } }
        Small { ui: page.ui; text: "TCP измеряется автоматически. HTTPS-проверка запускает отдельный Xray без TUN и проходит через весь выбранный маршрут. Профили проверяются по очереди; на Android отмена завершит текущий запрос."; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16 }
        McatField { ui: page.ui; id: profileSearch; searchIcon: true; placeholderText:"Поиск профиля или сервера"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16 }
        ActionButton { ui: page.ui; text: mcat.subscriptionActive ? "Управление подпиской →" : "Активировать персональный доступ →"; Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin:16; onClicked:ui.navigate(3) }
        Card {
            ui: page.ui
            Layout.leftMargin:16; Layout.rightMargin:16; implicitHeight:54
            RowLayout {
                anchors.fill:parent; anchors.margins:10
                Label { text:"Автоматический маршрут"; Layout.fillWidth:true; elide:Text.ElideRight }
                RadioButton { autoExclusive: false; checked:mcat.selected===0; enabled:!mcat.busy && !mcat.checkingRoutes && !mcat.subscriptionBusy; Accessible.name:"Выбрать автоматический маршрут"; onClicked:mcat.selected=0 }
            }
        }
        Repeater {
            model: mcat.profiles
            delegate: ProfileRow {
                required property var modelData
                required property int index
                ui: page.ui
                profile: modelData
                profileIndex: index
                expanded: page.expandedIndex === index
                onExpandRequested: page.expandedIndex = expanded ? -1 : profileIndex
                visible: (modelData.title + " " + modelData.host + " " + modelData.transport).toLowerCase().includes(profileSearch.text.trim().toLowerCase())
                Layout.leftMargin:16; Layout.rightMargin:16
            }
        }
        Small { ui: page.ui; text: "Нет добавленных профилей"; visible:mcat.profiles.length===0; Layout.leftMargin:16; Layout.fillWidth:true }
        Item { Layout.preferredHeight: 12 }
    }
}

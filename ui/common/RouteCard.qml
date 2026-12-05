import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ComboBox {
    id: route
    required property var ui
    readonly property var backend: ui.backend
    readonly property int profileIndex: backend.selected
    readonly property string routeName: backend.names[profileIndex] || "Автоматический маршрут"
    model: backend.names
    currentIndex: backend.selected
    enabled: !backend.busy && !backend.checkingRoutes && !backend.subscriptionBusy
    onActivated: function(index) { backend.selected = index }
    Accessible.name: "Выбор маршрута: " + routeName
    implicitHeight: 58
    Layout.fillWidth: true
    Layout.minimumWidth: 0
    leftPadding: 12
    rightPadding: 40
    indicator: Image {
        x: route.width - width - 14
        y: (route.height - height)/2
        width: 18; height: 18
        source: "qrc:/mcat/icons/chevron.png"
        rotation: 90
        opacity: route.enabled ? 1 : 0.45
    }
    background: Rectangle {
        radius: 10
        color: route.down ? Qt.darker(route.ui.panel,1.12) : route.ui.panel
        border.color: route.activeFocus ? route.ui.appearance.accentColor : route.ui.outline
    }
    contentItem: RowLayout {
        spacing: 12
        Image { source: "qrc:/mcat/icons/server.png"; Layout.preferredWidth: 26; Layout.preferredHeight: 26 }
        ColumnLayout {
            Layout.fillWidth: true; spacing: 3
            Label { text: route.routeName; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
            Small {
                ui: route.ui
                text: !route.enabled && route.backend.busy ? "Отключите VPN для смены профиля" : route.profileIndex > 0 && route.profileIndex <= route.backend.profiles.length ? route.backend.profiles[route.profileIndex-1].transport : "Автоматический выбор подключения"
                Layout.fillWidth: true; elide: Text.ElideRight; wrapMode: Text.NoWrap
            }
        }
    }
    delegate: ItemDelegate {
        id: entry
        required property int index
        required property string modelData
        width: route.width - 8
        implicitHeight: 48
        highlighted: route.highlightedIndex === index
        contentItem: Label {
            text: entry.modelData
            color: "#F5F3FF"
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 6
            color: entry.highlighted ? Qt.lighter(route.ui.panel,1.35) : entry.index === route.currentIndex ? Qt.lighter(route.ui.panel,1.18) : "transparent"
        }
    }
    popup: Popup {
        y: route.height + 4
        width: route.width
        padding: 4
        margins: 8
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 280)
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: route.popup.visible ? route.delegateModel : null
            currentIndex: route.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {}
        }
        background: Rectangle { radius: 10; color: route.ui.panel; border.color: route.ui.outline }
    }
}

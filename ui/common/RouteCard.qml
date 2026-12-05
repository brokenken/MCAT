import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ActionButton {
    id: route
    readonly property var backend: ui.backend
    readonly property int index: backend.selected
    readonly property string routeName: backend.names[index] || "Автоматический маршрут"
    text: routeName
    Accessible.name: "Выбор маршрута: " + routeName
    implicitHeight: 58
    Layout.fillWidth: true
    contentItem: RowLayout {
        spacing: 12
        Image { source: "qrc:/mcat/icons/server.png"; Layout.preferredWidth: 26; Layout.preferredHeight: 26 }
        ColumnLayout {
            Layout.fillWidth: true; spacing: 3
            Label { text: route.routeName; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
            Small {
                ui: route.ui
                text: route.index > 0 && route.index <= route.backend.profiles.length ? route.backend.profiles[route.index-1].transport : "Автоматический выбор подключения"
                Layout.fillWidth: true; elide: Text.ElideRight; wrapMode: Text.NoWrap
            }
        }
        Image { source: "qrc:/mcat/icons/chevron.png"; Layout.preferredWidth: 20; Layout.preferredHeight: 20 }
    }
    onClicked: ui.navigate(1)
}

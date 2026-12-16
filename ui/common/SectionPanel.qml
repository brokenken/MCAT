import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: panel
    required property var ui
    required property string heading
    default property alias entries: controls.data
    Layout.fillWidth: true
    padding: 14
    background: Rectangle {
        radius: 16
        color: panel.ui.panel
        border.color: panel.ui.outline
    }
    contentItem: ColumnLayout {
        id: controls
        spacing: 6
        Label {
            text: panel.heading
            font.pixelSize: 17
            font.weight: Font.DemiBold
            Layout.fillWidth: true
            Layout.bottomMargin: 4
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
        }
    }
}

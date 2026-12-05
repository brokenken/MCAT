import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Rectangle {
    id: card
    required property var ui
    color: ui.panel
    radius: 16
    border.color: ui.outline
    border.width: 1
    Layout.fillWidth: true
}

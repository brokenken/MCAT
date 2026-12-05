import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Button {
    id: button
    required property var ui
    implicitHeight: Math.max(42, implicitContentHeight+18)
    horizontalPadding: 12
    contentItem: Label {
        text: button.text
        color: button.enabled ? "#F5F3FF" : button.ui.muted
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        font.pixelSize: 13
    }
    background: Rectangle {
        radius: 10
        color: button.down ? Qt.darker(button.ui.panel,1.2) : button.hovered ? Qt.lighter(button.ui.panel,1.15) : button.ui.panel
        border.color: button.activeFocus ? button.ui.appearance.accentColor : button.ui.outline
        opacity: button.enabled ? 1 : 0.65
        Behavior on color { ColorAnimation { duration: 120 } }
    }
}

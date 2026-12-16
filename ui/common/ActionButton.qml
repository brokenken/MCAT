import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Button {
    id: button
    required property var ui
    implicitHeight: Math.max(44, implicitContentHeight + 20)
    topInset: 0
    bottomInset: 0
    verticalPadding: 8
    font.capitalization: Font.MixedCase
    horizontalPadding: 12
    contentItem: Label {
        text: button.text
        color: button.enabled ? "#F5F3FF" : button.ui.muted
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        font.pixelSize: 14
        font.weight: Font.Medium
    }
    background: Rectangle {
        radius: 10
        color: button.down ? Qt.darker(button.ui.panel, 1.10)
            : button.hovered ? button.ui.selection : Qt.tint(button.ui.panel, "#0EFFFFFF")
        border.width: button.visualFocus ? 2 : 1
        border.color: button.activeFocus ? button.ui.appearance.accentColor : button.ui.outline
        opacity: button.enabled ? 1 : 0.65
        Behavior on color { ColorAnimation { duration: 120 } }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Switch {
    id: control
    required property var ui
    implicitHeight: Math.max(44, implicitContentHeight + 12)
    horizontalPadding: 0
    spacing: 12
    indicator: Rectangle {
        implicitWidth: 42; implicitHeight: 24
        x: control.mirrored ? control.leftPadding : control.width - width - control.rightPadding
        y: (control.height - height) / 2
        radius: 12
        color: control.checked ? control.ui.appearance.accentColor : Qt.tint(control.ui.panel, "#32FFFFFF")
        border.color: control.visualFocus ? "#FFFFFF" : "#47FFFFFF"
        border.width: control.visualFocus ? 2 : 1
        opacity: control.enabled ? 1 : 0.55
        Behavior on color { ColorAnimation { duration: 150 } }
        Rectangle {
            width: 18; height: width; radius: width/2
            x: 3 + control.visualPosition * (parent.width - width - 6)
            anchors.verticalCenter: parent.verticalCenter
            color: "#F5F3FF"
            Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
        }
    }
    contentItem: Label {
        text: control.text
        color: control.enabled ? "#F5F3FF" : control.ui.muted
        leftPadding: control.mirrored ? control.indicator.width + control.spacing : 0
        rightPadding: control.mirrored ? 0 : control.indicator.width + control.spacing
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        font.pixelSize: 14
    }
}

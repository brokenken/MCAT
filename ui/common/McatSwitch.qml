import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Switch {
    id: control
    required property var ui
    implicitHeight: Math.max(44, implicitContentHeight + 12)
    spacing: 10
    indicator: Rectangle {
        implicitWidth: 42; implicitHeight: 24
        x: control.mirrored ? control.width - width - control.rightPadding : control.leftPadding
        y: (control.height - height) / 2
        radius: 12
        color: control.checked ? "#22C55E" : Qt.lighter(control.ui.panel, 1.25)
        border.color: control.activeFocus ? control.ui.appearance.accentColor : control.ui.outline
        opacity: control.enabled ? 1 : 0.55
        Behavior on color { ColorAnimation { duration: 150 } }
        Rectangle {
            width: 18; height: width; radius: width/2
            x: control.checked ? parent.width - width - 3 : 3
            anchors.verticalCenter: parent.verticalCenter
            color: "#F5F3FF"
            Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
        }
    }
    contentItem: Label {
        text: control.text
        color: control.enabled ? "#F5F3FF" : control.ui.muted
        leftPadding: control.mirrored ? 0 : control.indicator.width + control.spacing
        rightPadding: control.mirrored ? control.indicator.width + control.spacing : 0
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        font.pixelSize: 13
    }
}

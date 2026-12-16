import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: nav
    required property var ui
    required property int section
    property bool compact: false
    property bool vertical: false
    property bool selected: ui.tab === section
    text: ui.sections[section]
    Accessible.name: text
    Accessible.selected: selected
    implicitHeight: 48
    topInset: 0
    bottomInset: 0
    leftPadding: compact ? 6 : 12
    rightPadding: compact ? 6 : 8
    onClicked: ui.navigate(section)
    background: Rectangle {
        radius: nav.vertical ? height / 2 : 12
        color: nav.selected ? nav.ui.selection : nav.hovered ? nav.ui.panel : "transparent"
        border.color: nav.visualFocus ? "#FFFFFF" : "transparent"
        Rectangle {
            visible: nav.selected && !nav.vertical
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 3
            height: 20
            radius: 1.5
            color: Qt.lighter(nav.ui.appearance.accentColor, 1.35)
        }
        Behavior on color { ColorAnimation { duration: 130 } }
    }
    contentItem: GridLayout {
        columns: nav.vertical || nav.compact ? 1 : 2
        rowSpacing: 4; columnSpacing: 10
        Image {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 22; Layout.preferredHeight: 22
            source: "qrc:/mcat/icons/"+nav.ui.navigationIcons[nav.section]+(nav.selected ? "-active.png" : ".png")
            fillMode: Image.PreserveAspectFit
        }
        Label {
            visible: !nav.compact
            Layout.fillWidth: true
            text: nav.text
            elide: Text.ElideRight
            horizontalAlignment: nav.vertical ? Text.AlignHCenter : Text.AlignLeft
            font.pixelSize: 14
            font.weight: nav.selected ? Font.DemiBold : Font.Normal
            color: nav.selected ? "#F5F3FF" : nav.ui.muted
        }
    }
    ToolTip.visible: nav.compact && nav.hovered
    ToolTip.text: text
}

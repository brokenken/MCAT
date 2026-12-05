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
    implicitHeight: vertical ? 58 : 48
    onClicked: ui.navigate(section)
    background: Rectangle {
        radius: 12
        color: nav.selected ? Qt.tint(nav.ui.panel, Qt.rgba(nav.ui.appearance.accentColor.r,nav.ui.appearance.accentColor.g,nav.ui.appearance.accentColor.b,0.37)) : nav.hovered ? nav.ui.panel : "transparent"
        border.color: nav.activeFocus ? nav.ui.appearance.accentColor : "transparent"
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
            font.pixelSize: nav.vertical ? 10 : 13
            color: nav.selected ? "#F5F3FF" : nav.ui.muted
        }
    }
    ToolTip.visible: nav.compact && nav.hovered
    ToolTip.text: text
}

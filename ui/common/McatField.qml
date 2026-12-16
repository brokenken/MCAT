import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TextField {
    id: field
    required property var ui
    property bool searchIcon: false
    implicitHeight: Math.max(44, contentHeight + 20)
    color: "#F5F3FF"
    placeholderTextColor: ui.muted
    selectionColor: ui.appearance.accentColor
    selectedTextColor: "#FFFFFF"
    leftPadding: searchIcon ? 38 : 12; rightPadding: 12
    background: Rectangle {
        radius: 12
        color: Qt.darker(field.ui.panel, 1.23)
        border.width: field.activeFocus ? 2 : 1
        border.color: field.activeFocus ? field.ui.appearance.accentColor : field.ui.outline
        Image {
            visible: field.searchIcon
            anchors.left: parent.left; anchors.leftMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18
            source: "qrc:/mcat/icons/search.png"
        }
    }
}

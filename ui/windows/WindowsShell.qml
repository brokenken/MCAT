import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: shell
    required property var ui
    readonly property bool compact: width < 680
    spacing: 0
    Rectangle {
        Layout.preferredWidth: shell.compact ? 68 : 208
        Layout.fillHeight: true
        color: Qt.darker(shell.ui.appearance.backgroundColor,1.08)
        ColumnLayout {
            anchors.fill: parent; anchors.margins: shell.compact ? 8 : 14
            spacing: 7
            RowLayout {
                Layout.fillWidth: true
                Image { source:"qrc:/mcat/mascot.png"; Layout.preferredWidth:shell.compact?46:60; Layout.preferredHeight:shell.compact?46:60; fillMode:Image.PreserveAspectFit; smooth:true }
                ColumnLayout {
                    visible: !shell.compact
                    spacing: 2
                    Label { text:"MCAT"; font.pixelSize:24; font.bold:true; font.letterSpacing:2 }
                    Small { ui:shell.ui; text:"VPN · "+Qt.application.version }
                }
            }
            Item { Layout.preferredHeight: 12 }
            Repeater {
                model: shell.ui.sections.length
                delegate: NavButton {
                    required property int index
                    ui: shell.ui; section:index; compact:shell.compact
                    Layout.fillWidth:true
                }
            }
            Item { Layout.fillHeight:true }
            Rectangle { Layout.alignment:Qt.AlignHCenter; width:10; height:10; radius:5; color:shell.ui.connectionColor }
            Small { ui:shell.ui; visible:!shell.compact; Layout.fillWidth:true; horizontalAlignment:Text.AlignHCenter; text:shell.ui.backend.online?"VPN активен":"VPN не подтверждён" }
        }
    }
    PageStack { ui: shell.ui }
}

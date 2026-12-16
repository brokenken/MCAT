import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: shell
    required property var ui
    spacing: 0
    Shortcut {
        sequences: [StandardKey.Back]
        enabled: shell.ui.tab === 2 || shell.ui.tab === 3
        onActivated: shell.ui.navigate(shell.ui.tab === 2 ? 4 : 1)
    }
    Rectangle {
        Layout.fillWidth:true; Layout.preferredHeight:58
        color: shell.ui.chrome
        RowLayout {
            anchors.fill:parent; anchors.leftMargin:14; anchors.rightMargin:14; spacing:8
            Image { source:"qrc:/mcat/app.png"; Layout.preferredWidth:36; Layout.preferredHeight:36; fillMode:Image.PreserveAspectFit; smooth:true }
            Label { text:"MCAT"; font.pixelSize:21; font.bold:true; font.letterSpacing:2; Layout.fillWidth:true }
            Rectangle {
                Layout.preferredWidth: 8; Layout.preferredHeight: 8
                radius: 4; color: shell.ui.statusColor
            }
            Small {
                ui: shell.ui
                text: shell.ui.connectionStatus
                Layout.maximumWidth: shell.width * 0.53
                horizontalAlignment: Text.AlignRight
            }
        }
    }
    PageStack { ui:shell.ui }
    Rectangle {
        Layout.fillWidth:true; Layout.preferredHeight:64
        color: shell.ui.chrome
        Rectangle { width: parent.width; height: 1; color: shell.ui.outline }
        RowLayout {
            anchors.fill:parent; anchors.margins:8; spacing:6
            Repeater {
                model: [0,1,4,5]
                delegate: NavButton {
                    required property int modelData
                    ui:shell.ui; section:modelData; vertical:true; compact:true
                    selected: shell.ui.tab === section || (section===1 && shell.ui.tab===3) || (section===4 && shell.ui.tab===2)
                    Layout.fillWidth:true; Layout.fillHeight:true; Layout.preferredWidth:1
                }
            }
        }
    }
}

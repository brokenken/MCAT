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
        color: shell.ui.chrome
        Rectangle {
            anchors.right: parent.right
            height: parent.height
            width: 1
            color: shell.ui.outline
        }
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: shell.compact ? 8 : 14
            spacing: 5
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 6
                Layout.bottomMargin: 22
                spacing: 10
                Image {
                    source: "qrc:/mcat/app.png"
                    Layout.preferredWidth: 42
                    Layout.preferredHeight: 42
                    Layout.alignment: Qt.AlignHCenter
                    fillMode: Image.PreserveAspectFit
                    mipmap: true
                }
                ColumnLayout {
                    visible: !shell.compact
                    spacing: 1
                    Label { text: "MCAT"; font.pixelSize: 21; font.bold: true; font.letterSpacing: 2 }
                    Small { ui: shell.ui; text: "VPN · " + Qt.application.version }
                }
            }
            Repeater {
                model: shell.ui.sections.length
                delegate: NavButton {
                    required property int index
                    ui: shell.ui
                    section: index
                    compact: shell.compact
                    Layout.fillWidth: true
                }
            }
            Item { Layout.fillHeight: true }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: shell.ui.outline }
            RowLayout {
                Layout.fillWidth: !shell.compact
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: 10
                spacing: 10
                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: 10
                    implicitHeight: 10
                    radius: 5
                    color: shell.ui.statusColor
                    Accessible.name: shell.ui.connectionStatus
                }
                Small {
                    ui: shell.ui
                    visible: !shell.compact
                    Layout.fillWidth: true
                    font.pixelSize: 13
                    text: shell.ui.connectionStatus
                }
            }
        }
    }
    PageStack { ui: shell.ui }
}

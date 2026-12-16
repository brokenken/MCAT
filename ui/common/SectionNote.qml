import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Label {
    required property var ui
    color: ui.muted
    wrapMode: Text.Wrap
    Layout.fillWidth: true
    font.pixelSize: 13
    lineHeight: 1.16
    textFormat: Text.PlainText
}

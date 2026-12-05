import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Label {
    required property var ui
    color: ui.muted
    font.pixelSize: 12
    wrapMode: Text.Wrap
}

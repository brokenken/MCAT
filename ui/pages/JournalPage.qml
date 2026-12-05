import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ColumnLayout {
    id: page
    required property var ui
    readonly property var mcat: ui.backend
    property bool paused: false
    property string snapshot: ""
    spacing: 8

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: 12
        Label { text: "Журнал"; font.pixelSize: 23; font.bold: true; Layout.fillWidth: true }
        ActionButton { ui: page.ui;
            text: page.paused ? "Продолжить" : "Пауза"
            onClicked: {
                if (!page.paused)
                    page.snapshot = mcat.journal
                page.paused = !page.paused
            }
        }
        ActionButton { ui: page.ui;
            text: "Очистить"
            onClicked: { mcat.clearLog(); page.snapshot = "" }
        }
    }
    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.margins: 12
        TextArea {
            text: page.paused ? page.snapshot : mcat.journal
            textFormat: TextEdit.PlainText
            readOnly: true
            selectByMouse: true
            wrapMode: TextEdit.WrapAnywhere
            font.family: "monospace"
            font.pixelSize: 12
        }
    }
}

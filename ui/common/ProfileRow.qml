pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ConnectionQuality.js" as Quality

Card {
    id: row
    required property var profile
    required property int profileIndex
    property bool expanded: false
    signal expandRequested()
    readonly property var backend: ui.backend
    readonly property bool editable: !backend.busy && !backend.checkingRoutes && !backend.subscriptionBusy && !backend.profileStorageLocked
    readonly property bool selected: backend.selected === profileIndex + 1
    readonly property string httpsText: String(profile.preflight)
    readonly property var delayMatch: /^\s*(\d+)\s*(?:ms|мс)\s*$/i.exec(httpsText)
    readonly property color healthColor: delayMatch ? Quality.color(true, Number(delayMatch[1]))
        : httpsText === "Недоступен" ? "#FFB4AB" : ui.muted
    border.color: selected ? ui.appearance.accentColor : ui.outline
    color: selected ? ui.selection : ui.panel
    implicitHeight: content.implicitHeight + 16

    function canMove(delta) {
        const to = profileIndex + delta
        const profiles = backend.profiles
        return editable && !profile.managed && to >= 0 && to < profiles.length && !profiles[to].managed
    }

    ColumnLayout {
        id: content
        anchors.fill: parent
        anchors.margins: 8
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            RadioButton {
                id: selectProfile
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: row.profile.title || "Профиль"
                topPadding: 6
                bottomPadding: 6
                checked: row.selected
                enabled: row.editable
                Accessible.name: "Выбрать " + row.profile.title
                onClicked: row.backend.selected = row.profileIndex + 1
                contentItem: ColumnLayout {
                    spacing: 2
                    Label {
                        Layout.fillWidth: true
                        Layout.leftMargin: selectProfile.indicator.width + selectProfile.spacing
                        text: selectProfile.text
                        textFormat: Text.PlainText
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Small {
                        ui: row.ui
                        Layout.fillWidth: true
                        Layout.leftMargin: selectProfile.indicator.width + selectProfile.spacing
                        text: row.profile.transport + (row.profile.managed ? " · Подписка" : "")
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        wrapMode: Text.NoWrap
                    }
                }
            }
            ColumnLayout {
                visible: row.width >= 520
                spacing: 2
                Layout.fillWidth: false
                Layout.preferredWidth: 112
                Small { ui: row.ui; text: "TCP"; Layout.alignment: Qt.AlignRight }
                Label {
                    text: row.profile.endpoint
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    Layout.alignment: Qt.AlignRight
                }
            }
            ColumnLayout {
                spacing: 2
                Layout.rightMargin: 4
                Layout.fillWidth: false
                Layout.preferredWidth: row.width >= 520 ? 112 : 80
                Small { ui: row.ui; text: "HTTPS"; Layout.alignment: Qt.AlignRight }
                Label {
                    text: row.httpsText
                    color: row.healthColor
                    textFormat: Text.PlainText
                    font.pixelSize: 13
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                }
            }
            ActionButton {
                ui: row.ui
                Accessible.name: row.expanded ? "Свернуть подробности" : "Показать подробности"
                Layout.preferredWidth: 44
                leftPadding: 12
                rightPadding: 12
                onClicked: row.expandRequested()
                contentItem: Image {
                    source: "qrc:/mcat/icons/chevron.png"
                    sourceSize: Qt.size(18, 18)
                    fillMode: Image.PreserveAspectFit
                    rotation: row.expanded ? -90 : 90
                    Behavior on rotation { NumberAnimation { duration: 120 } }
                }
            }
        }
        ColumnLayout {
            visible: row.expanded
            Layout.fillWidth: true
            Layout.margins: 6
            spacing: 8
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: row.ui.outline }
            SectionNote { ui: row.ui; text: row.profile.title; wrapMode: Text.WrapAnywhere }
            SectionNote { ui: row.ui; text: row.profile.host; wrapMode: Text.WrapAnywhere }
            SectionNote { ui: row.ui; text: "TCP до сервера: " + row.profile.endpoint }
            SectionNote { ui: row.ui; text: "HTTPS через профиль: " + row.httpsText }
            SectionNote { ui: row.ui; text: "HTTPS активного маршрута: " + row.profile.health; visible: row.profile.health !== "—" }
            ActionButton {
                ui: row.ui
                text: "Проверить HTTPS"
                Layout.fillWidth: true
                enabled: row.editable
                onClicked: row.backend.checkRoutes(row.profileIndex)
            }
            SectionNote { ui: row.ui; text: "Этот профиль управляется подпиской."; visible: row.profile.managed }
            RowLayout {
                visible: !row.profile.managed
                Layout.fillWidth: true
                ActionButton {
                    ui: row.ui
                    text: "↑"
                    Accessible.name: "Переместить выше"
                    Layout.preferredWidth: 48
                    leftPadding: 8
                    rightPadding: 8
                    enabled: row.canMove(-1)
                    onClicked: {
                        row.expandRequested()
                        row.backend.move(row.profileIndex, -1)
                    }
                }
                ActionButton {
                    ui: row.ui
                    text: "↓"
                    Accessible.name: "Переместить ниже"
                    Layout.preferredWidth: 48
                    leftPadding: 8
                    rightPadding: 8
                    enabled: row.canMove(1)
                    onClicked: {
                        row.expandRequested()
                        row.backend.move(row.profileIndex, 1)
                    }
                }
                Item { Layout.fillWidth: true }
                ActionButton {
                    ui: row.ui
                    text: "Удалить"
                    Accessible.name: "Удалить профиль"
                    enabled: row.editable
                    onClicked: {
                        row.expandRequested()
                        row.backend.remove(row.profileIndex)
                    }
                }
            }
        }
    }
}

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
    readonly property bool editable: !backend.busy && !backend.checkingRoutes && !backend.subscriptionBusy
    readonly property bool selected: backend.selected === profileIndex + 1
    readonly property string httpsText: String(profile.preflight)
    readonly property var delayMatch: /^\s*(\d+)\s*(?:ms|мс)\s*$/i.exec(httpsText)
    readonly property bool tested: !!delayMatch
    readonly property color healthColor: tested ? Quality.color(true,Number(delayMatch[1])) : httpsText === "Недоступен" ? "#EF4444" : ui.muted
    border.color: selected ? ui.appearance.accentColor : ui.outline
    color: selected ? Qt.lighter(ui.panel,1.12) : ui.panel
    implicitHeight: content.implicitHeight + 20
    ColumnLayout {
        id: content
        anchors.fill:parent; anchors.margins:10; spacing:6
        RowLayout {
            Layout.fillWidth:true; spacing:8
            Image { source:"qrc:/mcat/icons/server.png"; Layout.preferredWidth:22; Layout.preferredHeight:22 }
            ColumnLayout {
                Layout.fillWidth:true; spacing:3
                Label { text:row.profile.title; font.bold:true; Layout.fillWidth:true; elide:Text.ElideRight }
                Small { ui:row.ui; text:row.profile.transport+(row.profile.managed?" · Подписка":""); Layout.fillWidth:true; elide:Text.ElideRight; wrapMode:Text.NoWrap }
            }
            ColumnLayout {
                spacing:2
                Label { text:row.httpsText; color:row.healthColor; font.pixelSize:12; Layout.alignment:Qt.AlignRight }
                RowLayout {
                    Layout.alignment:Qt.AlignRight; spacing:2
                    Repeater {
                        model: 4
                        delegate: Rectangle {
                            required property int index
                            Layout.preferredWidth:3; Layout.preferredHeight:4+index*3
                            Layout.alignment:Qt.AlignBottom
                            radius:1
                            color: row.tested && index < (Number(row.delayMatch[1])<=80?4:Number(row.delayMatch[1])<=150?3:Number(row.delayMatch[1])<=250?2:1) ? row.healthColor : Qt.lighter(row.ui.panel,1.45)
                        }
                    }
                }
                Small { ui:row.ui; text:"HTTPS"; Layout.alignment:Qt.AlignRight; font.pixelSize:10 }
            }
            RadioButton { autoExclusive: false;
                checked:row.selected; enabled:row.editable
                Accessible.name:"Выбрать "+row.profile.title
                onClicked:row.backend.selected=row.profileIndex+1
            }
            ActionButton {
                ui:row.ui; text:row.expanded?"⌃":"⌄"; Accessible.name:row.expanded?"Свернуть подробности":"Показать подробности"
                Layout.preferredWidth:40; onClicked:row.expandRequested()
            }
        }
        ColumnLayout {
            visible:row.expanded; Layout.fillWidth:true; spacing:5
            Small { ui:row.ui; text:row.profile.host; Layout.fillWidth:true; wrapMode:Text.WrapAnywhere }
            Small { ui:row.ui; text:"TCP до сервера: "+row.profile.endpoint; Layout.fillWidth:true }
            Small { ui:row.ui; text:"HTTPS через активный маршрут: "+row.profile.health; Layout.fillWidth:true }
            Small { ui:row.ui; text:"За месяц: "+row.profile.traffic; Layout.fillWidth:true }
            ActionButton { ui:row.ui; text:"Проверить HTTPS"; Layout.fillWidth:true; enabled:row.editable; onClicked:row.backend.checkRoutes(row.profileIndex) }
            RowLayout {
                Layout.fillWidth:true
                ActionButton { ui:row.ui; text:"↑"; enabled:row.editable&&!row.profile.managed&&row.profileIndex>0; onClicked:row.backend.move(row.profileIndex,-1) }
                ActionButton { ui:row.ui; text:"↓"; enabled:row.editable&&!row.profile.managed&&row.profileIndex<row.backend.profiles.length-1; onClicked:row.backend.move(row.profileIndex,1) }
                Item { Layout.fillWidth:true }
                ActionButton { ui:row.ui; text:"Удалить"; enabled:row.editable&&!row.profile.managed; onClicked:row.backend.remove(row.profileIndex) }
            }
        }
    }
}

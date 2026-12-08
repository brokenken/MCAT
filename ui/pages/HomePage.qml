import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ConnectionQuality.js" as Quality

ScrollView {
    id: page
    required property var ui
    readonly property var mcat: ui.backend
    readonly property bool mobile: mcat.android || qmlSmokeMobile
    readonly property bool wide: !mobile && availableWidth >= 540
    readonly property bool shortWindow: height < 670
    readonly property int inset: mobile ? 16 : 20
    clip: true
    contentWidth: availableWidth
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ColumnLayout {
        width: page.availableWidth
        spacing: 10
        Item {
            Layout.fillWidth: true
            Layout.leftMargin: page.inset; Layout.rightMargin: page.inset
            Layout.topMargin: 8
            Layout.preferredHeight: page.mobile ? (page.shortWindow ? 182 : 224) : (page.shortWindow ? 148 : 188)
            Image {
                anchors.fill: parent
                source: "qrc:/mcat/world-dots.png"
                fillMode: Image.PreserveAspectFit
                opacity: 0.86; smooth: true
            }
            // Soft purple halo behind the mascot, with no rectangular hero card.
            Canvas {
                anchors.fill: parent
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    const c = getContext("2d")
                    c.clearRect(0,0,width,height)
                    const x=width/2, y=height*0.52, r=Math.min(width*0.47,height*0.76)
                    if (r <= 0) return
                    const g=c.createRadialGradient(x,y,0,x,y,r)
                    g.addColorStop(0,"rgba(109,40,217,0.27)")
                    g.addColorStop(1,"rgba(109,40,217,0)")
                    c.fillStyle=g; c.fillRect(0,0,width,height)
                }
            }
            ColumnLayout {
                anchors.centerIn: parent
                spacing: 1
                Mascot {
                    ui: page.ui
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredHeight: page.mobile ? (page.shortWindow ? 128 : 158) : (page.shortWindow ? 138 : 178)
                    Layout.preferredWidth: Layout.preferredHeight * 1.10

                }
                Label { visible: page.mobile; text: "MCAT"; color: "#F5F3FF"; font.pixelSize: 26; font.bold: true; font.letterSpacing: 4; Layout.alignment: Qt.AlignHCenter }
                Label { visible: page.mobile; text: "—  V P N  —"; color: "#B794F6"; font.pixelSize: 11; Layout.alignment: Qt.AlignHCenter }
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 8
            Rectangle {
                visible: mcat.online
                width: 18; height: 18; radius: 9; color: "#22C55E"
                Label { anchors.centerIn: parent; text: "✓"; color: "#12261B"; font.bold: true; font.pixelSize: 13 }
            }
            Label {
                text: mcat.online ? "Подключено"
                    : mcat.reconnectGuardActive ? "Трафик вне VPN заблокирован"
                    : mcat.busy ? "Соединение не подтверждено" : "Отключено"
                color: mcat.online ? "#22C55E" : "#EF4444"
                font.pixelSize: page.mobile ? 22 : 24; font.weight: Font.DemiBold
                wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
                Layout.maximumWidth: Math.max(100, page.availableWidth - 60)
            }
        }
        Small {
            ui:page.ui; visible:mcat.profileStorageLocked
            text:"Хранилище профилей не открывается. Исходный файл сохранён. Не удаляйте его."
            color:"#EF4444"; Layout.fillWidth:true; Layout.leftMargin:page.inset; Layout.rightMargin:page.inset
            horizontalAlignment:Text.AlignHCenter
        }
        // Mobile places server selection above the power control, Windows below it.
        RouteCard { ui:page.ui; visible:page.mobile; Layout.leftMargin:page.inset; Layout.rightMargin:page.inset }
        Label { text: mcat.duration; Layout.alignment: Qt.AlignHCenter; font.pixelSize: 19; color: "#F5F3FF" }
        PowerButton { ui: page.ui; Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 156; Layout.preferredHeight: 156 }
        Small {
            ui: page.ui; text: Quality.description(mcat.online,mcat.probeLatencyMs)
            color: ui.connectionColor; Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter
            Layout.leftMargin: page.inset; Layout.rightMargin: page.inset
        }
        Small {
            ui:page.ui; text:mcat.status
            visible:mcat.busy && !mcat.online && text.length>0 && text!=="Соединение не подтверждено"
            Layout.fillWidth:true; horizontalAlignment:Text.AlignHCenter; Layout.leftMargin:page.inset; Layout.rightMargin:page.inset
        }
        RouteCard { ui:page.ui; visible:!page.mobile; Layout.leftMargin:page.inset; Layout.rightMargin:page.inset }
        Card {
            ui: page.ui; Layout.leftMargin:page.inset; Layout.rightMargin:page.inset
            implicitHeight: speedPanel.implicitHeight + 20
            ColumnLayout {
                id: speedPanel
                anchors.fill:parent; anchors.margins:10; spacing:5
                GridLayout {
                    columns: page.wide ? 2 : 1
                    Layout.fillWidth: true; columnSpacing: 12; rowSpacing: 6
                    RowLayout {
                        Layout.fillWidth: true; Layout.minimumWidth: page.wide ? 260 : 0; Layout.preferredWidth: page.wide ? 300 : -1; spacing:12
                        ColumnLayout {
                            Layout.fillWidth:true; Layout.minimumWidth: page.wide ? 120 : 0; Layout.preferredWidth: page.wide ? 140 : 1; spacing:4
                            Small { ui:page.ui; text:"↓ Загрузка"; color:"#86E7B7" }
                            Label { text:mcat.busy?mcat.speedDown:"—"; font.pixelSize:20; font.weight:Font.DemiBold; Layout.fillWidth:true; fontSizeMode:Text.HorizontalFit; minimumPixelSize:12; wrapMode:Text.NoWrap }
                        }
                        Rectangle { Layout.fillHeight:true; Layout.preferredWidth:1; color:ui.outline }
                        ColumnLayout {
                            Layout.fillWidth:true; Layout.minimumWidth: page.wide ? 120 : 0; Layout.preferredWidth: page.wide ? 140 : 1; spacing:4
                            Small { ui:page.ui; text:"↑ Отдача"; color:"#C4B5FD" }
                            Label { text:mcat.busy?mcat.speedUp:"—"; font.pixelSize:20; font.weight:Font.DemiBold; Layout.fillWidth:true; fontSizeMode:Text.HorizontalFit; minimumPixelSize:12; wrapMode:Text.NoWrap }
                        }
                    }
                    SpeedChart {
                        ui: page.ui; samples: ui.trafficHistory.samples; now: ui.trafficHistory.now
                        Layout.fillWidth:true; Layout.minimumWidth: page.wide ? 140 : 0; Layout.preferredWidth: page.wide ? 240 : -1; Layout.preferredHeight: 60
                        visible: !page.mobile || mcat.busy
                    }
                }
                Small { ui:page.ui; text:"Выходной IP (прокси): "+(mcat.online?mcat.ip:"—"); Layout.fillWidth:true; wrapMode:Text.WrapAnywhere }
            }
        }
        GridLayout {
            Layout.fillWidth:true; Layout.leftMargin:page.inset; Layout.rightMargin:page.inset
            columns:page.wide ? 2 : 1; columnSpacing:8; rowSpacing:8
            Card {
                ui:page.ui; Layout.preferredWidth:1; implicitHeight:56
                McatSwitch { anchors.fill:parent; anchors.margins:8; ui:page.ui; text:"Российские сервисы напрямую"; checked:mcat.autoRuSplit; enabled:!mcat.busy; onToggled:mcat.autoRuSplit=checked }
            }
            Card {
                ui:page.ui; Layout.preferredWidth:1; implicitHeight:56
                McatSwitch { anchors.fill:parent; anchors.margins:8; ui:page.ui; text:"Автопереподключение"; checked:mcat.autoReconnect; enabled:!mcat.busy; onToggled:mcat.autoReconnect=checked }
            }
        }
        // Secondary controls remain accessible, without crowding the hero.
        ActionButton { ui:page.ui; text:"Режим подключения и проверки →"; Layout.fillWidth:true; Layout.leftMargin:page.inset; Layout.rightMargin:page.inset; onClicked:ui.navigate(2) }
        Item { Layout.preferredHeight:10 }
    }
}

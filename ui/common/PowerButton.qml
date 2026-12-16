import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Item {
    id: powerRoot
    required property var ui
    readonly property var mcat: ui.backend
    property color animatedColor: ui.connectionColor
    Behavior on animatedColor { ColorAnimation { duration: 200 } }
    readonly property color displayColor: mcat.online ? animatedColor
        : mcat.busy || mcat.reconnectGuardActive ? "#D78118" : ui.appearance.accentColor
    implicitWidth: 156; implicitHeight: 156
    Rectangle { id: halo; anchors.fill: parent; radius: width/2; color: Qt.rgba(powerRoot.displayColor.r,powerRoot.displayColor.g,powerRoot.displayColor.b,0.07); border.color: Qt.rgba(powerRoot.displayColor.r,powerRoot.displayColor.g,powerRoot.displayColor.b,0.20) }
    Rectangle { anchors.centerIn: parent; width: parent.width * 0.81; height: width; radius: width/2; color: Qt.rgba(powerRoot.displayColor.r,powerRoot.displayColor.g,powerRoot.displayColor.b,0.14); border.color: Qt.rgba(powerRoot.displayColor.r,powerRoot.displayColor.g,powerRoot.displayColor.b,0.28) }
    SequentialAnimation {
        running: powerRoot.visible && mcat.busy && !mcat.online
        loops: Animation.Infinite
        NumberAnimation { target: halo; property: "opacity"; from: 0.45; to: 1; duration: 700 }
        NumberAnimation { target: halo; property: "opacity"; from: 1; to: 0.45; duration: 700 }
        onStopped: halo.opacity = 1
    }
    Button {
        id: power; topInset: 0; bottomInset: 0; anchors.centerIn: parent; width: powerRoot.width * 0.57; height: width
        text: mcat.busy ? "Отключить VPN" : "Подключить VPN"; Accessible.name: text
        enabled: mcat.busy || (!mcat.profileStorageLocked && !mcat.checkingRoutes && !mcat.subscriptionBusy)
        background: Rectangle {
            radius: width/2; border.width: power.visualFocus ? 3 : 1; border.color: power.visualFocus ? "white" : Qt.lighter(powerRoot.displayColor,1.12)
            gradient: Gradient { GradientStop { position: 0; color: Qt.lighter(powerRoot.displayColor,1.08) } GradientStop { position: 1; color: Qt.darker(powerRoot.displayColor,1.05) } }
            opacity: power.enabled ? (power.down ? 0.8 : 1) : 0.65
        }
        contentItem: Canvas {
            onWidthChanged: requestPaint(); onHeightChanged: requestPaint()
            onPaint: {
                const c=getContext("2d"); c.clearRect(0,0,width,height); c.strokeStyle="#FFFFFF"; c.lineWidth=5; c.lineCap="round"
                const x=width/2,y=height/2,r=Math.min(width,height)*0.20
                c.beginPath(); c.arc(x,y,r,-Math.PI/4,5*Math.PI/4,false); c.stroke()
                c.beginPath(); c.moveTo(x,y-r*1.35); c.lineTo(x,y-r*0.1); c.stroke()
            }
        }
        onClicked: mcat.toggle()
    }
}

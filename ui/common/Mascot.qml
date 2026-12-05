import QtQuick
import QtQuick.Window

Item {
    id: mascot
    required property var ui
    readonly property var backend: ui.backend
    readonly property bool motion: visible && ui.visible && ui.active && ui.appearance.mascotAnimation
    readonly property bool connecting: backend.busy && !backend.online
    Image {
        id: capybara
        anchors.centerIn: parent
        width: parent.width; height: parent.height
        source: "qrc:/mcat/mascot.png"
        fillMode: Image.PreserveAspectFit; smooth: true; mipmap: true
        opacity: backend.busy ? 1 : 0.88
        Behavior on opacity { NumberAnimation { duration: 250 } }
        transform: Translate { id: bob; y: 0 }
    }
    SequentialAnimation {
        running: mascot.motion && !mascot.connecting
        loops: Animation.Infinite
        NumberAnimation { target: bob; property: "y"; from: 0; to: -4; duration: 1800; easing.type: Easing.InOutSine }
        NumberAnimation { target: bob; property: "y"; from: -4; to: 0; duration: 1800; easing.type: Easing.InOutSine }
        onStopped: bob.y=0
    }
    SequentialAnimation {
        running: mascot.motion && mascot.connecting
        loops: Animation.Infinite
        NumberAnimation { target: capybara; property: "scale"; from: 1; to: 1.035; duration: 650; easing.type: Easing.InOutSine }
        NumberAnimation { target: capybara; property: "scale"; from: 1.035; to: 1; duration: 650; easing.type: Easing.InOutSine }
        onStopped: capybara.scale=1
    }
    // Separate lightweight orbital highlight; the original art is preserved.
    Item {
        id: orbit
        anchors.centerIn: parent
        width: parent.width*0.94; height: width
        visible: backend.online && mascot.motion
        Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: 0; width: 5; height: 5; radius: 3; color: "#B794F6"; opacity: 0.9 }
        RotationAnimation on rotation { running: orbit.visible; from: 0; to: 360; duration: 8500; loops: Animation.Infinite }
    }
}

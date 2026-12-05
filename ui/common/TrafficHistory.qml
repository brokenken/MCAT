import QtQuick
import "SpeedHistory.js" as History

// A single sampler lives in Main, so navigation never resets the chart.
Item {
    id: history
    required property var backend
    readonly property bool online: backend.online
    property var samples: []
    visible: false
    onOnlineChanged: samples = []
    Timer {
        interval: 1000
        repeat: true
        running: history.online && Qt.application.state === Qt.ApplicationActive
        onTriggered: history.samples = History.append(history.samples,
            history.backend.speedDown, history.backend.speedUp, Date.now())
    }
}

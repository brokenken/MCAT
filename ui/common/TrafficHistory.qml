import QtQuick
import "SpeedHistory.js" as History

// A single history survives navigation and receives real Xray counter samples.
Item {
    id: history
    required property var backend
    readonly property bool busy: backend.busy
    property var samples: []
    property double now: Date.now()
    visible: false
    onBusyChanged: if (!busy) samples = []
    Connections {
        target: history.backend
        function onTrafficSample(downBytesPerSecond, upBytesPerSecond) {
            if (!history.busy) return
            const stamp = Date.now()
            history.samples = History.appendRaw(history.samples, downBytesPerSecond, upBytesPerSecond, stamp)
            history.now = stamp
        }
    }
    Timer {
        interval: 1000
        repeat: true
        // Window focus must not control data collection. This timer only scrolls the chart.
        running: history.busy
        onTriggered: {
            const stamp = Date.now()
            if (history.samples.length && (stamp < history.samples[history.samples.length-1].time || stamp-history.samples[0].time >= History.windowMs))
                history.samples = History.trim(history.samples, stamp)
            history.now = stamp
        }
    }
}

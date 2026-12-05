import QtQuick
import QtQuick.Controls
import "SpeedHistory.js" as History

Item {
    id: chart
    required property var ui
    property var samples: []
    implicitHeight: 104
    onSamplesChanged: plot.requestPaint()
    Canvas {
        id: plot
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onAvailableChanged: if (available) requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0,0,width,height)
            if (width < 2 || height < 2) return
            const top = 7, bottom = height - 7
            ctx.strokeStyle = "rgba(181,169,206,0.16)"
            ctx.lineWidth = 1
            for (let i=0; i<=3; ++i) {
                const y = top + (bottom-top)*i/3
                ctx.beginPath(); ctx.moveTo(0,y); ctx.lineTo(width,y); ctx.stroke()
            }
            const data = chart.samples
            if (!data.length) return
            const max = History.scale(data), newest = data[data.length-1].time
            function drawSeries(key, color) {
                ctx.strokeStyle = color; ctx.lineWidth = 2; ctx.lineJoin = "round"; ctx.lineCap = "round"
                let prev = null
                for (let i=0; i<data.length; ++i) {
                    const s=data[i], v=s[key]
                    if (v === null || !Number.isFinite(v)) { prev=null; continue }
                    const x=(width-4)*(1-(newest-s.time)/60000)+2
                    const y=bottom-(bottom-top)*v/max
                    if (prev && s.time-prev.time<=2200) {
                        ctx.beginPath(); ctx.moveTo(prev.x,prev.y); ctx.lineTo(x,y); ctx.stroke()
                    } else {
                        ctx.fillStyle=color; ctx.beginPath(); ctx.arc(x,y,1.5,0,Math.PI*2); ctx.fill()
                    }
                    prev={x:x,y:y,time:s.time}
                }
            }
            drawSeries("down", "#86E7B7")
            drawSeries("up", "#C4B5FD")
        }
    }
    Label {
        anchors.centerIn: parent
        visible: !chart.samples.some(s => s.down !== null || s.up !== null)
        text: "Нет данных о скорости"
        color: chart.ui.muted
        font.pixelSize: 12
    }
}

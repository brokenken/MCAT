import QtQuick
import QtQuick.Controls
import "SpeedHistory.js" as History

Item {
    id: chart
    required property var ui
    property var samples: []
    property double now: Date.now()
    implicitHeight: 104
    onSamplesChanged: plot.requestPaint()
    onNowChanged: plot.requestPaint()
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
            if (width < 5 || height < 16) return
            const top = 7, bottom = height - 7
            ctx.strokeStyle = "rgba(181,169,206,0.16)"
            ctx.lineWidth = 1
            for (let i=0; i<=3; ++i) {
                const y = top + (bottom-top)*i/3
                ctx.beginPath(); ctx.moveTo(0,y); ctx.lineTo(width,y); ctx.stroke()
            }
            const data = History.trim(chart.samples, chart.now)
            if (!data.length) return
            const max = History.scale(data)
            function drawSeries(key, color) {
                ctx.strokeStyle = color; ctx.fillStyle = color
                ctx.lineWidth = 2; ctx.lineJoin = "round"; ctx.lineCap = "round"
                const segments = History.segments(data,key)
                for (const segment of segments) {
                    ctx.beginPath()
                    for (let i=0; i<segment.length; ++i) {
                        const s=segment[i]
                        const x=(width-4)*(1-(chart.now-s.time)/History.windowMs)+2
                        const y=bottom-(bottom-top)*s[key]/max
                        if (segment.length===1) ctx.arc(x,y,1.5,0,Math.PI*2)
                        else if (i===0) ctx.moveTo(x,y)
                        else ctx.lineTo(x,y)
                    }
                    if (segment.length===1) ctx.fill(); else ctx.stroke()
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

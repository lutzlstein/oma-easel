import QtQuick

// A small raster, scaled to the tile. Keep the dot count bounded even at 4K.
Canvas {
    id: field
    required property SpinnerClock clock
    required property color ink
    property real labelWidth: 0
    property real labelHeight: 0
    readonly property real pitch: Math.max(10, parent.width / 56, parent.height / 36)
    readonly property int columns: Math.max(1, Math.round(parent.width / pitch))
    readonly property int rows: Math.max(1, Math.round(parent.height / pitch))
    readonly property real seed: Math.random() * 6.28
    property int step: 0
    width: columns * 4
    height: rows * 4
    transform: Scale {
        xScale: field.parent.width / field.width
        yScale: field.parent.height / field.height
    }
    smooth: false
    onInkChanged: requestPaint()
    onLabelWidthChanged: requestPaint()
    onLabelHeightChanged: requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    Connections {
        target: field.clock
        enabled: field.visible
        function onTriggered() {
            if (++field.step % 2 === 0)
                field.requestPaint()
        }
    }
    onPaint: {
        const ctx = getContext("2d")
        const w = canvasSize.width, h = canvasSize.height
        ctx.clearRect(0, 0, w, h)
        ctx.fillStyle = ink
        const t = step * 0.12 + seed
        const gapX = labelWidth * w / parent.width / 2
        const gapY = labelHeight * h / parent.height / 2
        for (let x = 2; x < w; x += 4) {
            const wave = Math.sin(x * .037 + t) + .55 * Math.sin(x * .08 - t * .7)
            for (let y = 2; y < h; y += 4) {
                if (Math.abs(x - w/2) < gapX && Math.abs(y - h/2) < gapY) continue
                const level = .5 + .5 * Math.cos(y * .10 + wave * 2 + t)
                const size = level > .88 ? 3 : level > .45 ? 2 : 1
                ctx.globalAlpha = .14 + .5 * level * level
                ctx.fillRect(x - 1, y - 1, size, size)
            }
        }
    }
}

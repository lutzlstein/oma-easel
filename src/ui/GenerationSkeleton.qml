import QtQuick

// A small raster, scaled to the tile. Keep the dot count bounded even at 4K.
// Each tile picks one of several patterns; motion follows the wall clock,
// so it moves at the same speed whatever the frame rate.
Canvas {
    id: field
    required property SpinnerClock clock
    required property color ink
    property real labelWidth: 0
    property real labelHeight: 0
    readonly property var patterns: ["waves", "ripple", "rain", "scan", "spiral", "twinkle"]
    property string pattern: patterns[Math.floor(Math.random() * patterns.length)]
    readonly property real pitch: Math.max(10, parent.width / 56, parent.height / 36)
    readonly property int columns: Math.max(1, Math.round(parent.width / pitch))
    readonly property int rows: Math.max(1, Math.round(parent.height / pitch))
    readonly property real seed: Math.random() * 6.28
    readonly property double born: Date.now()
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
    onPatternChanged: requestPaint()
    onVisibleChanged: if (visible) requestPaint()
    Connections {
        target: field.clock
        enabled: field.visible
        function onTriggered() {
            field.requestPaint()
        }
    }
    // A stable pseudo-random number in [0, 1) for a grid cell.
    function hash(i, j) {
        const v = Math.sin(i * 127.1 + j * 311.7 + seed * 17.3) * 43758.5453
        return v - Math.floor(v)
    }
    // How lit cell (i, j) is at time t, from 0 to 1.
    function level(i, j, t) {
        const cx = columns / 2, cy = rows / 2
        switch (pattern) {
        case "ripple": {
            const d = Math.hypot(i - cx, (j - cy) * 1.5)
            return .5 + .5 * Math.cos(d * .45 - t * 2.4)
        }
        case "rain": {
            // Columns of falling light with fading trails.
            const speed = 6 + 8 * hash(i, 0)
            const span = rows * 1.7
            const head = (t * speed + hash(i, 1) * span) % span
            const d = head - j
            return d >= 0 && d < 7 ? 1 - d / 7 : .04
        }
        case "scan": {
            // A soft diagonal band sweeping across, over a faint shimmer.
            const span = columns + rows * 1.3 + 16
            const u = i + j * 1.3
            const band = (t * 14) % span - 8
            return Math.exp(-((u - band) * (u - band)) / 30) + .12 * (.5 + .5 * Math.sin(u * .5 + t * 3))
        }
        case "spiral": {
            const a = Math.atan2(j - cy, (i - cx) / 1.5)
            const d = Math.hypot((i - cx) / 1.5, j - cy)
            return .5 + .5 * Math.cos(a * 3 + d * .35 - t * 2.2)
        }
        case "twinkle": {
            const h = hash(i, j)
            return Math.pow(.5 + .5 * Math.sin(t * (1.2 + h * 2.4) + h * 40), 6)
        }
        default: {
            const x = i * 4 + 2, y = j * 4 + 2
            const wave = Math.sin(x * .037 + t) + .55 * Math.sin(x * .08 - t * .7)
            return .5 + .5 * Math.cos(y * .10 + wave * 2 + t)
        }
        }
    }
    onPaint: {
        const ctx = getContext("2d")
        const w = canvasSize.width, h = canvasSize.height
        ctx.clearRect(0, 0, w, h)
        ctx.fillStyle = ink
        const t = (Date.now() - born) / 1000 * .8 + seed
        const gapX = labelWidth * w / parent.width / 2
        const gapY = labelHeight * h / parent.height / 2
        for (let i = 0; i * 4 + 2 < w; ++i) {
            const x = i * 4 + 2
            for (let j = 0; j * 4 + 2 < h; ++j) {
                const y = j * 4 + 2
                if (Math.abs(x - w/2) < gapX && Math.abs(y - h/2) < gapY) continue
                const value = Math.max(0, Math.min(1, level(i, j, t)))
                const size = value > .88 ? 3 : value > .45 ? 2 : 1
                ctx.globalAlpha = .14 + .5 * value * value
                ctx.fillRect(x - 1, y - 1, size, size)
            }
        }
    }
}

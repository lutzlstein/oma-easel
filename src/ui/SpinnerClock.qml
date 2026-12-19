import QtQuick
import QtQuick.Window

// One clock per window, independent of the number of pending images. It
// ticks at `fps`, backs off when frames arrive late (a busy machine) and
// speeds back up once they arrive on time.
Timer {
    required property Window host
    required property bool busy
    // Reduced motion: everything holds one frame.
    property bool still: false
    property int fps: 15
    readonly property int base: Math.round(1000 / fps)
    property double last: 0
    // Ticks since the clock started, for anything that steps.
    property int ticks: 0
    interval: base
    repeat: true
    running: busy && !still && host.visible && host.visibility !== Window.Minimized
    onRunningChanged: if (running) last = Date.now()
    onTriggered: {
        const now = Date.now()
        if (now - last > interval * 1.5)
            interval = Math.min(interval * 2, base * 8)
        else if (interval > base)
            interval = Math.max(base, interval / 2)
        last = now
        ticks++
    }
}

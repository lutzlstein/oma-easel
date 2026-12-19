import QtQuick
import QtQuick.Window

// One clock per window, independent of the number of pending images.
Timer {
    required property Window host
    required property bool busy
    property double last: 0
    interval: 200
    repeat: true
    running: busy && host.visible && host.visibility !== Window.Minimized
    onRunningChanged: if (running) last = Date.now()
    onTriggered: {
        const now = Date.now()
        if (now - last > interval * 1.5 && interval < 800)
            interval *= 2
        last = now
    }
}

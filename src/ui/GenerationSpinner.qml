import QtQuick


// Each visible glyph follows its own path on a shared clock.
Item {
    id: glyph
    required property SpinnerClock clock
    property color ink: "white"
    property int pitch: 4
    implicitWidth: 5 * pitch
    implicitHeight: implicitWidth
    visible: clock.busy

    readonly property var paths: [
        [1, 2, 3, 9, 14, 19, 23, 22, 21, 15, 10, 5],
        [0, 1, 2, 3, 4, 9, 14, 19, 24, 23, 22, 21, 20, 15, 10, 5, 6, 7, 8, 13, 18, 17, 16, 11, 12],
        [10, 6, 7, 13, 19, 18, 12, 8, 9, 14, 18, 17, 11, 5],
        [2, 8, 14, 18, 22, 16, 10, 6]
    ]
    property int pattern: -1
    property int frame: 0
    property double stepped: 0
    readonly property var path: paths[Math.max(0, pattern)]
    function shuffle() {
        pattern = (pattern + 1 + Math.floor(Math.random() * (paths.length - 1))) % paths.length
        frame = 0
    }
    Component.onCompleted: {
        pattern = Math.floor(Math.random() * paths.length)
        frame = Math.floor(Math.random() * path.length)
    }
    Connections {
        target: glyph.clock
        enabled: glyph.visible
        // The glyph keeps its own pace, about five steps a second,
        // whatever rate the clock runs at.
        function onTriggered() {
            if (Date.now() - glyph.stepped < 190)
                return
            glyph.stepped = Date.now()
            if (++glyph.frame >= glyph.path.length)
                glyph.shuffle()
        }
    }
    Repeater {
        model: glyph.visible ? 25 : 0
        Rectangle {
            required property int index
            x: (index % 5) * glyph.pitch
            y: Math.floor(index / 5) * glyph.pitch
            width: glyph.pitch - 1
            height: width
            color: glyph.ink
            opacity: {
                const n = glyph.path.length
                for (let i = 0; i < 5; ++i)
                    if (glyph.path[(glyph.frame + n - i) % n] === index)
                        return 1 - i * .18
                return .08
            }
        }
    }
}

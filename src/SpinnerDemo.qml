import QtQuick
import QtQuick.Window
import "ui"

Window {
    id: demo
    visible: true
    width: 420
    height: 180
    color: "#101411"
    title: "Oma Easel · Spinner demo"
    SpinnerClock { id: cadence; host: demo; busy: true }
    Column {
        anchors.centerIn: parent
        spacing: 18
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 16
            GenerationSpinner {
                id: spinner
                clock: cadence
                pitch: 7
                ink: "#91d99a"
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "Generating…"
                font.family: "monospace"
                font.pixelSize: 17
                color: "#e5d295"
            }
        }
        Text {
            text: "Space  shuffle     Esc  close"
            font.family: "monospace"
            font.pixelSize: 12
            color: "#adb5ad"
        }
    }
    Shortcut { sequence: "Space"; onActivated: spinner.shuffle() }
    Shortcut { sequence: "Escape"; onActivated: demo.close() }
}

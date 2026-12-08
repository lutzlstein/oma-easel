import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "ui"

// Placeholder window: per-display background control lands here once the
// display backend is reworked.
ApplicationWindow {
    id: window
    objectName: "displaysWindow"
    title: qsTr("Displays")
    width: 760
    height: 520
    minimumWidth: 420
    minimumHeight: 320
    visible: false
    transientParent: null
    readonly property var s: theme.style
    color: theme.glassy ? Qt.alpha(s.background, theme.glassAlpha) : s.background
    font.family: s.fontFamily
    font.pixelSize: s.fontSize

    function open() {
        show()
        raise()
        requestActivate()
    }
    Shortcut { sequence: "Escape"; context: Qt.WindowShortcut; onActivated: window.close() }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18 * s.spacing
        spacing: 12 * s.spacing
        RowLayout {
            Layout.fillWidth: true
            OText { Layout.fillWidth: true; text: qsTr("Displays"); size: 1.5; elide: Text.ElideRight }
            OButton { text: qsTr("Close"); onClicked: window.close() }
        }
        OText {
            Layout.fillWidth: true
            Layout.fillHeight: true
            wrapMode: Text.Wrap
            muted: true
            text: qsTr("Nothing here yet. This window will hold per-display background control.")
        }
    }
}
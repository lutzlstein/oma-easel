import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "ui"

ApplicationWindow {
    id: window
    objectName: "backgroundsWindow"
    title: qsTr("Backgrounds · %1").arg(studio.themeName)
    width: 1160
    height: 840
    minimumWidth: 420
    minimumHeight: 560
    visible: false
    transientParent: null
    readonly property var s: theme.style
    readonly property bool compact: width < 760 * s.spacing
    readonly property var images: studio.backgroundHistory
    // Single selection: the history image that is highlighted. Applying is
    // being reworked, so for now this only marks the pick.
    property string selectedPath: ""
    property string filter: ""
    readonly property var shownImages: images.filter(image => {
        const text = (image.scene + " " + image.name + " " + image.ratio).toLowerCase()
        return text.indexOf(filter.toLowerCase()) >= 0
    })
    signal openCandidate(string batch, string path)
    signal openDisplays()
    signal openThemes()

    // Glassy windows: see-through like Omarchy's terminals, so Hyprland's
    // blur shows behind. Popups, cards, and text stay solid.
    color: theme.glassy ? Qt.alpha(s.background, theme.glassAlpha) : s.background
    font.family: s.fontFamily
    font.pixelSize: s.fontSize

    function open() {
        studio.refreshMonitors()
        show()
        raise()
        requestActivate()
    }
    function imageFor(path) { return images.find(image => image.path === path) || ({}) }
    function labelFor(path) {
        const image = imageFor(path)
        return image.scene ? image.scene + " · " + image.name : path.split("/").pop()
    }
    Connections {
        target: studio
        function onThemeChanged() { window.selectedPath = "" }
    }
    Shortcut { sequence: "Escape"; context: Qt.WindowShortcut; onActivated: window.close() }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18 * s.spacing
        spacing: 12 * s.spacing
        RowLayout {
            Layout.fillWidth: true
            OText { Layout.fillWidth: true; text: qsTr("Backgrounds · %1").arg(studio.themeName); size: 1.5; elide: Text.ElideRight }
            OButton { text: qsTr("Close"); onClicked: window.close() }
        }
        OText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            muted: true
            text: qsTr("Choose a background from history. Saved to the desktop theme: %1.").arg(studio.desktopThemeName)
        }
        RowLayout {
            Layout.fillWidth: true
            OText { Layout.fillWidth: true; text: qsTr("History · %1 images").arg(window.images.length) }
            OField {
                Layout.preferredWidth: (window.compact ? 110 : 220) * s.spacing
                placeholderText: qsTr("Search history")
                onTextChanged: window.filter = text
            }
        }

        GridView {
            id: gallery
            objectName: "backgroundHistoryGallery"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            cellWidth: width / Math.max(1, Math.floor(width / (240 * s.spacing)))
            cellHeight: 215 * s.spacing
            model: window.shownImages
            ScrollBar.vertical: ScrollBar {}
            delegate: ColumnLayout {
                id: entry
                required property var modelData
                width: gallery.cellWidth - 12 * s.spacing
                height: gallery.cellHeight - 12 * s.spacing
                spacing: 4 * s.spacing
                Thumbnail {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    path: entry.modelData.path
                    fillMode: Image.PreserveAspectFit
                    chosen: window.selectedPath === path
                    caption: entry.modelData.ratio + (entry.modelData.keptAs ? qsTr(" · saved") : "")
                    onClicked: window.selectedPath = entry.modelData.path
                }
                OText { Layout.fillWidth: true; text: entry.modelData.scene || qsTr("Untitled"); elide: Text.ElideRight }
                OText {
                    Layout.fillWidth: true
                    muted: true
                    elide: Text.ElideRight
                    text: entry.modelData.companionOf ? qsTr("Companion of %1").arg(window.labelFor(entry.modelData.companionOf))
                                                     : entry.modelData.name
                }
                RowLayout {
                    OButton { text: qsTr("Open batch"); onClicked: window.openCandidate(entry.modelData.batch, entry.modelData.path) }
                    OButton { text: qsTr("Reference"); onClicked: studio.toggleReference(entry.modelData.path) }
                }
            }
            OText {
                anchors.centerIn: parent
                width: parent.width - 24 * s.spacing
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: gallery.count === 0
                muted: true
                text: window.images.length === 0 ? qsTr("No images in history for this theme. Generate or import images in the main window first.")
                                                 : qsTr("No history images match this search.")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            OText {
                Layout.fillWidth: true
                text: studio.message
                wrapMode: Text.Wrap
            }
            OText { muted: true; text: qsTr("Applying is being reworked.") }
            OButton {
                objectName: "applyBackgroundsButton"
                text: qsTr("Apply")
                primary: true
                enabled: false
            }
            OButton { text: qsTr("Displays"); onClicked: window.openDisplays() }
            OButton { text: qsTr("Theme"); onClicked: window.openThemes() }
        }
    }
}
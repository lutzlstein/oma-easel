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
    readonly property var mainMonitor: studio.monitors.find(m => m.primary) || ({})
    property var assignments: ({})
    property string choosingShape: ""
    property string filter: ""
    readonly property string mainPath: assignments[mainMonitor.name] || ""
    readonly property var mainImage: imageFor(mainPath)
    readonly property var shownImages: images.filter(image => {
        const text = (image.scene + " " + image.name + " " + image.ratio).toLowerCase()
        return text.indexOf(filter.toLowerCase()) >= 0
    })
    readonly property bool complete: studio.monitors.length > 0 && studio.monitors.every(m =>
        assignments[m.name] && images.some(image => image.path === assignments[m.name]))
    signal openCandidate(string batch, string path)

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
    function choose(path) {
        if (studio.applyingBackgrounds)
            return
        if (!choosingShape || choosingShape === mainMonitor.shape) {
            const plan = studio.displayPlan(path)
            if (!plan[mainMonitor.name]) {
                for (const monitor of studio.monitors)
                    if (monitor.shape === mainMonitor.shape) plan[monitor.name] = path
            }
            assignments = plan
        } else {
            const plan = Object.assign({}, assignments)
            for (const monitor of studio.monitors)
                if (monitor.shape === choosingShape) plan[monitor.name] = path
            assignments = plan
        }
        choosingShape = ""
    }
    function useMain(shape) {
        choosingShape = shape
        choose(mainPath)
    }
    Connections {
        target: studio
        function onThemeChanged() { window.assignments = ({}); window.choosingShape = "" }
    }
    Shortcut { sequence: "Escape"; context: Qt.WindowShortcut; onActivated: window.close() }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18 * s.spacing
        spacing: 12 * s.spacing
        RowLayout {
            Layout.fillWidth: true
            OText { Layout.fillWidth: true; text: qsTr("Backgrounds · %1").arg(studio.themeName); size: 1.5; elide: Text.ElideRight }
            OButton { text: qsTr("Refresh displays"); enabled: !studio.applyingBackgrounds; onClicked: studio.refreshMonitors() }
            OButton { text: qsTr("Close"); onClicked: window.close() }
        }
        OText {
            Layout.fillWidth: true
            visible: studio.monitors.length === 0
            text: qsTr("No connected displays were found. Connect a display, then refresh.")
            wrapMode: Text.Wrap
        }
        OText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            muted: true
            text: qsTr("Choose a background from history, review its companions, then apply the set. Saved to the desktop theme: %1.").arg(studio.desktopThemeName)
        }
        OText {
            Layout.fillWidth: true
            visible: studio.monitors.length > 1 && !studio.perScreen
            wrapMode: Text.Wrap
            color: s.accent
            text: qsTr("Your renderer shows one image on every display. Companions require the Oma Easel per-screen renderer.")
        }

        // Each tile is a draft for a physical display. Same-shape displays
        // deliberately share a choice because versions are saved by shape.
        ScrollView {
            id: displaysScroll
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(window.height * 0.3, (window.compact ? 210 : 255) * s.spacing)
            contentHeight: availableHeight
            clip: true
            Row {
                height: displaysScroll.availableHeight
                spacing: 10 * s.spacing
                Repeater {
                    model: studio.monitors
                    delegate: Rectangle {
                        id: display
                        required property var modelData
                        readonly property string path: window.assignments[modelData.name] || ""
                        width: (window.compact ? 210 : 260) * s.spacing
                        height: displaysScroll.availableHeight
                        color: Qt.alpha(s.controlColor, s.normalFill)
                        border.width: 1
                        border.color: window.choosingShape === modelData.shape ? s.border : Qt.alpha(s.controlColor, s.normalBorderAlpha)
                        radius: theme.radius
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 10 * s.spacing
                            spacing: 5 * s.spacing
                            OText { Layout.fillWidth: true; text: display.modelData.name + " · " + display.modelData.ratio; elide: Text.ElideRight }
                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: Math.min(parent.width, parent.height * display.modelData.aspect)
                                    height: width / display.modelData.aspect
                                    color: s.background
                                    Image {
                                        anchors.fill: parent
                                        source: display.path ? "file://" + display.path : ""
                                        sourceSize.height: 220
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                    }
                                    OText {
                                        anchors.fill: parent
                                        wrapMode: Text.Wrap
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        text: display.modelData.primary ? qsTr("Choose a background") : qsTr("Choose a companion")
                                        visible: !display.path && parent.width > 100 * s.spacing
                                        muted: true
                                    }
                                }
                            }
                            OText {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: display.modelData.primary ? qsTr("Main background")
                                      : window.mainPath ? qsTr("Companion of %1").arg(window.labelFor(window.mainPath)) : qsTr("Choose the main background first")
                            }
                            OText {
                                Layout.fillWidth: true
                                muted: true
                                elide: Text.ElideRight
                                text: display.path ? window.labelFor(display.path) : qsTr("No image selected")
                            }
                            OText {
                                Layout.fillWidth: true
                                muted: true
                                elide: Text.ElideRight
                                text: qsTr("Now: %1").arg(display.modelData.shown ? display.modelData.shown.split("/").pop() : qsTr("unknown"))
                            }
                            RowLayout {
                                OButton {
                                    text: qsTr("Choose")
                                    enabled: !studio.applyingBackgrounds && (display.modelData.primary || window.mainPath !== "")
                                    onClicked: window.choosingShape = display.modelData.shape
                                }
                                OButton {
                                    visible: !display.modelData.primary
                                    text: qsTr("Use main image")
                                    enabled: window.mainPath !== "" && !studio.applyingBackgrounds
                                    onClicked: window.useMain(display.modelData.shape)
                                }
                            }
                        }
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            OText {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: window.choosingShape && window.choosingShape !== window.mainMonitor.shape
                      ? qsTr("Choose a %1 companion for “%2” from history").arg(window.choosingShape.replace("x", ":")).arg(window.mainImage.scene || window.mainImage.name || "")
                      : qsTr("History · %1 images · choose a main background").arg(window.images.length)
            }
            OButton {
                visible: window.choosingShape !== ""
                text: qsTr("Cancel choice")
                onClicked: window.choosingShape = ""
            }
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
                    chosen: Object.values(window.assignments).indexOf(path) >= 0
                    dimmed: window.choosingShape !== "" && window.choosingShape !== entry.modelData.shape
                    caption: entry.modelData.ratio + (entry.modelData.keptAs ? qsTr(" · saved") : "")
                    onClicked: window.choose(entry.modelData.path)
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
        OText {
            Layout.fillWidth: true
            text: qsTr("Displays with the same shape share a companion. Images are cropped to fill each display.")
            wrapMode: Text.Wrap
            muted: true
        }
        RowLayout {
            Layout.fillWidth: true
            OText {
                Layout.fillWidth: true
                text: studio.message
                wrapMode: Text.Wrap
            }
            OButton {
                objectName: "applyBackgroundsButton"
                text: studio.applyingBackgrounds ? qsTr("Checking displays…") : qsTr("Apply to all displays")
                primary: true
                enabled: window.complete && !studio.applyingBackgrounds
                onClicked: studio.applyDisplayPlan(window.assignments)
            }
        }
    }
}

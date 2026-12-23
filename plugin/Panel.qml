import QtQuick
import QtQuick.Controls as QQC
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui

// What a click on the bar widget opens once Oma Easel is installed: the saved
// sets, a theme's library with Apply, and what is generating. Everything it
// shows and does goes through the app's own commands (`oma-easel library` and
// `oma-easel apply`) and Omarchy's; it never touches the app's files.
Panel {
  id: root
  moduleName: "io.github.lutzlstein.oma-easel"
  ipcTarget: "io.github.lutzlstein.oma-easel"
  // The bar's own summon/toggle routing reaches the widget; a handler per
  // monitor would only compete for the target.
  manageIpc: false

  // The bar widget: it owns the app's status and knows how to open the app.
  property var hostWidget: null
  property Item anchorItem: null

  readonly property color foreground: Commons.Color.popups.text
  readonly property color accent: Commons.Color.accent
  readonly property color dim: Qt.darker(foreground, 1.5)
  readonly property string fontFamily: bar ? bar.fontFamily : Style.font.family
  readonly property string app: hostWidget ? hostWidget.app : "oma-easel"
  readonly property var batches: hostWidget ? hostWidget.batches : []

  // --- library ------------------------------------------------------------

  // The theme being looked at. Choosing one changes nothing on the desktop.
  property string theme: ""
  property string themeName: ""
  property string currentTheme: ""
  property var themes: []
  property var images: []
  property var sets: []
  property string selected: ""
  property string message: ""
  property bool failed: false
  readonly property bool applying: applyRun.running
  readonly property bool switches: theme !== "" && theme !== currentTheme

  property string wantedTheme: ""

  function load(slug) {
    wantedTheme = slug
    if (libraryRun.running) return   // picked up when it exits
    libraryRun.asked = slug
    libraryRun.command = slug === "" ? [root.app, "library", "--json"] : [root.app, "library", slug, "--json"]
    libraryRun.running = true
  }

  function show(data) {
    root.currentTheme = data.current || ""
    root.themes = (data.themes || []).map(function(t) { return { value: t.slug, label: t.name } })
    root.sets = data.sets || []
    root.images = data.images || []
    root.themeName = data.themeName || ""
    root.theme = data.theme || ""
    // Keep a choice that is still there; else start on what the desktop shows.
    var kept = "", shown = ""
    for (var i = 0; i < root.images.length; i++) {
      if (root.images[i].path === root.selected) kept = root.selected
      if (root.images[i].shown) shown = root.images[i].path
    }
    root.selected = kept || shown
    root.imageIndex = Math.max(0, Math.min(root.imageIndex, root.images.length - 1))
    root.setIndex = Math.max(0, Math.min(root.setIndex, root.sets.length - 1))
  }

  function say(text, isFailure) {
    root.message = text
    root.failed = isFailure === true
  }

  function applySet(entry) {
    if (!entry || root.applying) return
    applyRun.browse = entry.theme
    run([root.app, "apply", "--set", entry.name, "--theme", entry.theme], "Applying " + entry.name + "…")
  }

  function applySelected() {
    if (root.selected === "" || root.applying) return
    applyRun.browse = root.theme
    run([root.app, "apply", root.selected, "--theme", root.theme],
        root.switches ? "Switching to " + root.themeName + "…" : "Applying…")
  }

  function nextBackground() {
    if (root.applying) return
    // It follows the current theme, so the library does too.
    applyRun.browse = ""
    run(["omarchy-theme-bg-next"], "Changing the background…")
  }

  function run(command, text) {
    say(text)
    applyRun.command = command
    applyRun.running = true
  }

  Process {
    id: libraryRun
    property string asked: ""
    stdout: StdioCollector { id: libraryOut }
    stderr: StdioCollector { id: libraryError }
    onExited: function(code) {
      if (root.wantedTheme !== asked) {
        Qt.callLater(function() { root.load(root.wantedTheme) })
        return
      }
      var data = null
      if (code === 0) {
        try { data = JSON.parse(libraryOut.text) } catch (e) { data = null }
      }
      if (data) root.show(data)
      // Versions before this panel don't know the command: they print their
      // usage and give no reason.
      else root.say(String(libraryError.text).trim().replace(/^oma-easel: /, "")
                    || "Update Oma Easel to see your sets and library here.", true)
    }
  }

  Process {
    id: applyRun
    property string browse: ""
    stdout: StdioCollector { id: applyOut }
    stderr: StdioCollector { id: applyError }
    onExited: function(code) {
      if (code === 0) root.say(String(applyOut.text).trim())
      else root.say(String(applyError.text).trim().replace(/^oma-easel: /, "") || "That didn't work. Nothing was changed.", true)
      // What the desktop shows now is what's selected.
      if (code === 0) root.selected = ""
      root.load(browse)
    }
  }

  onOpenedChanged: if (opened) {
    cursorActive = false
    selected = ""
    say("")
    load("")
  }

  // --- keyboard -----------------------------------------------------------

  readonly property int columns: 3
  property bool cursorActive: false
  property string section: "header"
  property int headerIndex: 0
  property int setIndex: 0
  property int imageIndex: 0

  function sections() {
    var list = ["header"]
    if (sets.length > 0) list.push("sets")
    if (themes.length > 0) list.push("theme")
    if (images.length > 0) { list.push("images"); list.push("apply") }
    return list
  }

  function moveCursor(dx, dy) {
    if (!cursorActive) { cursorActive = true; return }
    if (dx !== 0) {
      if (section === "header") headerIndex = Math.max(0, Math.min(1, headerIndex + dx))
      else if (section === "sets") setIndex = Math.max(0, Math.min(sets.length - 1, setIndex + dx))
      else if (section === "images") imageIndex = Math.max(0, Math.min(images.length - 1, imageIndex + dx))
      return
    }
    if (section === "images") {
      var next = imageIndex + dy * columns
      var lastRow = Math.floor((images.length - 1) / columns)
      if (next >= 0 && Math.floor(next / columns) <= lastRow) {
        imageIndex = Math.min(next, images.length - 1)
        return
      }
    }
    var list = sections()
    section = list[Math.max(0, Math.min(list.length - 1, list.indexOf(section) + dy))]
  }

  function activateCursor() {
    if (!cursorActive) return
    if (section === "header") headerIndex === 0 ? openApp() : nextBackground()
    else if (section === "sets") applySet(sets[setIndex])
    else if (section === "theme" && panel.loadedContent) panel.loadedContent.themePicker.open()
    else if (section === "images" && images[imageIndex]) {
      // Enter chooses, and a second Enter applies the choice.
      if (selected === images[imageIndex].path) applySelected()
      else selected = images[imageIndex].path
    } else if (section === "apply") applySelected()
  }

  function pointAt(name) {
    cursorActive = true
    section = name
  }

  function openApp() {
    close()
    if (hostWidget) hostWidget.openApp()
  }

  function elapsed(seconds) {
    var s = Math.max(0, Math.round(seconds || 0))
    return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0")
  }

  KeyboardPanel {
    id: panel
    anchorItem: root.anchorItem
    owner: root.hostWidget || root
    bar: root.bar
    open: root.opened
    focusTarget: panel.loadedContent
    contentWidth: panel.fittedContentWidth(Style.space(440))
    contentHeight: panel.fittedContentHeight(panel.loadedContentHeight)

    content: PanelKeyCatcher {
      id: keys
      property alias themePicker: themePicker
      anchors.fill: parent
      implicitHeight: column.implicitHeight
      blocked: themePicker.popupOpen
      onMoveRequested: function(dx, dy) { root.moveCursor(dx, dy) }
      onActivateRequested: root.activateCursor()
      onCloseRequested: root.close()
      onTabRequested: function(direction) {
        if (root.hostWidget && root.bar && typeof root.bar.switchPanelFrom === "function")
          root.bar.switchPanelFrom(root.hostWidget, direction)
      }

      // On a screen too short for all of it, the whole panel scrolls.
      Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height

        Column {
          id: column
          width: flick.width
          spacing: Style.spacing.panelGap

          // The app itself.
          Item {
            width: parent.width
            height: openButton.implicitHeight

            Text {
              anchors.left: parent.left
              anchors.right: actions.left
              anchors.verticalCenter: parent.verticalCenter
              text: "Oma Easel"
              textFormat: Text.PlainText
              color: root.foreground
              font.family: root.fontFamily
              font.pixelSize: Style.font.heading
              font.bold: true
              elide: Text.ElideRight
            }
            Row {
              id: actions
              anchors.right: parent.right
              spacing: Style.spacing.controlGap

              Button {
                id: openButton
                text: root.hostWidget && root.hostWidget.running ? "Switch to app" : "Open app"
                bordered: true
                foreground: root.foreground
                fontFamily: root.fontFamily
                hasCursor: root.cursorActive && root.section === "header" && root.headerIndex === 0
                onHovered: function(on) { if (on) { root.pointAt("header"); root.headerIndex = 0 } }
                onClicked: root.openApp()
              }
              Button {
                text: "Next background"
                bordered: true
                enabled: !root.applying
                opacity: enabled ? 1 : 0.5
                foreground: root.foreground
                fontFamily: root.fontFamily
                hasCursor: root.cursorActive && root.section === "header" && root.headerIndex === 1
                onHovered: function(on) { if (on) { root.pointAt("header"); root.headerIndex = 1 } }
                onClicked: root.nextBackground()
              }
            }
          }

          // Saved sets: a click applies one.
          Column {
            width: parent.width
            spacing: Style.spacing.controlGap
            visible: root.sets.length > 0

            PanelSectionHeader {
              text: "Saved sets"
              foreground: root.foreground
              fontFamily: root.fontFamily
            }
            ListView {
              id: setList
              width: parent.width
              height: Math.round(tileWidth * 9 / 16) + Style.space(38)
              readonly property real tileWidth: (width - 2 * spacing) / 2.5
              orientation: ListView.Horizontal
              spacing: Style.spacing.controlGap
              clip: true
              boundsBehavior: Flickable.StopAtBounds
              model: root.sets
              currentIndex: root.setIndex
              onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
              QQC.ScrollBar.horizontal: QQC.ScrollBar { policy: QQC.ScrollBar.AsNeeded }

              WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: function(event) {
                  var delta = event.pixelDelta.x || event.pixelDelta.y || event.angleDelta.x || event.angleDelta.y
                  setList.contentX = Math.max(0, Math.min(Math.max(0, setList.contentWidth - setList.width), setList.contentX - delta))
                }
              }

              delegate: Tile {
                required property var modelData
                required property int index
                width: setList.tileWidth
                height: setList.height - Style.space(6)
                entry: modelData
                detail: modelData.themeName
                hasCursor: root.cursorActive && root.section === "sets" && root.setIndex === index
                onPointed: { root.pointAt("sets"); root.setIndex = index }
                onClicked: root.applySet(modelData)
              }
            }
          }

          PanelSeparator {
            visible: root.sets.length > 0
            foreground: root.foreground
          }

          // One theme's library: choose an image, then Apply.
          Column {
            width: parent.width
            spacing: Style.spacing.controlGap
            visible: root.themes.length > 0

            PanelSectionHeader {
              text: "Theme library"
              foreground: root.foreground
              fontFamily: root.fontFamily
            }
            SearchableDropdown {
              id: themePicker
              width: parent.width
              showLabel: false
              options: root.themes
              placeholderText: "Search themes"
              foreground: root.foreground
              fontFamily: root.fontFamily
              hasCursor: root.cursorActive && root.section === "theme"
              onHovered: function(on) { if (on) root.pointAt("theme") }
              onChanged: function(slug) {
                root.selected = ""
                root.say("")
                root.load(slug)
              }
              // Choosing sets value itself, which would end a plain binding.
              Binding on value { value: root.theme }
              onPopupOpenChanged: if (!popupOpen) keys.forceActiveFocus()
            }
            Text {
              visible: root.images.length === 0 && !libraryRun.running
              width: parent.width
              text: "This theme has no backgrounds yet."
              textFormat: Text.PlainText
              color: root.dim
              font.family: root.fontFamily
              font.pixelSize: Style.font.bodySmall
            }
            GridView {
              id: grid
              visible: root.images.length > 0
              // Each cell ends in a gap; the last one hangs past the edge.
              width: parent.width + Style.spacing.controlGap
              // Two and a half rows, so a longer library shows it goes on.
              height: Math.min(contentHeight, Math.round(cellHeight * 2.5))
              cellWidth: Math.floor(width / root.columns)
              cellHeight: Math.round((cellWidth - Style.spacing.controlGap) * 9 / 16) + Style.space(24) + Style.spacing.controlGap
              clip: true
              boundsBehavior: Flickable.StopAtBounds
              model: root.images
              currentIndex: root.imageIndex
              onCurrentIndexChanged: positionViewAtIndex(currentIndex, GridView.Contain)
              QQC.ScrollBar.vertical: QQC.ScrollBar { policy: QQC.ScrollBar.AsNeeded }

              delegate: Item {
                id: cell
                required property var modelData
                required property int index
                width: grid.cellWidth
                height: grid.cellHeight

                Tile {
                  width: parent.width - Style.spacing.controlGap
                  height: parent.height - Style.spacing.controlGap
                  entry: cell.modelData
                  current: root.selected === cell.modelData.path
                  hasCursor: root.cursorActive && root.section === "images" && root.imageIndex === cell.index
                  onPointed: { root.pointAt("images"); root.imageIndex = cell.index }
                  onClicked: root.selected = cell.modelData.path
                  onDoubleClicked: { root.selected = cell.modelData.path; root.applySelected() }
                }
              }
            }
            Button {
              visible: root.images.length > 0
              width: parent.width
              text: root.applying ? "Applying…" : root.switches ? "Apply and switch to " + root.themeName : "Apply"
              bordered: true
              enabled: root.selected !== "" && !root.applying
              opacity: enabled ? 1 : 0.5
              foreground: root.foreground
              fontFamily: root.fontFamily
              hasCursor: root.cursorActive && root.section === "apply"
              onHovered: function(on) { if (on) root.pointAt("apply") }
              onClicked: root.applySelected()
            }
          }

          Text {
            visible: root.message !== ""
            width: parent.width
            text: root.message
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            maximumLineCount: 4
            elide: Text.ElideRight
            color: root.failed ? Commons.Color.urgent : root.dim
            font.family: root.fontFamily
            font.pixelSize: Style.font.bodySmall
          }

          PanelSeparator { foreground: root.foreground }

          // What the app is making right now.
          Column {
            width: parent.width
            spacing: Style.spacing.controlGap

            PanelSectionHeader {
              text: "Generating"
              foreground: root.foreground
              fontFamily: root.fontFamily
            }
            Text {
              visible: root.batches.length === 0
              text: "Nothing is generating."
              textFormat: Text.PlainText
              color: root.dim
              font.family: root.fontFamily
              font.pixelSize: Style.font.bodySmall
            }
            Repeater {
              model: root.batches

              Column {
                id: batch
                required property var modelData
                readonly property int total: Math.max(1, modelData.total || 1)
                readonly property int done: Math.max(0, total - (modelData.pending || 0))
                width: parent.width
                spacing: Style.spacing.labelGap

                Text {
                  width: parent.width
                  text: String(batch.modelData.scene || "Untitled").replace(/\s+/g, " ").slice(0, 200)
                  textFormat: Text.PlainText
                  color: root.foreground
                  font.family: root.fontFamily
                  font.pixelSize: Style.font.body
                  elide: Text.ElideRight
                }
                Text {
                  width: parent.width
                  text: (batch.modelData.themeName || "") + " · " + batch.done + " of " + batch.total + " done · "
                        + root.elapsed(batch.modelData.seconds)
                  textFormat: Text.PlainText
                  color: root.dim
                  font.family: root.fontFamily
                  font.pixelSize: Style.font.caption
                  elide: Text.ElideRight
                }
                Rectangle {
                  width: parent.width
                  height: Style.space(3)
                  color: Util.alpha(root.foreground, 0.15)

                  Rectangle {
                    width: parent.width * batch.done / batch.total
                    height: parent.height
                    color: root.accent
                    Behavior on width { NumberAnimation { duration: Style.duration(200) } }
                  }
                }
              }
            }
          }
        }
      }
    }
  }

  // A picture with its name under it. A dot marks what the desktop shows.
  component Tile: CursorSurface {
    id: tile
    property var entry: ({})
    property string detail: ""
    signal pointed()
    signal clicked()
    signal doubleClicked()

    foreground: root.foreground
    bordered: true

    Image {
      id: picture
      anchors.left: parent.left
      anchors.right: parent.right
      anchors.top: parent.top
      anchors.bottom: labels.top
      anchors.margins: Style.spacing.xs
      source: "file://" + String(tile.entry.thumb || tile.entry.path || "").split("/").map(encodeURIComponent).join("/")
      sourceSize.width: 400
      fillMode: Image.PreserveAspectCrop
      asynchronous: true
    }
    Column {
      id: labels
      anchors.left: parent.left
      anchors.right: parent.right
      anchors.bottom: parent.bottom
      anchors.margins: Style.spacing.sm

      Text {
        width: parent.width
        text: (tile.entry.shown ? "● " : "") + String(tile.entry.name || "")
        textFormat: Text.PlainText
        color: tile.entry.shown ? root.accent : root.foreground
        font.family: root.fontFamily
        font.pixelSize: Style.font.caption
        elide: Text.ElideRight
      }
      Text {
        visible: tile.detail !== ""
        width: parent.width
        text: tile.detail
        textFormat: Text.PlainText
        color: root.dim
        font.family: root.fontFamily
        font.pixelSize: Style.font.caption
        elide: Text.ElideRight
      }
    }
    // The choice Apply acts on, plain to see beside a hover.
    Rectangle {
      anchors.fill: parent
      visible: tile.current
      color: "transparent"
      radius: Style.cornerRadius
      border.width: Style.space(2)
      border.color: root.accent
    }
    MouseArea {
      anchors.fill: parent
      hoverEnabled: true
      cursorShape: Qt.PointingHandCursor
      onEntered: tile.pointed()
      onClicked: tile.clicked()
      onDoubleClicked: tile.doubleClicked()
    }
  }
}

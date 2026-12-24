import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui

// Bar companion for the Oma Easel app. It opens a panel (Panel.qml) with the
// saved sets, theme libraries and progress, shows how many images are
// generating, and offers the install command when the app is missing. It only reads the status file the app writes at
// $XDG_RUNTIME_DIR/oma-easel/status.json; it never touches the app's data.
BarWidget {
  id: root
  moduleName: "io.github.lutzlstein.oma-easel"

  readonly property string statusPath: (Quickshell.env("OMA_EASEL_STATUS") || (Quickshell.env("XDG_RUNTIME_DIR") + "/oma-easel/status.json"))
  property bool installed: true
  property bool running: false
  property int generating: 0
  property int total: 0
  property string themeName: ""
  property var batches: []
  // The running app's own program, so a panel and app from the same build
  // work together; otherwise the installed one.
  property string app: "oma-easel"

  // The app release a click installs when the app is missing, and the SHA-256
  // of its package. bin/sync-plugin in the app's repository writes both lines
  // for each release; a package can't hold its own checksum, so the copy the
  // app ships names the release before it.
  readonly property string appVersion: "0.5.2"
  readonly property string appSha256: "296e448e8863f150ca2e1aaf9769d3c39a58a1dc15714c0032e7f59d43d8f5d4"
  // Downloaded first: given a URL, pacman also wants a signature file, which
  // the release doesn't have, and fails with a 404. Nothing is installed
  // unless the file matches the checksum.
  readonly property string installCommand: "f=\"$(mktemp -d)/oma-easel-x86_64.pkg.tar.zst\""
    + " && curl -fL -o \"$f\" https://github.com/lutzlstein/oma-easel/releases/download/v" + root.appVersion + "/oma-easel-x86_64.pkg.tar.zst"
    + " && echo \"" + root.appSha256 + "  $f\" | sha256sum -c"
    + " && sudo pacman -U \"$f\""

  readonly property string glyph: "󰏘"
  readonly property string label: root.generating > 0
    ? root.glyph + " " + (root.total - root.generating) + "/" + root.total
    : root.glyph

  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  function parse(text) {
    var status = null
    try { status = JSON.parse(text) } catch (e) { status = null }
    if (!status || !status.pid) { clear(); return }
    // A file left by a crash names a process that is gone.
    aliveCheck.pending = status
    aliveCheck.command = ["test", "-d", "/proc/" + status.pid]
    aliveCheck.running = true
  }

  function clear() {
    root.running = false
    root.generating = 0
    root.total = 0
    root.themeName = ""
    root.batches = []
    root.app = "oma-easel"
  }

  function injectPanel() {
    var target = panelLoader.item
    if (!target) return
    target.bar = root.bar
    target.settings = root.settings
    target.anchorItem = button
    target.hostWidget = root
  }

  // What the bar needs from a widget with a panel.
  readonly property bool opened: panelLoader.item ? panelLoader.item.opened === true : false
  readonly property bool popoutSwitchClosing: panelLoader.item ? panelLoader.item.popoutSwitchClosing === true : false
  function open() { if (panelLoader.item && root.installed) panelLoader.item.open() }
  function close() { if (panelLoader.item) panelLoader.item.close() }
  function closeForPopoutSwitch() { if (panelLoader.item) panelLoader.item.closeForPopoutSwitch() }

  onBarChanged: injectPanel()
  onSettingsChanged: injectPanel()

  function activate() {
    if (!root.installed) {
      Quickshell.execDetached(["omarchy-launch-floating-terminal-with-presentation", root.installCommand])
      return
    }
    root.opened ? root.close() : root.open()
  }

  function openApp() {
    if (!root.installed) return
    if (root.running)
      Quickshell.execDetached(["hyprctl", "dispatch", "hl.dsp.focus({ window = \"class:^oma-easel$\" })"])
    else
      Quickshell.execDetached(["oma-easel"])
  }

  FileView {
    id: statusFile
    path: root.statusPath
    watchChanges: true
    printErrors: false
    onFileChanged: reload()
    onLoaded: root.parse(text())
    onLoadFailed: root.clear()
  }

  Process {
    id: aliveCheck
    property var pending: null
    onExited: function(code) {
      if (code === 0 && pending) {
        root.running = true
        root.generating = pending.generating || 0
        root.total = pending.total || 0
        var batches = pending.batches || []
        root.batches = batches
        root.app = pending.app || "oma-easel"
        root.themeName = batches.length > 0 ? (batches[0].themeName || "") : ""
      } else {
        root.clear()
      }
    }
  }

  // Whether the app is installed decides between open and install.
  Process {
    id: installCheck
    command: ["sh", "-c", "command -v oma-easel"]
    running: true
    onExited: function(code) { root.installed = code === 0 }
  }
  Timer {
    interval: 30000
    repeat: true
    running: !root.installed
    onTriggered: installCheck.running = true
  }

  Loader {
    id: panelLoader
    source: Qt.resolvedUrl("Panel.qml")
    visible: false
    onLoaded: root.injectPanel()
  }

  WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: root.vertical ? root.glyph : root.label
    active: root.generating > 0
    dimmed: !root.installed
    tooltipText: !root.installed
      ? "Oma Easel isn't installed. Click to install the latest release."
      : root.generating > 0
        ? "Oma Easel · generating " + (root.total - root.generating) + " of " + root.total + (root.themeName ? " for " + root.themeName : "")
        : "Oma Easel. Middle-click to " + (root.running ? "switch to the app." : "open the app.")

    onPressed: function(mouseButton) {
      if (mouseButton === Qt.LeftButton) root.activate()
      else if (mouseButton === Qt.MiddleButton) root.openApp()
    }
  }
}

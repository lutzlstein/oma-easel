import QtQuick

// Omarchy 4.0's shell had a ScreenMoveRemap type; later shells removed it
// because Hyprland 0.57 moves layer surfaces with their monitor. The type is
// gone from the shell, so the plugin carries its own copy: Background.qml
// resolves it from this folder on every shell, old and new.
//
// On Hyprland 0.57 and later the wallpaper follows the monitor by itself, so
// the guard only blinks the window once when a layout reshuffles. On Hyprland
// before 0.57 a mapped layer surface stays at its old position, so the guard
// is what keeps the wallpaper from being left behind. The owning window folds
// it into `visible`:
//   visible: <shown> && !guard.remapping
Item {
  id: root

  required property var window
  readonly property var screen: window ? window.screen : null
  property bool remapping: false

  visible: false

  // A layout reshuffle can move the monitor more than once before it lands.
  Timer {
    id: settleTimer
    interval: 200
    onTriggered: root.remapping = true
  }

  // Stay unmapped for a beat, so the compositor doesn't coalesce the unmap
  // and the remap into a no-op.
  Timer {
    interval: 50
    running: root.remapping
    onTriggered: root.remapping = false
  }

  Connections {
    target: root.screen
    function onXChanged() { settleTimer.restart() }
    function onYChanged() { settleTimer.restart() }
  }
}

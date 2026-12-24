# Oma Easel for the Omarchy bar

[![Built for Omarchy | Plugin](https://img.shields.io/badge/Built_for_Omarchy-Plugin-blue)](https://omarchy.org)

A bar widget for [Oma Easel](https://github.com/lutzlstein/oma-easel), the Omarchy app that generates new backgrounds for your themes, and a background renderer that shows each of your screens its own version of a background.

- Click for a panel with:
  - **Open app** (or switch to it) and **Next background**.
  - **Saved sets.** Click one to apply it to your displays, switching theme if it belongs to another.
  - **Theme library.** Pick any installed theme to see its backgrounds, choose one, then Apply. Looking changes nothing; Apply switches to the theme if needed. A dot marks what the desktop shows.
  - **Generating.** Each running batch with its theme, count and time.
- Arrow keys and Enter work in the panel; Escape closes it.
- Middle-click to go straight to the app.
- While images generate, the widget shows progress (`󰏘 1/3`), and the tooltip names the theme.
- If Oma Easel isn't installed, the widget is dimmed and clicking it opens a terminal that downloads one pinned release, checks its SHA-256, and installs it with `sudo pacman -U`.

## Per-screen backgrounds

Oma Easel can make versions of a background for your other screen shapes, say a 9:16 version for a rotated monitor beside a 21:9 ultrawide. A version has the background's name, in a folder named for the shape:

```
~/.config/omarchy/backgrounds/<theme>/7-add-boat.webp
~/.config/omarchy/backgrounds/<theme>/9x16/7-add-boat.webp
```

Omarchy's own renderer shows one image on every screen. While this plugin is enabled, its renderer takes Omarchy's place: each screen shows the version closest to its shape, or the background itself when that fits better. With no versions, it behaves exactly like Omarchy's. Theme switches, `omarchy theme bg set`, and the background cycle work as before; the cycle reads only the top folder, so versions never show up in it on their own.

The renderer is Omarchy's `omarchy.background` with these changes, and it keeps the same `background` IPC target. It adds four calls:

| Call | Does |
|---|---|
| `omarchy-shell background rescanVersions` | Looks for new versions, after one is saved |
| `omarchy-shell background setScreen <screen> <path>` | Shows an image on one screen only, for previews |
| `omarchy-shell background clearScreens` | Ends those previews |
| `omarchy-shell background shown` | Prints what each screen shows, as `name<TAB>path` lines |

Removing or disabling the plugin gives the background back to Omarchy's renderer. The renderer and the widget come as one plugin, so turning one off turns off both.

## Install

Install the [app](../README.md#install), then run these commands from the repository root for a fresh plugin install. The copy step stops if the plugin directory already exists.

```sh
dest="$HOME/.config/omarchy/plugins/io.github.lutzlstein.oma-easel"
./plugin/tests/run &&
  mkdir -p "$(dirname "$dest")" &&
  mkdir "$dest" &&
  cp -R plugin/. "$dest/" &&
  omarchy plugin enable io.github.lutzlstein.oma-easel
```

This installs a snapshot. To update a manual installation, copy the updated files into the same directory.

For a Git-managed installation, the standalone repository remains an option. Omarchy expects the manifest at the repository root, so this command installs the version published there.

```sh
omarchy plugin add https://github.com/lutzlstein/oma-easel-plugin --enable
```

## What it reads and runs

The widget:

- Reads `$XDG_RUNTIME_DIR/oma-easel/status.json`, which the app writes while it's open: the app's pid, the theme, what is generating, and the path of the running app. The panel shows the pictures `oma-easel library` lists.
- Runs `oma-easel`, `oma-easel library` (when the panel opens or you pick a theme), `oma-easel apply` and `omarchy-theme-bg-next` (when you click them), `hyprctl dispatch` (to focus the app's window), `test -d /proc/<pid>` (to ignore a status file left by a crash), `command -v oma-easel`, and, only when you click it while the app is missing, `omarchy-launch-floating-terminal-with-presentation` with this command, where `<version>` and `<sha256>` are `appVersion` and `appSha256` in `BarWidget.qml`:

  ```sh
  f="$(mktemp -d)/oma-easel-x86_64.pkg.tar.zst" && curl -fL -o "$f" https://github.com/lutzlstein/oma-easel/releases/download/v<version>/oma-easel-x86_64.pkg.tar.zst && echo "<sha256>  $f" | sha256sum -c && sudo pacman -U "$f"
  ```

  It installs that one release only, and stops before `pacman` if the file doesn't match the checksum. Each app release updates both values.

The renderer:

- Reads the current background and theme from `~/.local/state/omarchy/current/`, and lists the shape folders in `~/.config/omarchy/backgrounds/<theme>/` and the theme's own `backgrounds/`.
- Runs `readlink`, `find`, and `magick identify -ping` (to read image sizes), as Omarchy's renderer does.

Neither has network access, credentials, or privileged commands of its own. Installing the app asks for your password through the package manager, in a terminal you can read.

## Remove

```sh
omarchy plugin remove io.github.lutzlstein.oma-easel
```

The app stays installed; remove it with `sudo pacman -R oma-easel` if you want.

## License

MIT. `Background.qml` is based on Omarchy's background renderer, also MIT; its notice is in [LICENSE-omarchy](LICENSE-omarchy).

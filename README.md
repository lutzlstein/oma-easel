# <picture><source media="(prefers-color-scheme: light)" srcset="docs/logo-light.svg"><img src="docs/logo.svg" alt="" height="48" align="top"></picture> Oma Easel

Generates new background images for an installed [Omarchy](https://omarchy.org) theme, in the style of its existing backgrounds and colors, sized for your screens.

New backgrounds go into `~/.config/omarchy/backgrounds/<theme>/`, where Omarchy picks them up for that theme's background cycle. Themes themselves are never modified.

![The Oma Easel dashboard in the Jade Horse theme, showing a 21:9 ultrawide and a rotated 9:16 monitor side by side, the Create panel on the left, and the background library below](docs/dashboard-2026-12.webp)

Make candidates for any of your screens, keep the ones you like, and choose what every monitor shows. A 9:16 monitor gets its own composition of a scene, not a crop of the ultrawide one.

> Early days.

## Example

Omarchy's built-in [Kanagawa theme](https://github.com/omacom/omarchy/tree/quattro/themes/kanagawa) ships Hokusai's Great Wave as [its background](https://github.com/omacom/omarchy/blob/quattro/themes/kanagawa/backgrounds/1-kanagawa.jpg). With that as the only style reference and the scene *"a quiet mountain lake at dusk with a lone wooden boat and pine trees"*, Oma Easel (through Codex) made a new background in the same woodblock-print style and the theme's colors, sized for a 3440x1440 ultrawide:

![A woodblock-print mountain lake at dusk with a wooden boat and pine trees, made for the Kanagawa theme](docs/example-kanagawa.webp)

Kept, it lands in `~/.config/omarchy/backgrounds/kanagawa/` and joins Kanagawa's background cycle; the theme itself is untouched.

## Gallery

Backgrounds made with Oma Easel for my Maine themes ([Autumn Sunrise](https://github.com/lutzlstein/omarchy-maine-autumn-theme), [Autumn Dark](https://github.com/lutzlstein/omarchy-maine-autumn-dark-theme), [Autumn Sunset](https://github.com/lutzlstein/omarchy-maine-autumn-sunset-theme), [Summer Dark](https://github.com/lutzlstein/omarchy-maine-summer-dark-theme)). Each one started from a background already in its theme, shown on the left, with the prompt in the middle; all were made through Codex's image tool. Click an image for the full-size file in its theme repo.

<table>
<tr><th>Started from</th><th>Prompt</th><th>Made with Oma Easel</th></tr>
<tr>
<td width="40%"><a href="https://github.com/lutzlstein/omarchy-maine-autumn-theme/blob/main/backgrounds/1-misty-autumn-river-sunrise.webp"><img src="docs/gallery/sunrise-original.webp" alt="1-misty-autumn-river-sunrise.webp"></a></td>
<td width="20%" align="center">“restyle this image with broad painterly strokes”</td>
<td width="40%"><a href="https://github.com/lutzlstein/omarchy-maine-autumn-theme/blob/main/backgrounds/2-restyle-this-image-broad-painterly.webp"><img src="docs/gallery/sunrise-painterly.webp" alt="2-restyle-this-image-broad-painterly.webp"></a></td>
</tr>
<tr>
<td width="40%"><a href="https://github.com/lutzlstein/omarchy-maine-autumn-theme/blob/main/backgrounds/2-restyle-this-image-broad-painterly.webp"><img src="docs/gallery/sunrise-painterly.webp" alt="2-restyle-this-image-broad-painterly.webp"></a></td>
<td width="20%" align="center">“create an abstract piece that follows the composition and colors of the reference”</td>
<td width="40%"><a href="https://github.com/lutzlstein/omarchy-maine-autumn-theme/blob/main/backgrounds/3-create-abstract-piece-that-follows.webp"><img src="docs/gallery/sunrise-abstract.webp" alt="3-create-abstract-piece-that-follows.webp"></a></td>
</tr>
<tr>
<td width="40%"><a href="https://github.com/lutzlstein/omarchy-maine-summer-dark-theme/blob/main/backgrounds/1-moonlit-lake-loon.webp"><img src="docs/gallery/summer-original.webp" alt="1-moonlit-lake-loon.webp"></a></td>
<td width="20%" align="center">“bauhaus”</td>
<td width="40%"><a href="https://github.com/lutzlstein/omarchy-maine-summer-dark-theme/blob/main/backgrounds/4-bauhaus.webp"><img src="docs/gallery/summer-bauhaus.webp" alt="4-bauhaus.webp"></a></td>
</tr>
<tr>
<td width="40%"><a href="https://github.com/lutzlstein/omarchy-maine-autumn-sunset-theme/blob/main/backgrounds/3-maine-coastal-islands.webp"><img src="docs/gallery/sunset-islands.webp" alt="3-maine-coastal-islands.webp"></a></td>
<td width="20%" align="center">“interior forest trail through a small stream”</td>
<td width="40%"><a href="https://github.com/lutzlstein/omarchy-maine-autumn-sunset-theme/blob/main/backgrounds/4-interior-forest-trail-through-small.webp"><img src="docs/gallery/sunset-trail.webp" alt="4-interior-forest-trail-through-small.webp"></a></td>
</tr>
<tr>
<td width="40%"><a href="https://github.com/lutzlstein/omarchy-maine-autumn-dark-theme/blob/main/backgrounds/6-same-scene-from-perspetive-forest.webp"><img src="docs/gallery/dark-forest.webp" alt="6-same-scene-from-perspetive-forest.webp"></a></td>
<td width="20%" align="center">“8 bit”</td>
<td width="40%"><a href="https://github.com/lutzlstein/omarchy-maine-autumn-dark-theme/blob/main/backgrounds/7-8-bit.webp"><img src="docs/gallery/dark-8bit.webp" alt="7-8-bit.webp"></a></td>
</tr>
</table>

### One scene, two screens

For a 21:9 ultrawide beside a rotated 9:16 monitor, the companion feature painted Autumn Dark's “bauhaus” background again for the portrait screen: the same forms and light, recomposed rather than cropped. With the [plugin's renderer](plugin/README.md), each monitor shows its own.

<table>
<tr>
<td width="76%"><a href="https://github.com/lutzlstein/omarchy-maine-autumn-dark-theme/blob/main/backgrounds/5-bauhaus.webp"><img src="docs/gallery/dark-bauhaus.webp" alt="5-bauhaus.webp, 21:9"></a><br>21:9 · <code>5-bauhaus.webp</code></td>
<td width="24%"><a href="https://github.com/lutzlstein/omarchy-maine-autumn-dark-theme/blob/main/backgrounds/9x16/5-bauhaus.webp"><img src="docs/gallery/dark-bauhaus-9x16.webp" alt="9x16/5-bauhaus.webp, 9:16"></a><br>9:16 · <code>9x16/5-bauhaus.webp</code></td>
</tr>
</table>

The images are MIT licensed with their themes.

## How it works

1. Load a theme: its `colors.toml` and every background it has.
2. Pick existing backgrounds as style references and describe a scene.
3. Oma Easel builds the full prompt (references, theme palette, your screens' shape) and generates 1–4 candidates in parallel (up to 6 from the command line).
4. Stage the ones you like on your displays, preview them on the desktop, and Apply or Save set. Artwork that isn't one of the theme's backgrounds yet becomes a lossless master in `~/.local/share/oma-easel/<theme>/` with a JSON sidecar describing how it was made, and an export (Lanczos-scaled, WebP quality 85 by default) in the theme's user backgrounds.

Every candidate is kept for good in the artwork library, `~/.local/share/oma-easel/artwork/<theme>/<batch>/`, beside a `batch.json` that records the prompt, references, lineage and the theme's palette at the time. Batches from older versions are moved there from `~/.cache/oma-easel` on first launch. Generated and imported artwork can be moved to the trash from the window, and backgrounds Oma Easel added to a theme after a confirmation; the backgrounds a theme ships with are locked.

## Backends

- **Codex** (default): runs `codex exec` with Codex's built-in image tool on your ChatGPT login. No API key needed.
- **OpenAI API** (`gpt-image-2` by default) with your API key: native 3440x1440 output.
- **Gemini API** (`gemini-nano-banana-2.1` by default; change the model ID in Settings) with your API key.
- **Manual** (fallback): when no generator is available, easel prints the same prompt a backend would send, lists the reference images to attach, and gives short steps for any image platform you can use (ChatGPT, Gemini, Copilot…). Bring the result back with `oma-easel import`, then keep it like any other candidate.

`oma-easel backends` shows what this machine has. In the window, **Settings** (Ctrl+,) switches between them and saves API keys to the desktop keyring through `secret-tool` (an `OPENAI_API_KEY` or `GEMINI_API_KEY` environment variable wins). Settings also holds the export format (WebP, JPEG, PNG), quality, and an optional folder that gets a copy of every exported background, such as a theme repo's `backgrounds/`.

## Window

`oma-easel` (or `oma-easel open [theme]`) opens the dashboard: your displays as they are arranged, a library of every theme background and every image Oma Easel made or imported, and a panel to Create, Remix or make a Companion for one display. The theme picker chooses the creative theme; it does not change the desktop until you Apply.

The **Background Library** (Ctrl+B to show or hide it) has tabs for the Theme, Stars, saved Sets, All themes, Generated and Imports. On the Theme tab, the theme's own backgrounds are under Original, the ones added to it under Saved, and everything else under Drafts by age; drafts that aren't in use are faded as suggestions to clear out.

Generate with Ctrl+Enter. Results appear as they finish, earlier batches keep running, and the queue (Ctrl+J) shows what's running for which theme. The Compare tab (Alt+C) shows the latest batch, with a wipe and zoom between its results. Pick one and stage it on a display (Alt+Enter, or drag it onto the display). **Preview** (Ctrl+P) shows the staged set on the real desktop with a Previewing bar until you Revert (Ctrl+R) or Apply; closing the window or a system theme change also ends it, and a preview cut short by a crash is undone at the next launch. **Apply** exports library artwork into the theme and switches to that theme if needed. **Save set** adds the set to the theme's backgrounds so its cycle shows it. They are numbered 1, 2 and 3 as a suggested order, but each works on its own: a finished companion set is only staged, and nothing is saved as a set until you say so. Apply offers to save an unsaved set first, or applies it without saving.

Press F1 for every shortcut, or Ctrl+K for the command palette. With reduced motion turned on (GNOME's animations switch, or `OMA_EASEL_REDUCE_MOTION=1`), progress glyphs stand still.

## Commands

```
oma-easel themes                         List installed themes (* marks the current one)
oma-easel theme [theme]                  Show a theme's colors and backgrounds
oma-easel screens                        Show monitors, saved screens, and the shapes backgrounds are made for
oma-easel screens add <name> <W>x<H>     Save a screen this computer can't see
oma-easel screens remove <name>          Forget a saved screen
oma-easel backends                       Show which ways of making images are available
oma-easel generate [theme] --prompt "…" [--ref …] [-n 3] [--shape 9x16] [--backend codex|openai|gemini]
oma-easel generate [theme] --companion-of <background> --shape 9x16 [-n 3]
                                     Paint a background's scene again for another screen shape
oma-easel prompt [theme] --prompt "…" [--ref …]
                                     Print a prompt to paste into another image platform
oma-easel import <file>… [--theme …] [--prompt "…"] [--source "…"]
                                     Add images made elsewhere as candidates
oma-easel keep <candidate> [--name "…"] [--version-of <background>]
oma-easel library [theme]                List a theme's backgrounds and the saved sets, as the bar panel shows them
oma-easel apply <background> [--theme …]
                                     Make one of a theme's backgrounds the desktop background
oma-easel apply --set <name> [--theme …]
                                     Apply a saved set to the connected displays
oma-easel remove <background> [--theme …]
                                     Move a background Oma Easel added to the trash
```

Every command takes `--json` and exits 0 on success or 1 with the reason on stderr. `--ref` and `--companion-of` accept a file path, a background file name (the extension can be left out), or its number in `oma-easel theme`. `keep` pairs a candidate from a `--companion-of` batch with that background on its own, so `--version-of` is only needed for other candidates.

```sh
oma-easel generate kanagawa --prompt "a quiet mountain lake at dusk with a lone boat" --ref 1 -n 3
oma-easel keep ~/.local/share/oma-easel/artwork/kanagawa/<batch>/candidate-2.png
```

## Screens

Oma Easel reads `hyprctl monitors` and groups your monitors by shape: monitors within 15% of each other's aspect share one, so 16:9 and 16:10 screens are made for together while a 21:9 ultrawide and a rotated 9:16 monitor each get their own. Each shape is sized to fill its monitors without upscaling.

In the window, **Output** picks the display to generate for, and its candidates are composed for that display's shape rather than cropped from another. From the command line, `--shape` picks the shape.

The largest monitor's shape is the main one: its candidates are kept as backgrounds. A candidate for another shape is kept as a *version* of a background, under the same name in a folder named for the shape:

```
~/.config/omarchy/backgrounds/<theme>/7-add-boat.webp
~/.config/omarchy/backgrounds/<theme>/9x16/7-add-boat.webp
```

### Saved screens

Oma Easel can only ask Hyprland about the monitors plugged into this computer. To make versions for screens it can't see, such as another computer's monitors or a phone's panel, save them with their size as they show it, a rotated monitor already turned:

```sh
oma-easel screens add phone 1224x2992
oma-easel screens add desk-portrait 1440x2560
oma-easel generate --companion-of 7-add-boat --shape 9x21
```

A saved screen joins a connected monitor's shape when it is close enough, which can raise that shape's export size, and otherwise gets its own. It never makes the main shape while a monitor is connected, and it is never previewed or applied to: its versions are saved beside the background, ready to copy to the computer or phone that shows them. The list is kept in `~/.config/oma-easel/settings.json`.

Oma Easel pairs a version with the background its companion batch was made from, or with the one main image kept from the same batch. Otherwise it asks which background it belongs to. Keeping a newer version replaces the old one, and removing a background takes its versions with it.

In the window, each display keeps its own staged image, so a 21:9 background and its 9:16 companion go to their own monitors with one Preview or Apply.

**Companion** (Ctrl+3, or Companion under a staged display) starts from one image and paints it again for the display chosen under Output: the same scene recomposed, an extended scene, another view, or a complementary piece. That gives a matched pair, where two separate batches from one prompt would drift apart. Any background can have a companion, stock backgrounds included, and versions are always saved in your user backgrounds, never in the theme's own folder.

Omarchy's background cycle reads only the top folder, so versions never appear in it as backgrounds of their own.

Omarchy's own background renderer shows one image on every screen. Oma Easel comes with a renderer, part of the [Oma Easel plugin](plugin/README.md), that takes its place and shows each screen the version closest to its shape; the app installs, updates and enables it when it starts. [`contrib/`](contrib/README.md) has the same change as a patch to Omarchy's renderer. With it, previews and Apply show each monitor its own image. If the renderer can't start, the window says so, and every screen shows the same image.

## Install

```sh
curl -LO https://github.com/lutzlstein/oma-easel/releases/latest/download/oma-easel-x86_64.pkg.tar.zst
sudo pacman -U oma-easel-x86_64.pkg.tar.zst
```

That installs the latest release and pulls its dependencies from the Arch repos. Download the file first: given a URL, pacman also asks for a signature file, which the release doesn't have, and fails with a 404. Run the same two lines to update. An AUR package is planned.

To build from a clone instead, install what the build needs, then run `bin/install`, which builds the app, packages it with `makepkg`, and installs the package (it asks for your password). Run it again after a `git pull` to update.

```sh
sudo pacman -S --needed base-devel git qt6-base qt6-declarative
git clone https://github.com/lutzlstein/oma-easel.git
cd oma-easel
bin/install
```

To generate, either sign in to Codex once with `codex login` (it uses your ChatGPT plan, no API key needed), or add an OpenAI or Gemini API key in **Settings** (Ctrl+,). See [Backends](#backends).

The app installs the [Oma Easel plugin](plugin/README.md) into the Omarchy shell when it starts and keeps it current and enabled: a bar widget that opens Oma Easel and shows what's generating, and the background renderer that shows each monitor its own image. Its [installation instructions](plugin/README.md#install) cover installing it by hand.

While it's open, the app writes `$XDG_RUNTIME_DIR/oma-easel/status.json` (its pid, the theme, and how many images are generating) for the widget to read.

## Build

```sh
bin/build      # build/oma-easel
bin/test       # Qt Test, offscreen
plugin/tests/run  # plugin manifest and demo checks
bin/install    # build the package locally and install it (asks for your password)
```

Needs `qt6-base`, `qt6-declarative`, `qt6-wayland`, `imagemagick`, `libsecret`, `xdg-desktop-portal` and Hyprland, and optionally `codex`.

## Support

By [lutzlstein](https://github.com/lutzlstein/oma-easel). If it's useful, [support it on Ko-fi](https://ko-fi.com/lutzlstein).

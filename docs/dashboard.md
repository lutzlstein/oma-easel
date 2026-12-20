# Oma Easel dashboard

**Workspace stage in progress.** The dashboard (`src/Dashboard.qml`) is Oma Easel's window: `oma-easel` opens it with real generation, the artwork library, preview and Apply. `bin/prototype` still runs the same file alone with Python 3.11+, Qt 6 Quick Controls and the Qt QML runtime (`qml6` on Omarchy); there it uses local samples and changes nothing.

## Review the layout

1. Look at the opening desktop. The launcher reads installed palettes, local backgrounds and Hyprland geometry. Without monitor data it shows an ultrawide and a portrait display. Matching shape folders provide the initial artwork where possible.
2. In Create, try **Surprise me**, pick four images and press **Ctrl+Enter**. In **Compare**, which shows the latest batch, wipe between two results, then **Stage** one. Does the transition back to the desktop make the target clear?
3. Choose **Companion**, check the source and target, and pick a relationship. Generate sample candidates or select an existing library image and stage it. Check that both displays still make sense together.
4. Save a set. Apply it, change one image and reset. Reopen the set from Sets. Expand the library and try the same task with a narrow window.
5. Change creative themes without changing the desktop. Decide whether the palette, references and generation action have enough visual prominence.

In `bin/prototype`, generation rotates through existing files and prefers a matching shape file for recomposition. Import reads an image in place. Settings simulates plugin availability. Apply, queue, favorites and sets are session-local. The prototype never invokes a provider, installs a plugin or changes wallpaper. In the app, theme influence and quality still illustrate intent only, and favorites are session-local until the library moves to SQLite.

## Product decisions

The starting point is creation in the context of an Omarchy theme. The outcome is a coordinated desktop. The active theme supplies the initial palette. Selecting a different creative theme updates suggestions, filtering and generation instructions independently of the system theme.

- **Canvas** shows the physical display arrangement, a single image, comparisons or results. Each physical display has an independent assignment, even at identical resolutions. Drag, click and keyboard actions should lead to the same staging operation. Preview temporarily on the desktop, revert or apply explicitly.
- **Right panel** keeps Create, Remix and Companion within reach. Preserve drafts when switching modes or opening details. Keep the scene prominent and pin Generate below the scroll area. Show provider, quality, count and target before submission. Expose advanced instructions, custom dimensions and prompt inspection on demand.
- **Library** indexes installed originals in place and protects them from deletion. Show generated and imported artwork, favorites and sets. Move from a variable-width filmstrip to a resizable gallery with search, filters, bulk actions and trash. Preserve image proportions.
- **Shell** uses the Bitcount wordmark, monospace controls, square corners, underlined active tabs, thin outlined actions, theme colors, subtle separators and a neutral canvas. At intermediate widths reduce the filmstrip to one row. At compact widths switch between Canvas, Studio and Library while retaining state. Keep shortcuts safe during text entry, provide a command palette and honor reduced motion.

## Creative flow and records

An **artwork** has a permanent original, provenance and creative history. A **generation** records the prompt, theme snapshot, model, settings, parent, references and sibling candidates. Save all successful candidates regardless of application. **Reuse settings** restores the inputs. A **recipe** saves reusable direction independently of outputs. A **reference** can guide style, palette, composition or subject. Prompt enhancement is deferred.

Generate for one display, all displays or a custom size. For all displays, select the primary candidate before generating companions by default. Offer automatic continuation with the full job count visible. Compare shows only the latest batch, with synchronized zoom and a divider; library images open in Image. Allow manual pairing across themes. A **companion** can recompose a scene, extend it, explore another view or complement it. Extension expresses intent without a guarantee of seamless edges.

A **set** names a mapping of displays to artwork. Staging edits a working copy. Apply records a new baseline. Restore the last applied set on system theme changes. Detect plugin readiness and offer setup when independent assignment requires it. Keep creation and browsing available without the renderer.

Queue work with bounded concurrency, progress, cancellation, retry and reliable cost estimates when available. Closing the window can leave active jobs running with bar progress or notifications. Explicit Quit warns about unfinished work.

## Delivery boundary

1. **Prototype** — review the native layout, local samples and in-memory transitions here. The current grid uses fixed cells. Comparison supports side by side, a draggable wipe and shared zoom. Targets are individual displays. The inspector and queue demonstrate only basic states.
2. **Workspace** — connect the existing generators, permanent library and preview lifecycle. Add migration from cache, import, full filtering and output controls.
3. **Model integration** — rework the UI/UX for model picking and provider setup.
4. **Composition** — integrate renderer support for physical display identities, setup, live preview, durable sets and coordinated generation.
5. **Creative tools** — implement recipes, reference roles, history reuse and durable queue management.
6. **Refinement** — finish responsive gallery behavior, comparison tools and a full accessibility and recovery pass.

Review Phase 01 before moving any of this behavior into production. Real Apply and theme-tied sets are implemented.

### Stage decisions (2026-12-19)

**Every stage** — new actions are reachable by keyboard and listed in F1 and the command palette, focus is visible, reduced motion is honored, the compact layout keeps state, and `bin/test` and `plugin/tests/run` pass.

**Workspace**
- The dashboard replaces `Main.qml` and becomes the default window. Build on the existing `oma-easel dashboard` path and `DesktopBridge`, then delete the old window.
- Every candidate is permanent under `~/.local/share/oma-easel/artwork/`, one JSON record per generation (today's `batch.json` plus lineage, references and theme snapshot). Existing cache batches migrate once on first launch. Export into theme backgrounds happens only on Apply or Save set. JSON stays the source of truth until the Rust stage moves the index to SQLite.
- Cleanup is manual trash for now. A later panel adds batch cleanup and a scheduled move to trash (default two weeks, adjustable).
- Theme originals are indexed in place, read-only and undeletable. Imports are copied into the library with their source path and date.
- Preview is explicit. It ends on Revert, Apply, system theme change or window close, and everything but Apply restores the last applied set. No timer; a Previewing bar marks the state. After a crash, launch restores the last applied set first.
- Export format, quality and extra-folder copy are global defaults in Settings. The right panel shows only per-generation choices. Revisit when motion is supported.

**Model integration**
- One flat model picker grouped by provider. All providers can be connected at once. Unconfigured providers appear greyed with **Set up**, which opens setup inline and returns to the draft. Manual is always last. The last choice is remembered per creative theme.
- Models come from a curated list shipped with the app, each with a capability record (sizes, max references, edit support, price). Each provider's setup accepts a custom model ID with conservative defaults. **Open:** choose the curated models after research beyond OpenAI and Gemini (include OpenRouter).
- Local models connect to a server the user runs; nothing is bundled or downloaded. ComfyUI first, auto-detected on its default port, with a custom URL option. Local jobs show no price and run one at a time.
- Setup leads with browser sign-in where it is officially supported (OpenRouter PKCE, Codex) and always offers pasting an API key (the only route for Gemini). Keys stay in the keyring. For OpenAI the API key is the supported route. OpenAI's official Sign in with ChatGPT does not cover image generation; a ChatGPT plan reaches it only through Codex's private backend, which has no size control and may break. Keep ChatGPT sign-in as an option labelled experimental.

**Composition**
- Sets identify displays by make, model and serial, with connector name and geometry as hints. Matching falls back to connector name, then closest aspect. Missing displays show as dimmed ghosts and the set still applies elsewhere. Uncovered displays get the theme default and are flagged unassigned.
- Generating for all displays: the primary (largest or selected display) gets the chosen count. After a primary is picked, each other display gets 2 candidates by default, Recompose when shapes differ and Extend when they match side by side, adjustable per display. An Automatic toggle picks the first successful primary and queues companions, with the total job count and cost shown on Generate. Companions use the primary as a reference and stay linked to it; swapping the primary offers to regenerate them.

**Creative tools**
- No daemon. Closing the window hides it and the process exits when the queue drains. Progress goes to the plugin `status.json` and notifications. Single instance: relaunch reopens the window. Explicit Quit warns with Cancel jobs and quit or Keep running. The queue persists, and unfinished jobs return paused after a crash, never resumed automatically.
- Enhance is dropped for now. Theme and shape injection stays deterministic and visible through **Inspect prompt**.
- Reference roles become explicit prompt text per image. Palette references are reduced to extracted hex colors instead of being sent. The reference count follows the model's capability record, with extras greyed out. A companion's primary is a reference with an implicit Recompose or Extend role.
- Recipes are theme-free: scene, references with roles, companion intent, count and an optional model. They live in the library, save from the panel or any generation, and loading one fills the draft without generating.
- Queue: per-provider concurrency (cloud 2, Codex and local 1), global cap 4, adjustable in Settings. One automatic retry with backoff for rate limits, timeouts and 5xx only. Failures stay with a plain reason and Retry; auth failures link to setup. Cancel aborts where possible and records billed jobs. Jobs group by batch.

**Refinement** keeps only work that needs everything in place: the resizable gallery with bulk actions, comparison polish at all widths, a screen reader pass, and recovery testing (crash mid-preview, mid-queue, display unplugged during Apply).

Click the terminal beside the Bitcount wordmark to switch between the full-color glyph (default) and a theme-colored one. On light themes the full-color glyph uses darker browns and deeper screen colors. The launcher icon (`pkgbuild/oma-easel.svg`) is the same glyph on a dark tile; `bin/logo` redraws it and the README logos from the `rows` and hues in `src/Dashboard.qml`.

Press F1 for shortcuts. Ctrl+1/2/3 switches modes, Ctrl+L focuses the scene and Ctrl+Enter queues samples. Use Alt+Left/Right to browse, Alt+D to target the next display and Alt+Enter to stage. Alt+F toggles a favorite and Alt+R toggles a reference.

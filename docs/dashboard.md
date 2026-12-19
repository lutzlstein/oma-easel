# Oma Easel dashboard

**Phase 01 · layout and full-color logo approved.** Run `bin/prototype` from the checkout with Python 3.11+, Qt 6 Quick Controls and the Qt QML runtime (`qml6` on Omarchy). The production app and plugin are unchanged by this entry point.

## Review the layout

1. Look at the opening desktop. The launcher reads installed palettes, local backgrounds and Hyprland geometry. Without monitor data it shows an ultrawide and a portrait display. Matching shape folders provide the initial artwork where possible.
2. In Create, try **Surprise me**, pick four images and press **Ctrl+Enter**. Select a result, compare it with the previous selection, then **Stage** it. Does the transition back to the desktop make the target clear?
3. Choose **Companion**, check the source and target, and pick a relationship. Generate sample candidates or select an existing library image and stage it. Check that both displays still make sense together.
4. Save a set. Apply it, change one image and reset. Reopen the set from Sets. Expand the library and try the same task with a narrow window.
5. Change creative themes without changing the desktop. Decide whether the palette, references and generation action have enough visual prominence.

Generation rotates through existing files and prefers a matching shape file for recomposition. Import reads an image in place. Settings simulates plugin availability. The scene, references and quality controls illustrate intent only. Apply, queue, favorites and sets are session-local. Closing the window discards all edits. The demo never invokes a provider, installs a plugin or changes wallpaper.

## Product decisions

The starting point is creation in the context of an Omarchy theme. The outcome is a coordinated desktop. The active theme supplies the initial palette. Selecting a different creative theme updates suggestions, filtering and generation instructions independently of the system theme.

- **Canvas** shows the physical display arrangement, a single image, comparisons or results. Each physical display has an independent assignment, even at identical resolutions. Drag, click and keyboard actions should lead to the same staging operation. Preview temporarily on the desktop, revert or apply explicitly.
- **Right panel** keeps Create, Remix and Companion within reach. Preserve drafts when switching modes or opening details. Keep the scene prominent and pin Generate below the scroll area. Show provider, quality, count and target before submission. Expose advanced instructions, custom dimensions and prompt inspection on demand.
- **Library** indexes installed originals in place and protects them from deletion. Show generated and imported artwork, favorites and sets. Move from a variable-width filmstrip to a resizable gallery with search, filters, bulk actions and trash. Preserve image proportions.
- **Shell** uses the Bitcount wordmark, monospace controls, square corners, underlined active tabs, thin outlined actions, theme colors, subtle separators and a neutral canvas. At intermediate widths reduce the filmstrip to one row. At compact widths switch between Canvas, Studio and Library while retaining state. Keep shortcuts safe during text entry, provide a command palette and honor reduced motion.

## Creative flow and records

An **artwork** has a permanent original, provenance and creative history. A **generation** records the prompt, theme snapshot, model, settings, parent, references and sibling candidates. Save all successful candidates regardless of application. **Reuse settings** restores the inputs. A **recipe** saves reusable direction independently of outputs. A **reference** can guide style, palette, composition or subject. Prompt enhancement is optional and reversible.

Generate for one display, all displays or a custom size. For all displays, select the primary candidate before generating companions by default. Offer automatic continuation with the full job count visible. Compare candidates with synchronized zoom and a divider. Allow manual pairing across themes. A **companion** can recompose a scene, extend it, explore another view or complement it. Extension expresses intent without a guarantee of seamless edges.

A **set** names a mapping of displays to artwork. Staging edits a working copy. Apply records a new baseline. Restore the last applied set on system theme changes. Detect plugin readiness and offer setup when independent assignment requires it. Keep creation and browsing available without the renderer.

Queue work with bounded concurrency, progress, cancellation, retry and reliable cost estimates when available. Closing the window can leave active jobs running with bar progress or notifications. Explicit Quit warns about unfinished work.

## Delivery boundary

1. **Prototype** — review the native layout, local samples and in-memory transitions here. The current grid uses fixed cells. Comparison supports side by side, a draggable wipe and shared zoom. Targets are individual displays. The inspector and queue demonstrate only basic states.
2. **Workspace** — connect the existing generators, permanent library and preview lifecycle. Add migration from cache, import, full filtering and output controls.
3. **Composition** — integrate renderer support for physical display identities, setup, live preview, durable sets and coordinated generation.
4. **Creative tools** — implement recipes, reference roles, enhancement, history reuse and durable queue management.
5. **Refinement** — finish responsive gallery behavior, comparison tools, keyboard parity, accessibility and motion.

Review Phase 01 before moving any of this behavior into production.

Click the terminal beside the Bitcount wordmark to cycle through the full-color VT100 glyph (default), original logo and theme-colored glyph. The shipping icon remains unchanged.

Press F1 for shortcuts. Ctrl+1/2/3 switches modes, Ctrl+L focuses the scene and Ctrl+Enter queues samples. Use Alt+Left/Right to browse, Alt+D to target the next display and Alt+Enter to stage. Alt+F toggles a favorite and Alt+R toggles a reference.

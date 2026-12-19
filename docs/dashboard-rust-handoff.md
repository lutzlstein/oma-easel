# Oma Easel handoff

**Finish the dashboard redesign first.** The user approved the generation-first workspace and the incremental Rust direction. Resume the native prototype, show it for visual review, then carry the approved design into production. The rewrite and packaging work can wait until the dashboard works end to end.

## Where to resume

The working tree contains an in-progress [QML prototype](../src/DashboardPrototype.qml), its [launcher](../bin/prototype), and the [Omarchy plugin](../plugin/README.md). Preserve ongoing work. Run `bin/prototype` from the repository root. The launcher supplies local data to the QML. Review what's implemented before filling gaps. This handoff makes no claim that the prototype has passed review or testing.

Keep the prototype isolated from the shipping app. Use installed themes, artwork and monitor geometry where available, with sample data for missing states. Simulate generation, saving, applying and plugin setup in memory. No paid requests or desktop changes during review.

## What the user should be able to do

Open Oma Easel on the current desktop, describe an idea, compare candidates, pick a primary image, pair a portrait companion, inspect the whole composition, then apply it and save a named set. Make the next action obvious at each step.

- **Top toolbar** — Bitcount wordmark, creative theme selector, palette, queue and settings. Changing creative themes leaves the system theme alone.
- **Canvas** — Show the actual monitor arrangement initially. Support Desktop, Image and Compare views, candidate grids, synchronized zoom and a comparison divider. Select a display to target it. Keep preview, revert, save set and apply distinct.
- **Right panel** — Create, Remix and Companion. Prioritize the scene prompt, references, theme influence, display target and quantity. Collapse advanced settings. Pin Generate with the job count, provider and Ctrl+Enter. Preserve drafts when inspecting images or switching views.
- **Library below the canvas** — Preserve thumbnail aspect ratios. Expand the filmstrip into a searchable gallery. Include theme art, imports, all candidates, favorites and sets. Support dragging to displays and references, plus click and keyboard alternatives.
- **Tiled windows** — Keep all three regions on wide screens, shrink the filmstrip at medium widths and switch between views on compact screens without losing work. Use native monospace typography, restrained theme accents and a neutral artwork backdrop.

## Review scenarios and production milestones

1. **Prototype review.** Walk through the full loop above, an empty prompt with Surprise me, a manual pairing from the library, cancellation and a compact window. Show screenshots and the launch command. Pause for visual feedback before production integration.
2. **Workspace.** Make the dashboard the default window and remove `Main.qml`. Connect real generation, comparison, library and preview. Keep every successful candidate permanently with its prompt, palette, references, settings, lineage and batch. Index existing artwork in place, protect theme originals, and preserve existing history during migration. Support favorites, trash, bulk actions and reuse settings.
3. **Composition.** Allow independent assignments even for identical monitors. The existing renderer picks by aspect ratio, so this needs a plugin change. Support manual pairing and four generation intents — recompose, extend, alternate view and complementary artwork. Default to choosing the primary before spending on companions. Offer explicit automatic generation. Stage changes until Apply. Restore the last applied set when returning to a system theme.
4. **Creative tools.** Add prompt inspection, per-reference intent, recipes and a persistent queue with bounded concurrency, retry and cancellation. Keep generation running when the window closes, show progress via the plugin or notifications and warn on explicit quit with jobs pending.
5. **Refinement.** Verify keyboard focus, command palette, reduced motion, accessibility, responsive layouts and recovery after interruptions. Keyboard, focus, reduced motion and app and plugin checks (`bin/test`, `plugin/tests/run`) are also part of every earlier stage.

The [stage decisions](dashboard.md#stage-decisions-2026-12-19) in the dashboard doc settle the details of each milestone, including model integration (curated model list, local servers, browser sign-in first). Real Apply and theme-tied sets are implemented.

## Rust migration after the dashboard

Keep Qt/QML for the app and Quickshell QML for the plugin. Introduce a Rust core behind CXX-Qt incrementally. Validate a small bridge with asynchronous updates and an Arch package build before expanding it. Keep the existing C++ implementation available until each replacement reaches parity.

Start with artwork, recipes, companion intent, display assignments and staged versus applied sets. Then move indexing and history to SQLite, followed by Tokio queue processing and Codex, OpenAI and Gemini providers. Preserve existing image paths, credentials, CLI behavior and plugin status reporting. Test migration on copies and provide rollback before switching real libraries.

Begin in-process. Consider a user service such as `oma-easeld` only if background jobs and independent clients justify IPC, lifecycle and upgrade complexity. Rust crates, processes and installable packages are separate decisions.

## Marketplace and packaging

**Design for a manual marketplace listing with no copy-and-paste install command.** The user accepts manual setup and wants as little friction as possible. Keep plugin source in this repo. Prefer one app installation with optional plugin activation, even if the app eventually ships multiple binaries.

Proposed first-run experience, subject to validating Omarchy's marketplace and package conventions:

1. Give the listing one prominent link to a short setup page with the current release, prerequisites and a clear next action. Keep build instructions separate.
2. Ship matching plugin files with the app if supported. Offer **Enable Omarchy integration** in the app. Detect missing, disabled, active, incompatible and independently installed copies by plugin ID `io.github.lutzlstein.oma-easel`. Respect existing user-managed installations and avoid duplicate registrations.
3. Show what will change, request explicit consent, validate the plugin and verify the renderer responds. Offer a clear recovery action for failures. Keep generation and browsing available without the plugin. For plugin-first users, retain a direct path to installing or opening the app.
4. Keep updates and removal predictable. Preserve user data, restore the stock renderer on disable, and avoid requiring users to manage a daemon separately.

Before splitting packages, verify marketplace discovery, manifest location, update ownership, version compatibility and uninstall behavior. The current Git installer expects a root manifest. A nested `plugin/` directory alone cannot serve as that install URL. If a standalone distribution is necessary, consider generating it from the same source at release time. Keep the existing standalone checkout and installation path intact until a replacement is verified.

Test a clean marketplace-first install, app-first enablement, upgrade from the standalone plugin, disabled plugin, mismatched versions and removal. Count manual steps and eliminate any avoidable terminal work.

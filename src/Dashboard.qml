// Oma Easel's window: the desktop, comparison and library around one
// workspace. Inside the app `desktop` (DesktopBridge) and `studio` (Studio)
// do the real work; bin/prototype runs this file alone with local samples.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes
import QtQuick.Dialogs as Files

ApplicationWindow {
    id: win
    visible: true
    title: live ? "Oma Easel" : "Oma Easel · Dashboard prototype"
    width: 1360
    height: 880
    minimumWidth: 360
    minimumHeight: 480
    readonly property var dataSet: (/*LOCAL_DATA*/ {})
    readonly property var themes: Object.keys(dataSet.themes)
    property int themeIndex: Math.max(0, themes.indexOf(dataSet.start || dataSet.active || ""))
    readonly property string themeName: themes[themeIndex]
    readonly property var colors: dataSet.themes[themeName]
    readonly property color bg: colors.background || "#101416"
    readonly property color ink: colors.foreground || "#e2e4dc"
    readonly property color accent: colors.accent || "#add7bc"
    readonly property color panel: Qt.tint(bg, Qt.alpha(ink, .035))
    readonly property color line: Qt.alpha(ink, .30)
    readonly property color subtle: Qt.tint(bg, Qt.alpha(ink, .82))
    readonly property color highlight: colors.selection_foreground || (Math.abs(accent.hslLightness - bg.hslLightness) > .32 ? accent : ink)
    palette.window: bg
    palette.windowText: ink
    palette.text: ink
    palette.base: bg
    palette.button: panel
    palette.buttonText: ink
    palette.highlight: colors.selection || ink
    palette.highlightedText: colors.selection_foreground || (colors.selection ? ink : bg)
    color: bg
    font.family: "monospace"
    font.pixelSize: 13
    FontLoader {
        id: logo
        source: dataSet.font
    }
    property var imports: []
    property var candidates: []
    property bool wipe: false
    property real zoom: 1
    // Inside the app, `desktop` applies sets for real; bin/prototype runs
    // this file alone, where Apply stays in the window.
    readonly property bool live: typeof desktop !== "undefined"
    readonly property bool making: live && typeof studio !== "undefined"
    property bool integration: live ? desktop.perScreen : true
    readonly property bool previewing: live && desktop.previewing
    readonly property bool still: !!dataSet.reduceMotion
    property var applying: null
    // Images found or made during this session, the theme each belongs to
    // and what it is ("shipped" with the theme, "theme" for one added to it
    // later, "generated" or "imported"). Indices into
    // pics never change, so these only grow.
    property var added: []
    property var addedOrigins: []
    property var addedKinds: []
    property var trashed: []
    function origin(i) {
        return i < dataSet.origins.length ? dataSet.origins[i] : addedOrigins[added.indexOf(pics[i])];
    }
    function kind(i) {
        if (i < dataSet.images.length)
            return dataSet.kinds ? dataSet.kinds[i] : "shipped";
        const a = added.indexOf(pics[i]);
        return a >= 0 ? addedKinds[a] : "imported";
    }
    function urlOf(path) {
        return path.startsWith("file:") ? path : "file://" + encodeURI(path);
    }
    function localPath(url) {
        return url.startsWith("file://") ? decodeURIComponent(url.slice(7)) : url;
    }
    // Adds library images to pics once; returns their indices.
    function include(paths, theme, kinds) {
        let fresh = [], freshOrigins = [], freshKinds = [];
        paths.forEach((p, n) => {
            const url = urlOf(p);
            if (!pics.includes(url) && !fresh.includes(url)) {
                fresh.push(url);
                freshOrigins.push(theme);
                freshKinds.push(kinds[n] || "generated");
            }
        });
        if (fresh.length) {
            addedOrigins = addedOrigins.concat(freshOrigins);
            addedKinds = addedKinds.concat(freshKinds);
            added = added.concat(fresh);
        }
        return paths.map(p => pics.indexOf(urlOf(p)));
    }
    function assignments(items) {
        return screens.map((m, i) => ({
            name: m.name,
            path: pics[items[i]]
        }));
    }
    // A saved set as the dashboard holds it: one image index per screen.
    function toSet(record) {
        const shown = record.displays || {};
        const items = screens.map(m => pics.indexOf(shown[m.name] || record.background));
        return items.includes(-1) ? null : {
            name: record.name,
            theme: record.theme,
            items: items,
            main: record.main ? pics.indexOf(record.main) : -1
        };
    }
    // A renamed file's new URL, by index; indices never change.
    property var moved: ({})
    readonly property var pics: dataSet.images.concat(imports, added).map((u, i) => moved[i] || u)
    // Reference art from anywhere on disk; it joins this session's imports
    // so it can be shown and used, without being copied into the library.
    Files.FileDialog {
        id: referencePicker
        title: "Add reference art"
        fileMode: Files.FileDialog.OpenFiles
        nameFilters: ["Images (*.webp *.jpg *.jpeg *.png *.avif *.bmp)"]
        onAccepted: addReferenceFiles(selectedFiles)
    }
    function addReference(art) {
        if (art >= 0 && !refs.includes(art))
            refs = refs.concat(art);
    }
    function addReferenceFiles(urls) {
        let added = 0;
        for (const u of urls) {
            const url = u.toString();
            if (!/\.(webp|jpe?g|png|avif|bmp)$/i.test(url))
                continue;
            if (!pics.includes(url))
                imports = imports.concat(url);
            addReference(pics.indexOf(url));
            added++;
        }
        if (!added)
            notify("Only images can be references");
    }
    // Whether a point in the window is over the reference drop zone, for
    // drags from the library that end there.
    function overReferences(x, y) {
        if (!referenceZone.visible || !controls.visible || (compact && page !== 1))
            return false;
        const p = referenceZone.mapFromItem(win.contentItem, x, y);
        const inView = controls.mapFromItem(win.contentItem, x, y);
        return p.x >= 0 && p.y >= 0 && p.x <= referenceZone.width && p.y <= referenceZone.height
            && inView.y >= 0 && inView.y <= controls.height;
    }
    Files.FileDialog {
        id: picker
        fileMode: making ? Files.FileDialog.OpenFiles : Files.FileDialog.OpenFile
        nameFilters: ["Images (*.webp *.jpg *.jpeg *.png *.avif)"]
        onAccepted: {
            // In the app, imports are copied into the library and show up
            // as results.
            if (making) {
                studio.importUrls(selectedFiles);
                view = 3;
                expanded = false;
                page = 0;
                return;
            }
            const path = selectedFile.toString();
            if (!pics.includes(path))
                imports = imports.concat(path);
            filter = 0;
            search.clear();
            choose(pics.indexOf(path));
            expanded = false;
            view = 1;
            page = 0;
        }
    }
    readonly property var screens: dataSet.displays.length ? dataSet.displays : [
        {
            name: "Wide",
            x: 0,
            y: 0,
            w: 3440,
            h: 1440
        },
        {
            name: "Portrait",
            x: 3440,
            y: 0,
            w: 1440,
            h: 2560
        }
    ]
    readonly property real leftEdge: Math.min(...screens.map(m => m.x))
    readonly property real topEdge: Math.min(...screens.map(m => m.y))
    readonly property real spanW: Math.max(...screens.map(m => m.x + m.w)) - leftEdge
    readonly property real spanH: Math.max(...screens.map(m => m.y + m.h)) - topEdge
    readonly property bool compact: width < 810
    property int page: 0
    property int view: 0
    property int mode: 0
    property int target: 0
    property int selected: initial[0]
    property int previous: Math.min(1, pics.length - 1)
    // The result the wipe compares the selection with: the last other result
    // chosen in the batch.
    property int partner: -1
    readonly property bool hasBatch: results.length > 0 || jobs.length > 0 || cells.length > 0
    readonly property bool wiping: view === 3 && wipe && results.length > 1
    readonly property int wipeOther: results.includes(partner) && partner !== selected ? partner : results.find(r => r !== selected) ?? selected
    // The library folds down to its header, by hand or while a batch is
    // generating; showing it during generation keeps it until the next one.
    property bool libraryCollapsed: false
    // The library's height when dragged, or -1 for the default.
    property real libraryHeight: -1
    property bool keepLibrary: false
    readonly property bool generatingNow: view === 3 && (making ? cells.some(c => c.state === "pending") : pendingGrid)
    readonly property bool libraryAutoHidden: generatingNow && !keepLibrary && !libraryCollapsed && !expanded && !compact
    readonly property bool libraryHidden: !compact && !expanded && (libraryCollapsed || libraryAutoHidden)
    function toggleLibrary() {
        if (libraryHidden) {
            libraryCollapsed = false;
            keepLibrary = true;
        } else {
            libraryCollapsed = true;
        }
    }
    function showCompare() {
        if (hasBatch)
            view = 3;
        else
            notify("Generate a batch to compare its results");
    }
    readonly property var initial: screens.map(m => {
        let best = 0, diff = Infinity;
        for (let i = 1; i < dataSet.images.length; i++) {
            if (!pics[i].endsWith("/" + pics[0].split("/").pop()) || origin(i) !== origin(0))
                continue;
            const ratio = pics[i].split("/").slice(-2)[0].match(/^(\d+)x(\d+)$/);
            if (!ratio)
                continue;
            const distance = Math.abs(Math.log((ratio[1] / ratio[2]) / (m.w / m.h)));
            if (distance < diff && distance < .1) {
                best = i;
                diff = distance;
            }
        }
        return best;
    })
    property var staged: initial.slice()
    property var applied: initial.slice()
    property var favorites: []
    property var refs: []
    property var sets: live && dataSet.sets ? dataSet.sets.map(toSet).filter(s => s) : []
    property var results: []
    property var jobs: []
    property int serial: 0
    // Launch on the Theme tab.
    property int filter: 1
    property int count: 1
    property bool expanded: false
    property bool inspect: false
    property bool advanced: false
    property int sourceArt: initial[0]
    property var drafts: ["", "", ""]
    property int relationship: 0
    property string message: ""
    // Images whose file went away while the app was open, such as a
    // theme's when the theme is deleted: they leave the library.
    property var missing: []
    function lost(i) {
        if (i >= 0 && !missing.includes(i))
            missing = missing.concat(i);
    }
    property var matching: pics.map((_, i) => i).filter(i => !trashed.includes(i) && !missing.includes(i) && (filter === 0 || (filter === 4 && (candidates.includes(i) || kind(i) === "generated")) || (filter === 5 && (imports.includes(pics[i]) || kind(i) === "imported")) || (filter === 1 && origin(i) === themeName) || (filter === 2 && favorites.includes(i))) && label(i).toLowerCase().includes(search.text.toLowerCase()))
    // Library candidates that went into a theme, by URL: saved in a set,
    // or applied, which saves one first.
    property var chosen: (dataSet.chosen || []).reduce((m, u) => (m[u] = true, m), {})
    // A generated candidate nobody chose: not in a theme's set, and not in
    // play (the batch on screen, staged, on the desktop or a reference).
    // Orphans bloat the library, so they sit in a row of their own that
    // suggests deleting them.
    // A library candidate (generated or imported) nobody saved to a theme.
    function draft(i) {
        return (kind(i) === "generated" || kind(i) === "imported") && !chosen[pics[i]];
    }
    function orphaned(i) {
        return draft(i) && !results.includes(i) && !staged.includes(i) && !applied.includes(i) && !refs.includes(i);
    }
    // When this session and the last one started, to say how old what
    // Oma Easel made is.
    readonly property date sessionStart: new Date()
    readonly property var lastLaunch: dataSet.previousLaunch ? new Date(dataSet.previousLaunch) : null
    // How long ago Oma Easel made an image, as {label, rank}: "This
    // session", "Last session", "3 days ago", "2 weeks ago"; lower ranks are
    // newer. Orphans will be cleaned up after 30 days.
    function age(i) {
        const record = makers[pics[i]];
        const made = record && record.createdAt ? new Date(record.createdAt) : null;
        if (!made || isNaN(made))
            return i >= dataSet.images.length ? {label: "This session", rank: 0} : {label: "Earlier", rank: 1e6};
        if (made >= sessionStart)
            return {label: "This session", rank: 0};
        if (lastLaunch && made >= lastLaunch)
            return {label: "Last session", rank: 1};
        const days = Math.floor((sessionStart - made) / 86400000);
        if (days < 1)
            return {label: "Today", rank: 2};
        if (days < 7)
            return {label: days === 1 ? "Yesterday" : days + " days ago", rank: 2 + days};
        const weeks = Math.floor(days / 7);
        return {label: weeks === 1 ? "1 week ago" : weeks + " weeks ago", rank: 10 + weeks};
    }
    // The library in groups: on All one per theme, the active theme first;
    // elsewhere one. Each group has sections: what the theme shipped with,
    // on its own at the top; what was added to it by hand or imported; then
    // what Oma Easel made, by how long ago, its orphans last in each.
    // {theme, sections: [{kind, title, items, orphans}]}
    // Saved images in kebabs: each saved set's images side by side, then
    // versions of one background for other screen shapes (they share its
    // name), then the rest. links marks an image joined to the next.
    function kebabs(items) {
        let order = [], links = {}, used = new Set();
        const skewer = list => {
            const mine = list.filter(i => items.includes(i) && !used.has(i));
            mine.forEach((i, n) => {
                used.add(i);
                order.push(i);
                if (n < mine.length - 1)
                    links[i] = true;
            });
        };
        for (const set of sets)
            skewer([...new Set(set.items)]);
        let byName = new Map();
        for (const i of items.filter(i => !used.has(i))) {
            const name = fileName(i).replace(/\.[^.]+$/, "");
            byName.set(name, (byName.get(name) || []).concat(i));
        }
        byName.forEach(skewer);
        return {order: order, links: links};
    }
    // Images related to the selected one: the rest of its saved sets, and
    // its versions for other screen shapes. The library points them out.
    readonly property var relatives: {
        if (selected < 0 || selected >= pics.length)
            return [];
        let found = new Set();
        for (const set of sets)
            if (set.items.includes(selected))
                set.items.forEach(i => found.add(i));
        if (kind(selected) === "theme") {
            const name = fileName(selected).replace(/\.[^.]+$/, "");
            pics.forEach((_, i) => {
                if (kind(i) === "theme" && origin(i) === origin(selected) && fileName(i).replace(/\.[^.]+$/, "") === name)
                    found.add(i);
            });
        }
        found.delete(selected);
        return [...found];
    }
    readonly property var groups: {
        if (filter === 3)
            return [];
        const byTheme = filter === 0;
        // A saved candidate is shown by its export in the theme, except on
        // Generated and Imports, which are about the candidates.
        const candidatesTab = filter === 4 || filter === 5;
        let names = byTheme ? [...new Set(matching.map(i => origin(i) || ""))] : [""];
        names.sort((a, b) => (b === themeName) - (a === themeName) || a.localeCompare(b));
        return names.map(name => {
            const mine = (byTheme ? matching.filter(i => (origin(i) || "") === name) : matching)
                .filter(i => candidatesTab || draft(i) || !(kind(i) === "generated" || kind(i) === "imported"));
            const drafts = mine.filter(i => draft(i));
            let sections = [
                {kind: "shipped", title: "Original", items: mine.filter(i => kind(i) === "shipped"), orphans: []},
                {kind: "saved", title: "Saved", items: [], orphans: []}
            ];
            const saved = kebabs(mine.filter(i => kind(i) !== "shipped" && !draft(i)));
            sections[1].items = saved.order;
            sections[1].links = saved.links;
            let buckets = {};
            for (const i of drafts) {
                const when = age(i);
                const bucket = buckets[when.label] || (buckets[when.label] = {kind: "draft", title: when.label, rank: when.rank, items: [], orphans: []});
                (orphaned(i) ? bucket.orphans : bucket.items).push(i);
            }
            const byAge = Object.values(buckets).sort((a, b) => a.rank - b.rank);
            sections = sections.filter(sec => sec.items.length).concat(byAge);
            return {
                theme: name,
                count: mine.length,
                drafts: drafts.length,
                sections: sections
            };
        });
    }
    property var library: groups.reduce((all, g) => all.concat(...g.sections.map(sec => sec.items.concat(sec.orphans))), [])
    readonly property var orphans: groups.reduce((all, g) => all.concat(...g.sections.map(sec => sec.orphans)), [])
    // Images picked for a bulk action (Ctrl+click, Shift+click, or the
    // check in a thumbnail's corner), and where a Shift+click range starts.
    property var picked: []
    property int pickAnchor: -1
    function pick(i, modifiers) {
        if ((modifiers & Qt.ShiftModifier) && pickAnchor >= 0 && library.includes(pickAnchor)) {
            const a = library.indexOf(pickAnchor), b = library.indexOf(i);
            const range = library.slice(Math.min(a, b), Math.max(a, b) + 1);
            picked = [...new Set(picked.concat(range))];
            return;
        }
        picked = listToggle(picked, i);
        pickAnchor = i;
    }
    // What the gallery draws, row by row: a header for each theme on All,
    // one for each section, and rows of cells. A section's orphans start a
    // row of their own, faded.
    readonly property int columns: Math.max(1, Math.floor((gallery.width - 4) / 146))
    // Rows for some groups, `cols` cells wide: a header for each theme (on
    // All), for Oma Easel and for each section, then rows of cells; a
    // section's orphans start a row of their own, faded.
    // Lines for some groups, `cols` cells across `width`: a header for each
    // theme (on All), then lines of tiles. A tile is a section (Original,
    // Saved, a draft age) sized to its images; tiles flow left to right and
    // wrap to a new line when the next one doesn't fit. Orphans close their
    // tile, faded.
    readonly property real tileGap: 18
    // A group that wraps shows its first row until opened; these are the
    // opened ones, by key (theme/kind/title).
    property var opened: ({})
    function sectionKey(theme, sec) {
        return (theme || "") + "/" + sec.kind + "/" + sec.title;
    }
    function toggleSection(key) {
        let o = Object.assign({}, opened);
        if (o[key])
            delete o[key];
        else
            o[key] = true;
        opened = o;
    }
    function rowsFor(list, cols, themeHeaders, width) {
        const cw = width / cols;
        let rows = [];
        for (const g of list) {
            if (themeHeaders)
                rows.push({header: "theme", theme: g.theme, count: g.count});
            let line = null;
            for (const sec of g.sections) {
                const all = sec.items.concat(sec.orphans);
                if (!all.length)
                    continue;
                let w = Math.min(all.length, cols);
                const key = sectionKey(g.theme, sec);
                const title = sec.kind === "draft" ? "Drafts · " + sec.title : sec.title;
                // Wide enough for its header, so headers never run into
                // each other; the long labels only where they fit too.
                const wraps = all.length > w;
                const header = narrow => headerWidth(title, all.length, sec.orphans.length, sec.kind, wraps, all.length - w, narrow);
                const tileWidth = Math.min(width, Math.max(w * cw, header(true)));
                if (!line || line.used + tileGap + tileWidth > width + .5) {
                    line = {tiles: [], used: -tileGap, height: 0};
                    rows.push(line);
                }
                let cells = [];
                for (let n = 0; n < all.length; n += w)
                    cells.push({cells: all.slice(n, n + w), links: sec.links || {}});
                const folded = cells.length > 1 && !opened[key];
                const hidden = folded ? all.length - cells[0].cells.length : 0;
                if (folded)
                    cells = cells.slice(0, 1);
                const tile = {
                    key: key,
                    wraps: hidden > 0 || !!opened[key] && all.length > w,
                    hidden: hidden,
                    header: "section",
                    kind: sec.kind,
                    title: title,
                    count: all.length,
                    orphans: sec.orphans,
                    width: tileWidth,
                    narrow: tileWidth < header(false),
                    rows: cells,
                    height: 26 + cells.length * 94
                };
                line.tiles.push(tile);
                line.used += tileGap + tile.width;
                line.height = Math.max(line.height, tile.height);
            }
        }
        return rows;
    }
    // How wide a section's header is: title, count, orphans, fold button.
    Txt {
        id: headerProbe
        visible: false
    }
    FontMetrics {
        id: headerFont
        font: headerProbe.font
    }
    FontMetrics {
        id: headerBold
        font: Qt.font({family: headerProbe.font.family, pixelSize: headerProbe.font.pixelSize, bold: true})
    }
    function headerWidth(title, count, orphanCount, kind, wraps, hidden, narrow) {
        // Read so the layout runs again once the font has loaded.
        void (headerFont.averageCharacterWidth + headerBold.averageCharacterWidth + headerBold.font.pixelSize);
        const text = t => Math.ceil(headerFont.advanceWidth(t));
        let parts = [Math.ceil(headerBold.advanceWidth(title))];
        if (orphanCount < count)
            parts.push(text(count + (kind === "shipped" ? " · locked" : orphanCount ? " ·" : "")));
        if (orphanCount)
            parts.push(text(orphanCount + (narrow ? " orphaned" : " orphaned · suggested for deletion")));
        if (wraps)
            parts.push(text(hidden > 0 ? "+" + hidden + " more" : "Less") + 20);
        // Margins, spacing, and a little room to breathe.
        return parts.reduce((a, b) => a + b, 0) + 6 * parts.length + 6 + 8;
    }
    function rowHeight(row) {
        return row.tiles ? row.height : row.header === "section" ? 26 : row.header === "theme" ? 40 : row.header === "gap" ? 16 : 94;
    }
    // On All, wide libraries lay out in columns, a theme to a column, each
    // to whichever column is shortest; a column takes at least four
    // thumbnails.
    readonly property real blockGap: 22
    // Blocks to lay out: lists of groups that stay together.
    readonly property var blocks: filter === 0 ? groups.map(g => [g]) : []
    readonly property int blockCount: Math.min(blocks.length, Math.max(1, Math.floor((gallery.width + blockGap) / (4 * 146 + blockGap))))
    readonly property real blockWidth: (gallery.width - blockGap * (blockCount - 1)) / Math.max(1, blockCount)
    readonly property int blockCells: Math.max(1, Math.floor((blockWidth - 4) / 146))
    readonly property var masonry: {
        if (blockCount < 2)
            return null;
        let cols = Array.from({length: blockCount}, () => ({rows: [], height: 0}));
        for (const block of blocks) {
            const rows = rowsFor(block, blockCells, filter === 0, blockWidth);
            const height = rows.reduce((h, r) => h + rowHeight(r), 0);
            const shortest = cols.reduce((m, c) => c.height < m.height ? c : m, cols[0]);
            shortest.rows = shortest.rows.concat(shortest.rows.length ? [{header: "gap"}] : [], rows);
            shortest.height = shortest.rows.reduce((h, r) => h + rowHeight(r), 0);
        }
        return cols.filter(c => c.rows.length);
    }
    // What the gallery draws: rows, or one row holding the columns.
    readonly property var galleryRows: {
        if (filter === 3) {
            const shown = sets.filter(set => !set.items.some(i => missing.includes(i)));
            let rows = [];
            for (let n = 0; n < shown.length; n += columns)
                rows.push({cells: shown.slice(n, n + columns), orphan: false});
            return rows;
        }
        return masonry ? [{masonry: masonry}] : rowsFor(groups, columns, filter === 0, gallery.width);
    }
    function holds(row, i) {
        return row.cells ? row.cells.includes(i) : !!row.tiles && row.tiles.some(t => t.rows.some(r => r.cells.includes(i)));
    }
    function masonryHolds(i) {
        return !!masonry && masonry.some(col => col.rows.some(r => holds(r, i)));
    }
    function rowOf(i) {
        return galleryRows.findIndex(r => holds(r, i));
    }
    // Scrolls the library to an image's row.
    function reveal(i) {
        // A folded group opens to show it.
        for (const g of groups)
            for (const sec of g.sections)
                if (sec.items.concat(sec.orphans).includes(i) && !opened[sectionKey(g.theme, sec)] && rowOf(i) < 0 && !masonryHolds(i))
                    toggleSection(sectionKey(g.theme, sec));
        if (masonry) {
            // Its column's rows above it give its place.
            for (const col of masonry) {
                const at = col.rows.findIndex(r => holds(r, i));
                if (at < 0)
                    continue;
                const y = col.rows.slice(0, at).reduce((h, r) => h + rowHeight(r), 0);
                if (y < gallery.contentY - gallery.originY || y + 94 > gallery.contentY - gallery.originY + gallery.height)
                    gallery.contentY = gallery.originY + Math.max(0, Math.min(y - 30, gallery.contentHeight - gallery.height));
                return;
            }
            return;
        }
        const row = rowOf(i);
        if (row < 0)
            return;
        // Rows differ in height, so place it twice: the first pass makes
        // the rows on the way, the second lands with their real heights.
        gallery.forceLayout();
        gallery.positionViewAtIndex(row, ListView.Contain);
        gallery.positionViewAtIndex(row, ListView.Contain);
    }
    // An image's human-readable name: the one it was given, or one read
    // from its file name ("7-golden-canyons.webp" is "Golden canyons").
    function label(i) {
        if (i < 0 || i >= pics.length)
            return "";
        if (names[pics[i]])
            return names[pics[i]];
        const parts = decodeURIComponent(pics[i]).split("/");
        const name = parts.pop().replace(/\.[^.]+$/, "");
        // Library candidates are named for their generation.
        if (/^candidate-\d+$/.test(name))
            return sentence((scenes[pics[i]] || parts.pop()) + " · " + name.split("-")[1]);
        return sentence(name.replace(/^\d+-/, "").replace(/[-_]+/g, " ").trim() || name);
    }
    function sentence(text) {
        return text.charAt(0).toUpperCase() + text.slice(1);
    }
    function fileName(i) {
        return i >= 0 && i < pics.length ? decodeURIComponent(pics[i]).split("/").pop() : "";
    }
    property var names: dataSet.names || ({})
    // Shipped backgrounds are locked; anything else can be named.
    function renamable(i) {
        return live && i >= 0 && i < pics.length && kind(i) !== "shipped" && !imports.includes(pics[i]);
    }
    function renameImage(i, text) {
        if (!renamable(i) || text.trim() === label(i))
            return;
        const before = pics[i];
        const result = desktop.rename(before, text.trim());
        notify(result.message);
        if (!result.ok)
            return;
        let n = Object.assign({}, names);
        delete n[before];
        if (result.name)
            n[result.image] = result.name;
        if (result.image !== before) {
            let m = Object.assign({}, moved);
            m[i] = result.image;
            moved = m;
            if (makers[before]) {
                let k = Object.assign({}, makers);
                k[result.image] = k[before];
                makers = k;
            }
        }
        names = n;
    }
    property var scenes: dataSet.scenes || ({})
    function notify(s) {
        message = s;
        toast.restart();
    }
    // Not "toggle" or "toggled": inside a Button those are its own toggle()
    // method and toggled() signal, and the list would come back undefined.
    function listToggle(a, i) {
        return a.includes(i) ? a.filter(n => n !== i) : a.concat(i);
    }
    function choose(i) {
        if (i !== selected)
            previous = selected;
        if (i !== selected && results.includes(i) && results.includes(selected))
            partner = selected;
        selected = i;
    }
    function assign(i, j) {
        choose(i);
        target = j;
        let a = staged.slice();
        a[j] = i;
        staged = a;
        view = 0;
        expanded = false;
        page = 0;
    }
    function changeMode(i) {
        drafts[mode] = scene.text;
        mode = i;
        sourceArt = selected;
        scene.text = drafts[i];
        if (i === 2 && screens.length > 1)
            target = (target + 1) % screens.length;
        page = 1;
    }
    // Companion set, Output's last entry: the first batch holds candidates
    // for the main image, on the target screen. Once one is chosen as the
    // main, every screen of another shape gets a prompt of its own, and its
    // companion is painted to match the main. The finished set is staged, to
    // preview, save or apply; only Save set saves it.
    // companionFlow: null, or {stage: "main" | "prompts" | "making", screen,
    // scene, main (an art index), slots: [{screen, scene}], paths: [{path,
    // monitors}]}.
    // How a companion relates to its source, in the Companion panel and in a
    // companion set's step 3; relationIntents are what the studio is told.
    readonly property var relationNames: ["Same scene, recomposed", "Extended scene", "Another view", "Complementary artwork"]
    readonly property var relationIntents: ["recompose", "extend", "view", "complement"]
    property bool companionOutput: false
    property var companionFlow: null
    // Waiting for the main: every result offers "Use as main".
    readonly property bool companionPicking: companionOutput && !!companionFlow && companionFlow.stage === "main"
    // 1: the main (make options, make one the main); 2: the companions.
    readonly property int companionStep: !companionOutput || !companionFlow ? 0 : companionFlow.stage === "main" ? 1 : 2
    // A library image picked in step 1 to be the main, or -1. Picking it
    // again, its ×, or Esc clears it.
    readonly property int companionPick: companionStep === 1 && companionFlow.pick !== undefined ? companionFlow.pick : -1
    function setCompanionPick(art) {
        if (companionStep === 1)
            companionFlow = Object.assign({}, companionFlow, {pick: art});
    }
    // Step 1 with options on show, each with its "Make main".
    readonly property bool companionOptions: companionStep === 1 && !!companionFlow.generated && view === 3 && results.length > 0
    function sameShape(a, b) {
        return Math.abs(Math.log((screens[a].w / screens[a].h) / (screens[b].w / screens[b].h))) < 0.05;
    }
    // The screen a companion set's main goes on by default: the largest,
    // since its image becomes the theme's background.
    readonly property int largestScreen: screens.reduce((best, m, i) => m.w * m.h > screens[best].w * screens[best].h ? i : best, 0)
    // One screen for each shape other than the main's, for its companion.
    function companionSlots(main) {
        let slots = [];
        screens.forEach((_, i) => {
            if (!sameShape(i, main) && !slots.some(s => sameShape(s, i)))
                slots.push(i);
        });
        return slots;
    }
    // Every screen of a slot's shape, as "DP-2, HDMI-1".
    function slotScreens(slot) {
        return screens.filter((_, i) => sameShape(i, slot)).map(m => m.name).join(", ");
    }
    function chooseOutput(i) {
        if (i < screens.length) {
            companionOutput = false;
            companionFlow = null;
            target = i;
            return;
        }
        if (!companionOutput)
            target = largestScreen;
        companionOutput = true;
        companionFlow = {stage: "main", screen: target, scene: "", main: -1, slots: [], paths: []};
    }
    // The selected image becomes the main; each other shape gets a prompt,
    // starting from the main's own scene so the set matches.
    function useAsMain(art) {
        if (art < 0 || art >= pics.length)
            return;
        const known = scenes[pics[art]] || (making ? studio.sceneOf(localPath(pics[art])) : "");
        const base = known || (companionFlow && companionFlow.scene) || "";
        companionFlow = {
            stage: "prompts",
            screen: target,
            scene: base,
            main: art,
            slots: companionSlots(target).map(i => ({screen: i, scene: base, relation: relationship})),
            paths: []
        };
        notify("Main chosen · now describe the companion for " + companionSlots(target).map(slotScreens).join(" and ") + ", then Generate companions");
        page = 1;
    }
    function companionBack() {
        companionFlow = Object.assign({}, companionFlow, {stage: "main", main: -1, generated: true});
        if (results.length)
            view = 3;
    }
    // Back to step 1: a new main, from a new scene.
    function companionRestart() {
        if (!companionOutput)
            return;
        companionFlow = {stage: "main", screen: target, scene: "", main: -1, slots: [], paths: []};
        page = 1;
    }
    // "✓ Main" goes back to step 1, the options kept; making companions
    // can't be left.
    function companionGoTo(step) {
        if (!companionFlow || companionFlow.stage === "making" || step >= companionStep)
            return;
        companionBack();
    }
    // Another theme's set starts over from step 1.
    onThemeNameChanged: if (companionFlow && companionFlow.stage !== "making") companionRestart()
    function generateCompanions() {
        const flow = companionFlow;
        if (!flow.slots.length) {
            notify("Every screen has the main's shape; there is nothing to make a companion for");
            return;
        }
        if (!making) {
            // Samples: any other image stands in for each companion.
            const pool = pics.map((_, i) => i).filter(i => i !== flow.main && origin(i) === themeName);
            finishCompanionSet(flow.slots.map((s, n) => pool[(serial + n) % Math.max(1, pool.length)] ?? flow.main));
            serial += flow.slots.length;
            return;
        }
        studio.generateCompanions(localPath(pics[flow.main]), flow.slots.map(s => ({
            monitor: screens[s.screen].name,
            scene: s.scene,
            intent: relationIntents[s.relation || 0]
        })));
        const made = studio.candidates.map(c => ({path: c.path, monitors: c.monitors}));
        if (!studio.busy || !made.length)
            return;
        companionFlow = Object.assign({}, flow, {stage: "making", paths: made});
        keepLibrary = false;
        view = 3;
        expanded = false;
        page = 0;
    }
    // Watches the companions' batch; once each is made, the set is staged.
    // A failure goes back to the prompts to try again.
    function checkCompanions() {
        const flow = companionFlow;
        if (!flow || flow.stage !== "making")
            return;
        const list = studio.candidates;
        let failed = "";
        for (const p of flow.paths) {
            const c = list.find(c => c.path === p.path);
            const state = c ? c.state : studio.history.some(b => b.candidates.some(h => h.path === p.path)) ? "ready" : "pending";
            if (state === "pending")
                return;
            if (state === "failed")
                failed = (c && c.error) || "a companion failed";
        }
        if (failed) {
            companionFlow = Object.assign({}, flow, {stage: "prompts", paths: []});
            notify("Companion not made · " + failed + " · Generate companions to try again");
            return;
        }
        const paths = flow.paths.map(p => p.path);
        const arts = include(paths, studio.themeSlug, paths.map(() => "generated"));
        finishCompanionSet(flow.slots.map(s => {
            const k = flow.paths.findIndex(p => p.monitors.split(", ").includes(screens[s.screen].name));
            return k >= 0 ? arts[k] : arts[flow.slots.indexOf(s)];
        }));
    }
    // The main on its screens, each companion on its shape's, staged. Its
    // name and main wait in finishedSet for Save set.
    function finishCompanionSet(companions) {
        const flow = companionFlow;
        let items = staged.slice();
        screens.forEach((_, i) => {
            if (sameShape(i, flow.screen))
                items[i] = flow.main;
            const n = flow.slots.findIndex(s => sameShape(s.screen, i));
            if (n >= 0 && companions[n] !== undefined && companions[n] >= 0)
                items[i] = companions[n];
        });
        staged = items;
        finishedSet = {theme: themeName, items: items.slice(), scene: flow.scene, main: screens[flow.screen].name};
        choose(flow.main);
        // After the studio's own message on the finished batch.
        Qt.callLater(() => notify("Companions ready and staged · Preview, Save set or Apply"));
        view = 0;
        // Ready for the next set, from step 1.
        companionFlow = {stage: "main", screen: flow.screen, scene: "", main: -1, slots: [], paths: []};
    }
    // The last finished companion set: {theme, items, scene, main (a
    // display's name)}, or null.
    property var finishedSet: null
    // Whether what is staged is still that set, untouched.
    function stagedFinished() {
        return !!finishedSet && finishedSet.theme === themeName && finishedSet.items.length === staged.length
            && finishedSet.items.every((item, i) => item === staged[i]);
    }
    // "Misty harbor at dawn set", or "Companion set 2" without a scene;
    // never the name of one of the theme's sets already.
    function companionSetName(text) {
        const words = sentence(text || "").split(/\s+/).slice(0, 6).join(" ").replace(/[.,;:]+$/, "");
        const base = words ? words + " set" : "Companion set";
        const taken = name => sets.some(s => s.theme === themeName && s.name === name);
        let name = base, n = 2;
        while (taken(name))
            name = base + " " + n++;
        return name;
    }
    // Saves what is staged as a set named `name`; `main`, a display's name,
    // marks the set's main image. Returns the set, or null.
    function saveStaged(name, main) {
        if (!live) {
            const set = {name: name, theme: themeName, items: staged.slice(), main: main ? staged[screens.findIndex(m => m.name === main)] : -1};
            sets = sets.filter(s => s.name !== name || s.theme !== themeName).concat([set]);
            notify("Saved " + name + " · sample only");
            return set;
        }
        const result = desktop.saveSet(themeName, name, assignments(staged), main || "");
        if (!result.ok) {
            notify(result.message);
            return null;
        }
        // What went into the set is chosen, no longer an orphan.
        let c = Object.assign({}, chosen);
        staged.forEach(i => c[pics[i]] = true);
        chosen = c;
        const fresh = result.files.filter(f => !pics.includes(f));
        addedOrigins = addedOrigins.concat(fresh.map(() => themeName));
        added = added.concat(fresh);
        const set = toSet(result.set);
        sets = sets.filter(s => s.name !== name || s.theme !== themeName).concat(set ? [set] : []);
        if (set)
            staged = set.items.slice();
        notify(result.message);
        return set;
    }
    SpinnerClock {
        id: generationClock
        host: win
        busy: queued > 0
        still: win.still
    }
    // Images still being made, in every batch.
    readonly property int queued: making ? studio.activity.reduce((n, a) => n + a.pending, 0) : jobs.length
    // The batch on screen, one cell per candidate: {art, state, error}.
    // art is an index into pics, or -1 while it is being made.
    property var cells: []
    function refreshCells() {
        if (!making)
            return;
        const list = studio.candidates;
        const ready = list.filter(c => c.state === "ready" || c.state === "kept");
        const indices = include(ready.map(c => c.path), studio.themeSlug, ready.map(c => historyKind(c.path)));
        let n = 0;
        cells = list.map(c => ({
            art: c.state === "ready" || c.state === "kept" ? indices[n++] : -1,
            state: c.state,
            error: c.error || ""
        }));
        results = cells.filter(c => c.art >= 0).map(c => c.art);
        candidates = [...new Set(candidates.concat(results))];
    }
    // Manual batches hold imports.
    function historyKind(path) {
        const batch = studio.history.find(b => b.candidates.some(c => c.path === path));
        return batch && batch.backend === "manual" ? "imported" : "generated";
    }
    // What made an image, for Details: the image maker and its model, or
    // "" when it didn't come from a batch here.
    function madeWith(art) {
        if (art < 0 || !pics[art])
            return "";
        const path = localPath(pics[art]);
        let batch = making ? studio.history.find(b => b.candidates.some(c => c.path === path || c.keptAs === path)) : null;
        if (!batch || batch.backend === "manual")
            batch = makers[pics[art]];
        if (!batch)
            return "";
        const maker = ({codex: "Codex", openai: "OpenAI API", gemini: "Gemini API"})[batch.backend] || batch.backend;
        return batch.model ? maker + " · " + batch.model : maker;
    }
    // Images Oma Easel made, in the library or added to a theme, from
    // collect()'s records; this session's generations count too.
    property var makers: dataSet.makers || ({})
    function byEasel(art) {
        return art >= 0 && art < pics.length && (kind(art) === "generated" || !!makers[pics[art]]);
    }
    // One line on where an image came from, for the Image Details panel.
    function provenance(art) {
        if (art < 0 || art >= pics.length)
            return "";
        const theme = origin(art) || "";
        if (byEasel(art))
            return ["Oma Easel", madeWith(art), madeOn(art)].filter(t => t).join(" · ");
        if (kind(art) === "shipped")
            return "Shipped with " + theme + " · locked";
        if (kind(art) === "theme")
            return "Added to " + theme;
        return theme ? "Imported · " + theme : "Imported";
    }
    // When it was made, for Image Details: "Nov 6, 2026", or "".
    function madeOn(art) {
        const record = art >= 0 ? makers[pics[art]] : null;
        const when = record && record.createdAt ? new Date(record.createdAt) : null;
        return when && !isNaN(when) ? when.toLocaleDateString(Qt.locale(), "MMM d, yyyy") : "";
    }
    // Everything the studio has for the theme joins the library.
    function refreshHistory() {
        if (!making)
            return;
        let paths = [], kinds = [], named = Object.assign({}, scenes);
        for (const batch of studio.history)
            for (const c of batch.candidates) {
                paths.push(c.path);
                kinds.push(batch.backend === "manual" ? "imported" : "generated");
                if (batch.scene)
                    named[urlOf(c.path)] = batch.scene;
            }
        scenes = named;
        include(paths, studio.themeSlug, kinds);
    }
    readonly property bool pendingGrid: making ? false : view === 3 && jobs.length > 0
    function cancelJob(row) {
        jobs = jobs.filter((_, i) => i !== row);
        if (!jobs.length && view === 3 && !results.length)
            view = 0;
    }
    function generate() {
        if (companionOutput && companionFlow && companionFlow.stage === "prompts") {
            generateCompanions();
            return;
        }
        if (companionOutput && companionFlow && companionFlow.stage === "making") {
            notify("The companions are still being made");
            return;
        }
        if (!scene.text.trim() && mode === 0) {
            scene.forceActiveFocus();
            notify(companionOutput ? "Describe the main image first, then press Generate options" : "Describe a scene or try Surprise me");
            return;
        }
        if (companionOutput)
            companionFlow = {stage: "main", screen: target, scene: scene.text.trim(), main: -1, slots: [], paths: [], generated: true};
        if (making) {
            const intent = mode === 1 ? "remix" : mode === 2 ? ["recompose", "extend", "view", "complement"][relationship] : "";
            if (!scene.text.trim() && mode === 0) {
                scene.forceActiveFocus();
                notify("Describe a scene or try Surprise me");
                return;
            }
            // The draft's references replace the studio's.
            const wanted = refs.map(i => localPath(pics[i]));
            studio.references.filter(r => !wanted.includes(r)).forEach(r => studio.toggleReference(r));
            wanted.filter(r => !studio.references.includes(r)).forEach(r => studio.toggleReference(r));
            studio.count = count;
            studio.scene = scene.text;
            keepLibrary = false;
            studio.generateFor(screens[target].name, mode === 0 ? "" : localPath(pics[sourceArt]), intent);
            if (studio.manual && mode === 0) {
                advanced = true;
                return;
            }
            drafts[mode] = "";
            view = 3;
            expanded = false;
            page = 0;
            return;
        }
        if (!scene.text.trim() && mode === 0) {
            scene.forceActiveFocus();
            notify("Describe a scene or try Surprise me");
            return;
        }
        let pool = pics.map((_, i) => i).filter(i => origin(i) === themeName && i !== selected);
        if (pool.length < count)
            pool = pics.map((_, i) => i);
        let batch = Array.from({
            length: count
        }, (_, i) => pool[(serial + i) % pool.length]);
        // Prefer an actual companion file when the requested shape exists.
        if (mode === 2 && relationship === 0) {
            const name = pics[sourceArt].split("/").pop();
            const ratio = screens[target].w / screens[target].h;
            const match = pool.find(i => {
                const parts = pics[i].split("/");
                const shape = parts[parts.length - 2].match(/^(\d+)x(\d+)$/);
                return shape && parts.pop() === name && origin(i) === origin(sourceArt) && Math.abs(Math.log(shape[1] / shape[2] / ratio)) < 0.1;
            });
            if (match !== undefined)
                batch = [match, ...batch.filter(i => i !== match)].slice(0, count);
        }
        serial += count;
        keepLibrary = false;
        jobs = jobs.concat([
            {
                name: scene.text.trim() || relations.model[relationship],
                target: target,
                batch: batch
            }
        ]);
        view = 3;
        expanded = false;
        page = 0;
        message = "";
    }
    Timer {
        interval: 1500
        running: !making && jobs.length > 0
        repeat: true
        onTriggered: {
            results = jobs[0].batch;
            target = jobs[0].target;
            candidates = [...new Set(candidates.concat(results))];
            jobs = jobs.slice(1);
            choose(results[0]);
            view = 3;
            expanded = false;
            page = 0;
            if (!jobs.length) notify("Sample results · choose an image to stage");
        }
    }
    function previewStaged() {
        if (live)
            desktop.preview(assignments(staged));
        else
            preview.open();
    }
    function revertPreview() {
        if (previewing)
            desktop.revert();
    }
    // Whether the staged images are one of this theme's saved sets.
    function stagedSaved() {
        return sets.some(s => s.theme === themeName && s.items.length === staged.length && s.items.every((item, i) => item === staged[i]));
    }
    // Set by Apply when the staged images aren't saved yet: the save dialog
    // opens first, offering to save the set or to apply without saving.
    property bool applyAfterSave: false
    function applyStaged(unsaved) {
        if (applying)
            return;
        if (live && !unsaved && !stagedSaved()) {
            applyAfterSave = true;
            save.open();
            return;
        }
        if (live) {
            applying = staged.slice();
            desktop.apply(assignments(applying), themeName);
            return;
        }
        if (!integration && screens.length > 1) {
            settings.open();
            return;
        }
        applied = staged.slice();
        notify("Applied in preview only");
    }
    // Oma Easel deletes only files it made: the desktop keeps the list.
    function made(i) {
        return i >= 0 && !!desktop.owns(pics[i]);
    }
    function canTrash(i) {
        return live && (kind(i) === "generated" || kind(i) === "imported") && made(i);
    }
    // Backgrounds Oma Easel added to a theme (not shipped with it, nor put
    // there by hand) can go too, but only once confirmed: saved sets that
    // show them go with them.
    function canDelete(i) {
        return live && kind(i) === "theme" && made(i);
    }
    readonly property bool trashable: canTrash(selected) || canDelete(selected)
    // What Trash acts on: the picked images, or else the selected one.
    readonly property var trashTargets: picked.length ? picked : selected >= 0 ? [selected] : []
    readonly property bool canTrashTargets: trashTargets.some(i => (canTrash(i) || canDelete(i)) && !staged.includes(i) && !applied.includes(i))
    function setsWith(list) {
        return sets.filter(s => s.items.some(i => list.includes(i)));
    }
    function trashSelected() {
        const list = trashTargets.slice();
        const theme = list.filter(i => canDelete(i) && !staged.includes(i) && !applied.includes(i));
        if (!theme.length) {
            trashImages(list);
            return;
        }
        const using = setsWith(theme);
        askDelete((theme.length === 1 ? "Delete " + label(theme[0]) + "?" : "Delete " + theme.length + " theme backgrounds?"),
                  (theme.length === 1 ? "It was added to " + (origin(theme[0]) || "a theme") : "They were added to a theme")
                  + " and will move to the trash" + (using.length ? ", and " + (using.length === 1 ? "the set " + using[0].name + " goes" : using.length + " saved sets go") + " with " + (theme.length === 1 ? "it." : "them.") : ".")
                  + (list.length > theme.length ? " The other selected images go to the trash too." : ""),
                  false, () => trashImages(list, true));
    }
    // Drops sets the desktop forgot, as {name, theme}.
    function forgetSets(gone) {
        sets = sets.filter(s => !gone.some(g => g.name === s.name && g.theme === s.theme));
    }
    function trashImages(list, confirmed) {
        if (list.length === 1 && !canTrash(list[0]) && !(confirmed && canDelete(list[0]))) {
            notify(kind(list[0]) === "shipped" ? "Backgrounds the theme shipped with are locked" : "Oma Easel didn't make this file, so it leaves it alone");
            return;
        }
        if (list.length === 1 && (staged.includes(list[0]) || applied.includes(list[0]))) {
            notify("Unstage it first; it is on the desktop");
            return;
        }
        let gone = [], kept = 0, failed = "";
        for (const i of list) {
            const deletable = confirmed && canDelete(i);
            if (!(canTrash(i) || deletable) || staged.includes(i) || applied.includes(i)) {
                kept++;
                continue;
            }
            const result = deletable ? desktop.deleteBackground(pics[i]) : desktop.trash(pics[i]);
            if (result.ok) {
                gone.push(i);
                if (result.sets)
                    forgetSets(result.sets);
            } else {
                failed = result.message;
            }
        }
        if (list.length === 1)
            notify(failed || "Moved " + label(list[0]) + " to the trash");
        else
            notify(failed || ["Moved " + gone.length + (gone.length === 1 ? " image" : " images") + " to the trash",
                              kept ? kept + " locked or on the desktop stayed" : ""].filter(t => t).join(" · "));
        forgetImages(gone);
    }
    function forgetImages(gone) {
        if (!gone.length)
            return;
        // The selection moves on to the next image that stays.
        if (gone.includes(selected)) {
            const at = library.indexOf(selected);
            const next = library.slice(at + 1).concat(library.slice(0, Math.max(0, at))).find(i => !gone.includes(i));
            if (next !== undefined)
                choose(next);
        }
        trashed = trashed.concat(gone);
        refs = refs.filter(i => !gone.includes(i));
        favorites = favorites.filter(i => !gone.includes(i));
        results = results.filter(i => !gone.includes(i));
        cells = cells.filter(c => !gone.includes(c.art));
        picked = picked.filter(i => !gone.includes(i));
    }
    // Deleting a saved set, once confirmed; its images can go with it.
    function deleteSet(set) {
        const own = [...new Set(set.items)].filter(i => canDelete(i));
        askDelete("Delete the set " + set.name + "?",
                  "The set is forgotten" + (own.length ? "; its images stay in " + set.theme + "'s backgrounds unless you tick the box." : "."),
                  own.length > 0, withImages => {
            const onDesktop = withImages && own.some(i => staged.includes(i) || applied.includes(i));
            if (onDesktop) {
                notify("Its images are on the desktop; apply something else first");
                return;
            }
            const result = desktop.deleteSet(set.theme, set.name, withImages);
            notify(result.message);
            if (!result.ok)
                return;
            forgetSets(result.sets);
            if (withImages)
                forgetImages(own);
        });
    }
    function askDelete(title, body, offerImages, run) {
        confirmDelete.title = title;
        confirmDelete.body = body;
        confirmDelete.offerImages = offerImages;
        confirmDelete.run = run;
        confirmDelete.open();
    }
    // Every action, for the command palette: [name, keys, run].
    readonly property var actions: [
        ["Generate", "Ctrl+Enter", () => generate()],
        ["Focus scene", "Ctrl+L", () => { page = 1; scene.forceActiveFocus(); }],
        ["Create", "Ctrl+1", () => changeMode(0)],
        ["Remix selected", "Ctrl+2", () => changeMode(1)],
        ["Companion", "Ctrl+3", () => changeMode(2)],
        ["Stage selection", "Alt+Enter", () => assign(selected, target)],
        ["Next display", "Alt+D", () => nextDisplay()],
        ["Toggle favorite", "Alt+F", () => favorites = listToggle(favorites, selected)],
        ["Toggle reference", "Alt+R", () => refs = listToggle(refs, selected)],
        ["Compare the latest batch", "Alt+C", () => showCompare()],
        ["Preview on the desktop", "Ctrl+P", () => previewStaged()],
        ["Revert preview", "Ctrl+R", () => revertPreview()],
        ["Apply", "Ctrl+Shift+Enter", () => applyStaged()],
        ["Save set", "Ctrl+S", () => save.open()],
        ["Import images", "Ctrl+O", () => picker.open()],
        ["Show or hide the library", "Ctrl+B", () => toggleLibrary()],
        ["Move selected to trash", "Shift+Delete", () => trashSelected()],
        ["Queue", "Ctrl+J", () => queue.open()],
        ["Settings", "Ctrl+,", () => settings.open()],
        ["Keyboard shortcuts", "F1", () => keys.open()]
    ]
    function nextDisplay() {
        target = (target + 1) % screens.length;
        notify("Target · " + screens[target].name);
    }
    Timer {
        id: toast
        interval: 2700
        onTriggered: message = ""
    }
    Shortcut {
        sequence: "Ctrl+Return"
        onActivated: generate()
    }
    Shortcut {
        sequence: "Ctrl+L"
        onActivated: {
            page = 1;
            scene.forceActiveFocus();
        }
    }
    Shortcut {
        sequence: "Escape"
        onActivated: {
            if (companionPick >= 0)
                setCompanionPick(-1);
            expanded = false;
            inspect = false;
            picked = [];
            page = 0;
            work.forceActiveFocus();
        }
    }
    function browse(step) {
        if (pendingGrid) return;
        const items = view === 3 ? results : library;
        if (!items.length)
            return;
        let pos = items.indexOf(selected);
        choose(items[pos < 0 ? 0 : (pos + step + items.length) % items.length]);
        if (view !== 3)
            view = 1;
        if (filter !== 3)
            reveal(selected);
        page = 0;
        expanded = false;
    }
    Shortcut {
        sequence: "Ctrl+1"
        onActivated: changeMode(0)
    }
    Shortcut {
        sequence: "Ctrl+2"
        onActivated: changeMode(1)
    }
    Shortcut {
        sequence: "Ctrl+3"
        onActivated: changeMode(2)
    }
    Shortcut {
        sequence: "Alt+Left"
        onActivated: browse(-1)
    }
    Shortcut {
        sequence: "Alt+Right"
        onActivated: browse(1)
    }
    Shortcut {
        sequence: "Alt+Return"
        enabled: !pendingGrid
        onActivated: assign(selected, target)
    }
    Shortcut {
        sequence: "Alt+D"
        onActivated: nextDisplay()
    }
    Shortcut {
        sequence: "Alt+C"
        onActivated: showCompare()
    }
    Shortcut {
        sequence: "Ctrl+P"
        onActivated: previewStaged()
    }
    Shortcut {
        sequence: "Ctrl+R"
        onActivated: revertPreview()
    }
    Shortcut {
        sequences: ["Ctrl+Shift+Return", "Ctrl+Shift+Enter"]
        onActivated: applyStaged()
    }
    Shortcut {
        sequence: "Ctrl+S"
        onActivated: save.open()
    }
    Shortcut {
        sequence: "Ctrl+O"
        onActivated: picker.open()
    }
    Shortcut {
        sequence: "Shift+Del"
        onActivated: trashSelected()
    }
    Shortcut {
        sequence: "Ctrl+B"
        onActivated: toggleLibrary()
    }
    Shortcut {
        sequence: "Ctrl+J"
        onActivated: queue.open()
    }
    Shortcut {
        sequence: "Ctrl+,"
        onActivated: settings.open()
    }
    Shortcut {
        sequences: ["Ctrl+K", "Ctrl+Shift+P"]
        onActivated: commandPalette.show()
    }
    Shortcut {
        sequence: "Alt+F"
        onActivated: favorites = listToggle(favorites, selected)
    }
    Shortcut {
        sequence: "Alt+R"
        onActivated: refs = listToggle(refs, selected)
    }
    Shortcut {
        sequence: "F1"
        onActivated: keys.open()
    }
    Dialog {
        id: keys
        anchors.centerIn: parent
        title: "Keyboard shortcuts"
        modal: true
        standardButtons: Dialog.Close
        Label {
            font.family: "monospace"
            text: actions.map(a => (a[1] + "                  ").slice(0, 18) + a[0]).join("\n") + "\nAlt ← / →         Browse images\nCtrl K            Command palette\nEsc               Return to canvas"
        }
    }
    component Txt: Label {
        color: ink
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
    component Btn: Button {
        id: b
        property bool active: false
        property bool primary: false
        implicitHeight: 30
        implicitWidth: contentItem.implicitWidth + 20
        leftPadding: 9
        rightPadding: 9
        opacity: enabled ? 1 : .45
        hoverEnabled: true
        background: Rectangle {
            color: b.down ? ink : b.primary ? Qt.alpha(highlight, b.hovered ? .22 : .08) : b.hovered ? Qt.alpha(ink, .10) : "transparent"
            border.color: b.visualFocus ? ink : b.primary ? highlight : "transparent"
            Rectangle {
                visible: b.active
                anchors.bottom: parent.bottom
                width: parent.width
                height: 2
                color: highlight
            }
        }
        contentItem: Txt {
            text: b.text
            font.bold: b.active || b.primary
            horizontalAlignment: Text.AlignHCenter
            color: b.down ? bg : b.primary || b.active ? highlight : b.hovered || b.visualFocus ? ink : subtle
        }
    }
    // One of the numbered stages under the desktop: its number in a square,
    // then the label. The numbers suggest an order; none waits for another.
    component Stage: Btn {
        id: stage
        property int number: 1
        readonly property color tint: down ? bg : primary ? highlight : hovered || visualFocus ? ink : subtle
        Accessible.name: text
        contentItem: Row {
            spacing: 7
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 16
                height: 16
                color: "transparent"
                border.color: stage.tint
                Txt {
                    anchors.centerIn: parent
                    text: stage.number
                    font.pixelSize: 10
                    font.bold: true
                    color: stage.tint
                }
            }
            Txt {
                anchors.verticalCenter: parent.verticalCenter
                text: stage.text
                font.bold: stage.primary
                color: stage.tint
            }
        }
    }
    // The short line between two stages.
    component StageLink: Rectangle {
        visible: view === 0 && work.width >= 500
        implicitWidth: 10
        implicitHeight: 1
        Layout.alignment: Qt.AlignVCenter
        color: line
    }
    // A small line icon drawn on a 14 px grid, in the button's text color.
    component Glyph: Shape {
        id: glyph
        property string path: ""
        property color tint: ink
        property bool filled: false
        implicitWidth: 14
        implicitHeight: 14
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: tint
            strokeWidth: 1.3
            fillColor: filled ? tint : "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: glyph.path
            }
        }
    }
    // An icon button for the shortcut bar: the icon, then a label one space
    // after it, or the icon alone with the label as tooltip and accessible name.
    component Tip: Button {
        id: tipButton
        property string glyph: ""
        property bool filled: false
        property bool showLabel: true
        property bool active: false
        implicitHeight: 24
        leftPadding: 8
        rightPadding: 8
        topPadding: 0
        bottomPadding: 0
        hoverEnabled: true
        Accessible.name: text
        ToolTip.visible: hovered && !showLabel
        ToolTip.text: text
        ToolTip.delay: 400
        readonly property color tint: down ? bg : active ? highlight : hovered || visualFocus ? ink : subtle
        background: Rectangle {
            color: tipButton.down ? ink : tipButton.hovered ? Qt.alpha(ink, .10) : "transparent"
            border.color: tipButton.visualFocus ? ink : "transparent"
        }
        contentItem: Row {
            spacing: tipLabel.font.pixelSize * .6
            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                path: tipButton.glyph
                tint: tipButton.tint
                filled: tipButton.filled
            }
            Txt {
                id: tipLabel
                visible: tipButton.showLabel
                // Centers the capitals, not the line box, on the icon: the
                // baseline sits half a capital height below the middle.
                anchors.baseline: parent.verticalCenter
                anchors.baselineOffset: capital.tightBoundingRect.height / 2
                TextMetrics {
                    id: capital
                    font: tipLabel.font
                    text: "H"
                }
                text: tipButton.text
                color: tipButton.tint
                font.bold: tipButton.active
            }
        }
    }
    // Shortcuts that travel with an image on the stage: one bar under each
    // display on Desktop, and under the image in Image view. Narrow bars keep
    // the essentials and show icons only.
    component ShortcutBar: Rectangle {
        id: bar
        property int art: -1
        property int display: -1
        readonly property bool narrow: width < 340
        implicitHeight: 30
        color: Qt.alpha(bg, .85)
        border.color: line
        function pick() {
            if (display >= 0)
                target = display;
            choose(art);
        }
        RowLayout {
            anchors.fill: parent
            anchors.margins: 3
            spacing: 0
            Tip {
                visible: bar.display >= 0
                text: "View"
                showLabel: !bar.narrow
                glyph: "M1 5V1h4 M9 1h4v4 M13 9v4H9 M5 13H1V9"
                onClicked: {
                    bar.pick();
                    view = 1;
                }
            }
            Tip {
                visible: !bar.narrow
                text: "Remix"
                glyph: "M1 3h3l6 8h3 M1 11h3l6-8h3 M11 1l2 2-2 2 M11 9l2 2-2 2"
                onClicked: {
                    bar.pick();
                    changeMode(1);
                }
            }
            Tip {
                visible: !bar.narrow && screens.length > 1
                text: "Companion"
                // A wide screen beside a tall one.
                glyph: "M1 3.5h7v7H1z M10 1h3v12h-3z"
                onClicked: {
                    bar.pick();
                    changeMode(2);
                }
            }
            Tip {
                text: favorites.includes(bar.art) ? "Starred" : "Star"
                showLabel: !bar.narrow
                active: favorites.includes(bar.art)
                filled: favorites.includes(bar.art)
                glyph: "M7 1l1.9 4 4.3.5-3.2 3 .9 4.4L7 10.7l-3.9 2.2.9-4.4L.8 5.5l4.3-.5z"
                onClicked: favorites = listToggle(favorites, bar.art)
            }
            Item {
                Layout.fillWidth: true
            }
            Tip {
                objectName: "image-details"
                text: "Image Details"
                showLabel: false
                active: inspect && selected === bar.art
                glyph: "M7 1a6 6 0 1 0 0.01 0z M7 6v4.5 M7 3.6v0.2"
                onClicked: {
                    if (inspect && selected === bar.art) {
                        inspect = false;
                        return;
                    }
                    bar.pick();
                    inspect = true;
                    page = 1;
                }
            }
        }
    }
    component Pick: ComboBox {
        id: pick
        implicitHeight: 32
        hoverEnabled: true
        leftPadding: 9
        rightPadding: 24
        indicator: Txt {
            x: pick.width - width - 9
            anchors.verticalCenter: parent.verticalCenter
            text: pick.down ? "▴" : "▾"
            color: subtle
        }
        contentItem: Txt {
            text: pick.displayText
        }
        background: Rectangle {
            color: pick.hovered ? Qt.alpha(ink, .09) : panel
            border.color: pick.visualFocus || pick.down ? highlight : line
        }
        popup.background: Rectangle {
            color: bg
            border.color: ink
        }
    }
    component Art: Image {
        id: artImage
        property int art: 0
        // Oma Easel's mark in the corner of what it made.
        property bool badged: true
        // In the app, from the small copies cached on disk.
        source: art >= 0 && pics[art] ? (typeof thumbnails !== "undefined" ? "image://thumb/" + pics[art] : pics[art]) : ""
        asynchronous: true
        cache: true
        sourceSize.width: width < 250 ? 360 : 1500
        fillMode: Image.PreserveAspectCrop
        clip: true
        // Later, so the library can drop it without ending this item mid-signal.
        onStatusChanged: if (status === Image.Error) Qt.callLater(lost, art)
        Badge {
            visible: artImage.badged && artImage.status === Image.Ready && artImage.width >= 48 && byEasel(artImage.art)
            size: Math.max(16, Math.min(28, Math.round(Math.min(artImage.paintedWidth, artImage.paintedHeight) * .2)))
            // The visible image's corner: inside any letterboxing, and
            // inside the frame when the image is cropped to fill it.
            x: (artImage.width + Math.min(artImage.width, artImage.paintedWidth)) / 2 - width - 4
            y: (artImage.height + Math.min(artImage.height, artImage.paintedHeight)) / 2 - height - 4
        }
    }
    // A little box with Oma Easel's mark in it.
    component Badge: Rectangle {
        property int size: 18
        width: size
        height: size
        color: "#e01f1d2b"
        border.color: "#40f2d9b2"
        border.width: 1
        Image {
            anchors.centerIn: parent
            width: parent.size * .74
            height: width * 48 / 57
            source: "qrc:/assets/badge.png"
            sourceSize.width: 228
            smooth: true
            mipmap: true
        }
    }
    // Basic's scroll bar with square ends: nothing in Oma Easel is rounded.
    component SquareBar: ScrollBar {
        id: scroller
        contentItem: Rectangle {
            implicitWidth: scroller.interactive ? 6 : 2
            implicitHeight: scroller.interactive ? 6 : 2
            color: scroller.pressed ? ink : subtle
            opacity: scroller.policy === ScrollBar.AlwaysOn || (scroller.active && scroller.size < 1) ? .75 : 0
            Behavior on opacity {
                enabled: !win.still
                NumberAnimation {
                    duration: 250
                }
            }
        }
    }
    // A small padlock, for backgrounds Oma Easel won't change.
    component Lock: Rectangle {
        width: 18
        height: 18
        color: "#c0000000"
        Rectangle {
            x: 5
            y: 3
            width: 8
            height: 7
            color: "transparent"
            border.color: "#e8e8e8"
            border.width: 2
        }
        Rectangle {
            x: 4
            y: 8
            width: 10
            height: 7
            color: "#e8e8e8"
        }
    }
    // One line of the library: a row, or tiles side by side, each a
    // section's header over its rows of thumbnails.
    component LibraryLine: Item {
        id: lineItem
        property var entry: ({})
        property real cellWidth: 146
        height: rowHeight(entry)
        LibraryRow {
            visible: !lineItem.entry.tiles
            entry: lineItem.entry.tiles ? ({}) : lineItem.entry
            width: lineItem.width
            cellWidth: lineItem.cellWidth
        }
        Row {
            spacing: tileGap
            Repeater {
                model: lineItem.entry.tiles || []
                Column {
                    readonly property var tile: modelData
                    width: tile.width
                    LibraryRow {
                        entry: tile
                        width: tile.width
                        height: 26
                        cellWidth: lineItem.cellWidth
                    }
                    Repeater {
                        model: tile.rows
                        LibraryRow {
                            entry: modelData
                            width: tile.width
                            cellWidth: lineItem.cellWidth
                        }
                    }
                }
            }
        }
    }
    // One row of the library: a header, or a row of thumbnails.
    component LibraryRow: Item {
        id: rowItem
        property var entry: ({})
        property real cellWidth: 146
        height: rowHeight(entry)
        // On All, each theme's name and colors head its backgrounds.
        RowLayout {
            visible: rowItem.entry.header === "theme"
            anchors.fill: parent
            anchors.leftMargin: 3
            anchors.topMargin: 6
            spacing: 6
            // The theme's name in a box like the theme picker's,
            // its hues as a bar along the bottom edge.
            Rectangle {
                readonly property var hues: dataSet.themes[rowItem.entry.theme] || {}
                implicitWidth: themeTitle.implicitWidth + 20
                implicitHeight: 28
                color: panel
                border.color: line
                Txt {
                    id: themeTitle
                    x: 10
                    y: 3
                    text: (rowItem.entry.theme || "No theme").replace(/-/g, " ")
                    font.bold: true
                    color: rowItem.entry.theme === themeName ? highlight : ink
                }
                Row {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 4
                    Repeater {
                        model: ["red", "yellow", "green", "cyan", "blue", "magenta"]
                        Rectangle {
                            width: parent.width / 6
                            height: 4
                            color: parent.parent.hues[modelData] || parent.parent.hues["color" + (index + 1)] || line
                        }
                    }
                }
            }
            Txt {
                text: rowItem.entry.count + (rowItem.entry.theme === themeName ? " · active" : "")
                color: subtle
            }
            Item {
                Layout.fillWidth: true
            }
        }
        // A section: Original, Saved, or how long ago a draft was made.
        // Its orphans are suggested for deletion.
        RowLayout {
            objectName: rowItem.entry.header === "section" ? "section-" + rowItem.entry.title : ""
            visible: rowItem.entry.header === "section"
            anchors.fill: parent
            anchors.leftMargin: 3
            anchors.rightMargin: 3
            anchors.topMargin: 4
            spacing: 6
            clip: true
            // A tile too small for the long labels keeps to the essentials.
            // Tiles are made wide enough for their header (see rowsFor), so
            // the title elides only in a library narrower than it.
            readonly property bool narrow: rowItem.entry.narrow !== undefined ? rowItem.entry.narrow : rowItem.width < 460
            Txt {
                text: rowItem.entry.title || ""
                font.bold: true
                color: rowItem.entry.kind === "draft" ? ink : subtle
                // Whole pixels: a layout rounding 62.4 down to 62 would elide it.
                Layout.fillWidth: true
                Layout.preferredWidth: Math.ceil(implicitWidth)
                Layout.maximumWidth: Math.ceil(implicitWidth)
                Layout.minimumWidth: Math.min(implicitWidth, 24)
            }
            // The count, unless they are all orphans and the next says so.
            Txt {
                readonly property int orphanCount: (rowItem.entry.orphans || []).length
                visible: orphanCount < (rowItem.entry.count || 0)
                text: (rowItem.entry.count || 0) + (rowItem.entry.kind === "shipped" ? " · locked" : orphanCount ? " ·" : "")
                color: subtle
                Layout.preferredWidth: Math.ceil(implicitWidth)
            }
            Txt {
                visible: (rowItem.entry.orphans || []).length > 0
                text: (rowItem.entry.orphans || []).length + (parent.narrow ? " orphaned" : " orphaned · suggested for deletion")
                color: subtle
                Layout.preferredWidth: Math.ceil(implicitWidth)
            }
            Item {
                Layout.fillWidth: true
            }
            Btn {
                objectName: "fold-" + (rowItem.entry.key || "")
                visible: !!rowItem.entry.wraps
                implicitHeight: 22
                text: rowItem.entry.hidden ? "+" + rowItem.entry.hidden + " more" : "Less"
                onClicked: toggleSection(rowItem.entry.key)
            }
        }
        Row {
            visible: !!rowItem.entry.cells
            Repeater {
                model: rowItem.entry.cells || []
                delegate: Item {
                    width: rowItem.cellWidth
                    height: 94
                    property int imageIndex: typeof modelData === "number" ? modelData : modelData.items[0]
                    // Joined to the next cell, kebab-style: one set, or one
                    // background's versions. Above the next cell, so the
                    // dash shows across the gap. Grey until one of them is
                    // selected; then the dash and its relatives light up.
                    readonly property bool linked: typeof modelData === "number" && !!(rowItem.entry.links || {})[imageIndex]
                                                   && index < (rowItem.entry.cells || []).length - 1
                    readonly property bool related: typeof modelData === "number" && relatives.includes(imageIndex)
                    readonly property bool lit: imageIndex === selected || related
                    z: linked ? 1 : 0
                    Rectangle {
                        objectName: "link-" + imageIndex
                        visible: parent.linked
                        z: 2
                        x: parent.width - 9
                        anchors.verticalCenter: parent.verticalCenter
                        width: 18
                        height: 2
                        color: parent.lit ? highlight : line
                        opacity: parent.lit ? 1 : .6
                    }
                    readonly property bool isPicked: typeof modelData === "number" && picked.includes(imageIndex)
                    Rectangle {
                        visible: imageIndex >= 0
                        anchors.fill: parent
                        anchors.margins: 3
                        color: isPicked ? Qt.alpha(highlight, .18) : panel
                        // Relatives of the selection get a fainter frame.
                        border.color: selected === imageIndex || isPicked ? highlight : parent.related ? Qt.alpha(highlight, .45) : "transparent"
                        border.width: 2
                        Art {
                            id: thumb
                            objectName: "thumb-" + imageIndex
                            art: imageIndex
                            // Orphans are faded: suggested for deletion.
                            opacity: filter !== 3 && orphaned(imageIndex) && !isPicked ? .6 : 1
                            x: 4
                            y: 4
                            width: parent.width - 8
                            height: parent.height - 8
                            fillMode: Image.PreserveAspectFit
                            Lock {
                                objectName: "lock-" + imageIndex
                                visible: filter !== 3 && thumb.status === Image.Ready && kind(imageIndex) === "shipped"
                                x: Math.max(0, thumb.width - thumb.paintedWidth) / 2 + 4
                                y: Math.max(0, thumb.height - thumb.paintedHeight) / 2 + 4
                                id: lock
                                readonly property bool hovered: visible && touch.containsMouse && touch.mouseX >= x && touch.mouseX <= x + width
                                                                && touch.mouseY >= y && touch.mouseY <= y + height
                            }
                            MouseArea {
                                id: touch
                                anchors.fill: parent
                                hoverEnabled: true
                                // Dragging carries a copy (ghost) at window level, so the
                                // thumbnail stays in its cell and the gallery doesn't scroll.
                                preventStealing: true
                                property point origin
                                property bool dragged: false
                                onPressed: mouse => {
                                    origin = Qt.point(mouse.x, mouse.y);
                                    dragged = false;
                                }
                                onPositionChanged: mouse => {
                                    if (!pressed || filter === 3)
                                        return;
                                    if (!dragged && Math.hypot(mouse.x - origin.x, mouse.y - origin.y) < Qt.styleHints.startDragDistance)
                                        return;
                                    // The displays are the drop targets, so they come into view.
                                    if (!dragged && !compact) {
                                        view = 0;
                                        expanded = false;
                                    }
                                    dragged = true;
                                    const p = mapToItem(win.contentItem, mouse.x, mouse.y);
                                    ghost.art = imageIndex;
                                    ghost.x = p.x - ghost.width / 2;
                                    ghost.y = p.y - ghost.height / 2;
                                    ghost.Drag.active = true;
                                }
                                onReleased: mouse => {
                                    // The references take a drop by where it lands, so
                                    // it can't miss on the way through the controls.
                                    // Staging or adding a reference can move this cell to another row
                                    // and end this delegate, so hold on to what comes after.
                                    const g = ghost, art = imageIndex;
                                    const p = mapToItem(win.contentItem, mouse.x, mouse.y);
                                    if (g.Drag.active && overReferences(p.x, p.y)) {
                                        g.Drag.cancel();
                                        addReference(art);
                                    } else if (g.Drag.active) {
                                        g.Drag.drop();
                                    }
                                    g.Drag.active = false;
                                }
                                onCanceled: {
                                    ghost.Drag.active = false;
                                    dragged = false;
                                }
                                onClicked: mouse => {
                                    if (dragged)
                                        return;
                                    // Ctrl+click picks one more, Shift+click a run.
                                    if (filter !== 3 && (mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) {
                                        pick(imageIndex, mouse.modifiers);
                                        return;
                                    }
                                    picked = [];
                                    pickAnchor = imageIndex;
                                    if (filter === 3) {
                                        staged = modelData.items.slice();
                                        if (modelData.theme && themes.indexOf(modelData.theme) >= 0)
                                            themeIndex = themes.indexOf(modelData.theme);
                                        view = 0;
                                    } else {
                                        // Picking a main in step 1: a second click clears it.
                                        if (companionStep === 1)
                                            setCompanionPick(companionPick === imageIndex ? -1 : imageIndex);
                                        choose(imageIndex);
                                        view = 1;
                                    }
                                    expanded = false;
                                    page = 0;
                                }
                                // A set's first click already staged all of it; the second
                                // click must not put its first image on the selected display.
                                onDoubleClicked: {
                                    if (filter !== 3)
                                        assign(imageIndex, target);
                                }
                                ToolTip.visible: containsMouse && !thumb.Drag.active
                                // One tooltip is shared by every item, so the padlock's
                                // words come from here, and only over the padlock.
                                ToolTip.text: lock.hovered ? "Shipped with the theme · locked"
                                              : filter === 3 && modelData.theme ? modelData.name + " · " + modelData.theme : label(imageIndex)
                            }
                        }
                        // A saved set's Delete, in the corner, asks first.
                        Rectangle {
                            objectName: "delete-set-" + (filter === 3 ? modelData.name : "")
                            visible: filter === 3 && live && (touch.containsMouse || removeSet.containsMouse)
                            anchors.top: parent.top
                            anchors.right: parent.right
                            anchors.margins: 6
                            width: deleteLabel.implicitWidth + 12
                            height: 20
                            color: removeSet.containsMouse ? ink : "#c0000000"
                            Txt {
                                id: deleteLabel
                                anchors.centerIn: parent
                                text: "Delete"
                                color: removeSet.containsMouse ? bg : "#e8e8e8"
                            }
                            MouseArea {
                                id: removeSet
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: deleteSet(modelData)
                            }
                        }
                        // A check in the corner picks it, for Trash.
                        Rectangle {
                            objectName: "pick-" + imageIndex
                            visible: filter !== 3 && (isPicked || touch.containsMouse || check.containsMouse || picked.length > 0)
                            anchors.top: parent.top
                            anchors.right: parent.right
                            anchors.margins: 6
                            width: 18
                            height: 18
                            color: isPicked ? highlight : "#c0000000"
                            border.color: isPicked ? highlight : "#e8e8e8"
                            border.width: 1
                            Txt {
                                anchors.centerIn: parent
                                visible: isPicked
                                text: "✓"
                                color: bg
                                font.bold: true
                            }
                            MouseArea {
                                id: check
                                anchors.fill: parent
                                anchors.margins: -4
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: mouse => pick(imageIndex, mouse.modifiers)
                            }
                        }
                        Rectangle {
                            visible: filter === 3 || favorites.includes(imageIndex)
                            anchors.bottom: parent.bottom
                            anchors.left: parent.left
                            height: 23
                            width: caption.width + 10
                            color: "#cc151515"
                            Txt {
                                id: caption
                                anchors.centerIn: parent
                                color: "white"
                                text: typeof modelData === "number" ? "★" : modelData.name
                            }
                        }
                    }
                }
            }
        }
    }
    component Rule: Rectangle {
        color: line
        Layout.fillWidth: true
        implicitHeight: 1
    }
    component Section: Txt {
        font.pixelSize: 12
        color: subtle
        font.bold: true
        Layout.fillWidth: true
    }
    Rectangle {
        id: dashboard
        anchors.fill: parent
        color: bg
        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                spacing: 12
                Layout.preferredHeight: 62
                // Draw the terminal as a glyph on a three-pixel pitch at toolbar size.
                Item {
                    id: mark
                    visible: win.width > 550
                    Layout.preferredWidth: 57
                    Layout.preferredHeight: 48
                    property int variant: 1
                    // The CRT sits left of a broad faceplate. The last four rows
                    // step out toward the viewer to form the keyboard deck.
                    readonly property var rows: [".###############...", "s#...........####..", "s#.bbbbbbbbb.####..", "s#.bbbbbbbyy.####..", "s#.bbbbbyyyy.####..", "s#.bbyyyyyyr.####..", "s#.yyyyyyrrr.####..", "s#.yyyrrrrrr.####..", "s#.rrrrrrrrr.#..#..", "s#...........####..", ".################..", ".s..............s..", ".s.k.k.k.k.k.kkk.#.", ".s..k.k.k.k..kkk.#.", "..s...kkkkk...kk..#", "..#################"]
                    readonly property int columns: rows[0].length
                    readonly property var hues: ({
                            "#": "#f2d9b2",
                            k: "#dec5a5",
                            s: "#ad886e",
                            b: "#60c7de",
                            y: "#ffdf60",
                            r: "#fc8063"
                        })
                    // On light themes the beige body washes out, so the frame
                    // turns to warm browns and the screen colors deepen.
                    readonly property var lightHues: ({
                            "#": "#a47c58",
                            k: "#9a7350",
                            s: "#6b4f3c",
                            b: "#2b9cc0",
                            y: "#e2b21c",
                            r: "#e25a3c"
                        })
                    readonly property bool light: bg.hslLightness > .5
                    Repeater {
                        model: mark.rows.length * mark.columns
                        Rectangle {
                            required property int index
                            readonly property string pixel: mark.rows[Math.floor(index / mark.columns)][index % mark.columns]
                            visible: pixel !== "." && (mark.variant === 1 || "#syk".includes(pixel))
                            x: (index % mark.columns) * 3
                            y: Math.floor(index / mark.columns) * 3
                            width: pixel === "k" ? 2 : 2.55
                            height: width
                            radius: 1
                            color: mark.variant === 1 ? (mark.light ? mark.lightHues : mark.hues)[pixel] || ink : ink
                            opacity: pixel === "s" ? .62 : 1
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        hoverEnabled: true
                        ToolTip.visible: containsMouse
                        ToolTip.text: "Click to compare logo styles"
                        onClicked: mark.variant = (mark.variant + 1) % 2
                    }
                }
                Txt {
                    text: "oma easel"
                    font.family: logo.name
                    font.pixelSize: 27
                    visible: win.width > 550
                }
                Txt {
                    text: "Theme"
                    color: subtle
                    Layout.leftMargin: 6
                    visible: win.width > 640
                }
                Pick {
                    id: themePick
                    Accessible.name: "Theme"
                    model: themes.map(t => t.replace(/-/g, " "))
                    currentIndex: themeIndex
                    Layout.preferredWidth: 205
                    Layout.minimumWidth: 100
                    bottomPadding: 6
                    onActivated: i => {
                        themeIndex = i;
                        filter = 1;
                        if (making)
                            studio.loadTheme(themes[i]);
                    }
                    // The theme's hues as a 6px bar along the bottom edge, so
                    // the preview fits at every width.
                    Row {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 6
                        Repeater {
                            model: ["red", "yellow", "green", "cyan", "blue", "magenta"]
                            Rectangle {
                                width: themePick.width / 6
                                height: 6
                                color: colors[modelData] || colors["color" + (index + 1)] || accent
                            }
                        }
                    }
                }
                Item {
                    Layout.fillWidth: true
                }
                Txt {
                    text: "Prototype"
                    color: subtle
                    visible: !live && win.width > 960
                }
                Btn {
                    visible: win.width > 860
                    text: "F1 Keys"
                    onClicked: keys.open()
                }
                Btn {
                    leftPadding: queued ? 30 : 9
                    implicitWidth: contentItem.implicitWidth + leftPadding + 11
                    GenerationSpinner {
                        clock: generationClock
                        ink: highlight
                        x: 5
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    text: (win.width < 480 ? "Q " : "Queue · ") + queued
                    onClicked: queue.open()
                }
                Btn {
                    text: win.width < 740 ? "⚙" : "Settings"
                    onClicked: settings.open()
                }
            }
            Rule {}
            RowLayout {
                visible: compact
                Layout.alignment: Qt.AlignHCenter
                Repeater {
                    model: ["Canvas", "Studio", "Library"]
                    Btn {
                        text: modelData
                        active: page === index
                        onClicked: page = index
                    }
                }
            }
            RowLayout {
                Layout.fillHeight: true
                Layout.fillWidth: true
                spacing: 0
                ColumnLayout {
                    visible: !compact || page === 1
                    Layout.fillWidth: compact
                    Layout.preferredWidth: win.width > 1200 ? 356 : 316
                    Layout.fillHeight: true
                    Layout.margins: 17
                    spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Repeater {
                            model: ["Create", "Remix", "Companion"]
                            Btn {
                                Layout.fillWidth: true
                                text: modelData
                                active: mode === index
                                onClicked: changeMode(index)
                            }
                        }
                    }
                    Rule {}
                    // Create / Remix / Companion and Generate stay together;
                    // the controls scroll when Image Details needs the room.
                    ScrollView {
                        id: controls
                        ScrollBar.vertical: SquareBar {}
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        // Open details come first; the controls get what's left.
                        Layout.preferredHeight: inspect ? Math.min(controlsColumn.implicitHeight, 96) : controlsColumn.implicitHeight
                        Layout.maximumHeight: controlsColumn.implicitHeight
                        Layout.verticalStretchFactor: 1000
                        Layout.minimumHeight: Math.min(controlsColumn.implicitHeight, 96)
                        contentWidth: availableWidth
                        clip: true
                        ColumnLayout {
                            id: controlsColumn
                            width: controls.availableWidth
                            spacing: 12
                            Art {
                                visible: mode !== 0 && companionStep !== 2
                                Layout.fillWidth: true
                                Layout.preferredHeight: 120
                                art: sourceArt
                                fillMode: Image.PreserveAspectFit
                            }
                            Section {
                                visible: mode !== 0 && companionStep !== 2
                                text: label(sourceArt)
                            }
                            Pick {
                                id: relations
                                visible: mode === 2 && companionStep !== 2
                                Layout.fillWidth: true
                                model: relationNames
                                currentIndex: relationship
                                onActivated: i => relationship = i
                            }
                            RowLayout {
                                visible: companionStep !== 2
                                Layout.fillWidth: true
                                Section {
                                    text: companionOutput && mode === 0 ? "Main image" : mode === 0 ? "Scene" : "Direction"
                                }
                                Btn {
                                    id: surprise
                                    text: "Surprise me"
                                    onClicked: {
                                        let ideas = ["A glass observatory above a sea of clouds at dusk", "Wind through tall reeds on the Maine coast, woodblock print", "A midnight train crossing a snow-covered valley"];
                                        scene.text = ideas[(ideas.indexOf(scene.text) + 1) % ideas.length];
                                    }
                                }
                            }
                            TextArea {
                                visible: companionStep !== 2
                                id: scene
                                objectName: "sceneField"
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.min(240, Math.max(122, win.height - 810))
                                color: ink
                                placeholderTextColor: subtle
                                wrapMode: TextEdit.Wrap
                                padding: 12
                                placeholderText: mode === 0 ? "Describe a scene…" : "Optional changes…"
                                // Tab moves on to the controls below instead of typing
                                // a tab; Shift+Tab goes back.
                                Keys.onTabPressed: event => {
                                    nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason);
                                    event.accepted = true;
                                }
                                Keys.onBacktabPressed: event => {
                                    nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason);
                                    event.accepted = true;
                                }
                                background: Rectangle {
                                    color: panel
                                    border.color: scene.activeFocus ? highlight : line
                                }
                            }
                            RowLayout {
                                visible: companionStep !== 2 && !companionOptions
                                Layout.fillWidth: true
                                Section {
                                    text: "References"
                                }
                                Btn {
                                    text: refs.includes(selected) ? "Remove selected" : "+ Selected"
                                    objectName: "add-selected-reference"
                                    onClicked: refs = listToggle(refs, selected)
                                }
                            }
                            Flow {
                                visible: companionStep !== 2 && !companionOptions
                                Layout.fillWidth: true
                                spacing: 6
                                Repeater {
                                    model: refs
                                    Art {
                                        width: 64
                                        height: 48
                                        art: modelData
                                        MouseArea {
                                            anchors.fill: parent
                                            onClicked: refs = listToggle(refs, modelData)
                                        }
                                    }
                                }
                                // Takes art dragged from the Background Library or
                                // from the file manager; a click picks files.
                                Rectangle {
                                    id: referenceZone
                                    width: refs.length ? 64 : parent.width
                                    height: 48
                                    color: referenceDrop.containsDrag ? Qt.alpha(highlight, .15) : panel
                                    border.color: referenceDrop.containsDrag || referenceHover.containsMouse ? highlight : line
                                    Txt {
                                        anchors.centerIn: parent
                                        text: refs.length ? "+" : "Add reference art"
                                        color: referenceDrop.containsDrag ? ink : subtle
                                    }
                                    DropArea {
                                        id: referenceDrop
                                        objectName: "reference-drop"
                                        anchors.fill: parent
                                        onEntered: d => {
                                            if (d.hasUrls)
                                                d.accept(Qt.CopyAction);
                                        }
                                        onDropped: d => {
                                            if (d.hasUrls) {
                                                addReferenceFiles(d.urls);
                                                d.accept(Qt.CopyAction);
                                            } else if (d.source && d.source.art !== undefined) {
                                                addReference(d.source.art);
                                            }
                                        }
                                    }
                                    MouseArea {
                                        id: referenceHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        ToolTip.visible: containsMouse
                                        ToolTip.delay: 600
                                        ToolTip.text: "Drag art here from the Background Library or your file manager, or click to pick files"
                                        onClicked: referencePicker.open()
                                    }
                                }
                            }
                            Rule {
                                visible: companionStep !== 2 && !companionOptions
                            }
                            RowLayout {
                                visible: companionStep !== 2 && !companionOptions
                                Layout.fillWidth: true
                                Section {
                                    text: "Theme influence"
                                }
                                Txt {
                                    text: Math.round(influence.value * 100) + "%"
                                    color: subtle
                                }
                            }
                            Slider {
                                visible: companionStep !== 2 && !companionOptions
                                id: influence
                                value: .8
                                Layout.fillWidth: true
                                implicitHeight: 22
                                padding: 0
                                background: Rectangle {
                                    y: Math.round((influence.height - height) / 2)
                                    width: influence.width
                                    height: 3
                                    color: line
                                    Rectangle {
                                        width: influence.visualPosition * parent.width
                                        height: parent.height
                                        color: highlight
                                    }
                                }
                                handle: Rectangle {
                                    x: Math.round(influence.visualPosition * (influence.width - width))
                                    y: Math.round((influence.height - height) / 2)
                                    width: 8
                                    height: 16
                                    color: influence.pressed || influence.visualFocus ? ink : highlight
                                }
                            }
                            Section {
                                text: "Output"
                            }
                            Pick {
                                objectName: "output-pick"
                                Layout.fillWidth: true
                                // The last entry makes a companion set across the screens.
                                model: screens.map(m => m.name + "   " + Math.round(m.w) + " × " + Math.round(m.h)).concat(screens.length > 1 ? ["Companion set · " + screens.length + " screens"] : [])
                                currentIndex: companionOutput ? screens.length : target
                                onActivated: i => chooseOutput(i)
                            }
                            // Companion set: where the main goes, then the main
                            // itself, then a prompt for each other screen.
                            ColumnLayout {
                                id: companionPanel
                                objectName: "companion-panel"
                                visible: companionOutput && !!companionFlow
                                readonly property string stage: companionFlow ? companionFlow.stage : ""
                                Layout.fillWidth: true
                                spacing: 8
                                // Where the flow is: 1 options, 2 the main, 3 companions.
                                RowLayout {
                                    objectName: "companion-steps"
                                    Layout.fillWidth: true
                                    spacing: 4
                                    // One line each, on one baseline, every bar level.
                                    Repeater {
                                        model: ["Main", "Companions"]
                                        Item {
                                            required property string modelData
                                            required property int index
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 1
                                            implicitHeight: 26
                                            objectName: "companion-step-" + (index + 1)
                                            // A finished step can be gone back to.
                                            readonly property bool reachable: companionStep > index + 1 && companionPanel.stage !== "making"
                                            MouseArea {
                                                id: stepTouch
                                                anchors.fill: parent
                                                enabled: parent.reachable
                                                hoverEnabled: true
                                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                                ToolTip.visible: enabled && containsMouse
                                                ToolTip.delay: 500
                                                ToolTip.text: "Back to the main: pick another option, or make new ones"
                                                onClicked: companionGoTo(parent.index + 1)
                                            }
                                            Txt {
                                                anchors.left: parent.left
                                                anchors.right: parent.right
                                                anchors.verticalCenter: parent.verticalCenter
                                                anchors.verticalCenterOffset: -2
                                                horizontalAlignment: Text.AlignHCenter
                                                elide: Text.ElideRight
                                                font.pixelSize: 11
                                                font.bold: companionStep === parent.index + 1
                                                color: companionStep === parent.index + 1 || stepTouch.containsMouse && parent.reachable ? highlight : companionStep > parent.index + 1 ? ink : subtle
                                                font.underline: stepTouch.containsMouse && parent.reachable
                                                // A done step's tick takes the place of its number.
                                                text: (companionStep > parent.index + 1 ? "✓" : parent.index + 1) + " " + parent.modelData
                                            }
                                            Rectangle {
                                                anchors.bottom: parent.bottom
                                                width: parent.width
                                                height: 2
                                                color: companionStep === parent.index + 1 ? highlight : line
                                            }
                                        }
                                    }
                                }
                                Item {
                                    implicitHeight: 2
                                }
                                RowLayout {
                                    visible: companionStep === 1
                                    Layout.fillWidth: true
                                    Txt {
                                        text: "Main goes on"
                                        color: subtle
                                    }
                                    Pick {
                                        objectName: "companion-main-screen"
                                        Layout.fillWidth: true
                                        model: screens.map(m => m.name + "   " + Math.round(m.w) + " × " + Math.round(m.h))
                                        currentIndex: target
                                        onActivated: i => {
                                            target = i;
                                            companionFlow = Object.assign({}, companionFlow, {screen: i});
                                        }
                                    }
                                }
                                Txt {
                                    objectName: "companion-guide"
                                    visible: companionStep === 1
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    text: companionOptions
                                          ? "Step 1 of 2: Click “Make main” on the option you like best (on the right). It goes on " + screens[target].name + "; then you describe the companion for " + companionSlots(target).map(slotScreens).join(" and ") + "."
                                          : "Step 1 of 2: Describe the main image in the box above and press Generate options. They appear on the right, sized for " + screens[target].name + "."
                                }
                                // Any library image can be the main too.
                                Txt {
                                    visible: companionStep === 1
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    color: subtle
                                    font.pixelSize: 12
                                    text: companionPick < 0 ? "Or use one you already have: click it in the Background Library." : "Or use the one you picked from the library (click it again, × or Esc to clear):"
                                }
                                RowLayout {
                                    objectName: "companion-pick"
                                    visible: companionPick >= 0
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Art {
                                        Layout.preferredWidth: 64
                                        Layout.preferredHeight: 40
                                        art: Math.max(0, companionPick)
                                        Btn {
                                            objectName: "clear-pick"
                                            anchors.top: parent.top
                                            anchors.right: parent.right
                                            implicitWidth: 18
                                            implicitHeight: 18
                                            leftPadding: 0
                                            rightPadding: 0
                                            text: "×"
                                            ToolTip.visible: hovered
                                            ToolTip.text: "Clear"
                                            background: Rectangle {
                                                color: bg
                                                border.color: line
                                            }
                                            onClicked: setCompanionPick(-1)
                                        }
                                    }
                                    Btn {
                                        objectName: "use-as-main"
                                        Layout.fillWidth: true
                                        text: companionPick >= 0 ? "Make “" + label(companionPick) + "” the main" : ""
                                        onClicked: useAsMain(companionPick)
                                    }
                                }
                                Txt {
                                    visible: companionStep === 2
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    text: companionPanel.stage === "making"
                                          ? "Making the companions. They're saved with the main as a set when they're done."
                                          : "Step 2 of 2: Describe what " + companionSlots(companionFlow ? companionFlow.screen : target).map(slotScreens).join(" and ") + " should show (it starts as the main's scene), then press Generate companions."
                                }
                                // The main, once chosen.
                                RowLayout {
                                    objectName: "companion-main"
                                    visible: companionStep === 2
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Art {
                                        Layout.preferredWidth: 96
                                        Layout.preferredHeight: 60
                                        art: companionFlow && companionFlow.main >= 0 ? companionFlow.main : selected
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Txt {
                                            Layout.fillWidth: true
                                            font.bold: true
                                            text: companionFlow && companionFlow.main >= 0 ? "Main: " + screens[companionFlow.screen].name : ""
                                        }
                                        Txt {
                                            Layout.fillWidth: true
                                            elide: Text.ElideRight
                                            color: subtle
                                            font.pixelSize: 12
                                            text: companionFlow && companionFlow.main >= 0 ? label(companionFlow.main) : ""
                                        }
                                    }
                                    ColumnLayout {
                                        spacing: 0
                                        Btn {
                                            objectName: "change-main"
                                            visible: companionPanel.stage === "prompts"
                                            text: "Change main"
                                            onClicked: companionBack()
                                        }
                                        Btn {
                                            objectName: "start-over"
                                            visible: companionPanel.stage === "prompts"
                                            text: "Start over"
                                            onClicked: companionRestart()
                                        }
                                    }
                                }
                                Repeater {
                                    model: companionPanel.stage === "prompts" || companionPanel.stage === "making" ? companionFlow.slots : []
                                    ColumnLayout {
                                        required property var modelData
                                        required property int index
                                        Layout.fillWidth: true
                                        spacing: 4
                                        Txt {
                                            text: "Companion · " + slotScreens(modelData.screen) + "   " + Math.round(screens[modelData.screen].w) + " × " + Math.round(screens[modelData.screen].h)
                                            color: subtle
                                        }
                                        // The Companion panel's choices, for this screen.
                                        Pick {
                                            objectName: "companion-relation-" + index
                                            Layout.fillWidth: true
                                            enabled: companionPanel.stage === "prompts"
                                            model: relationNames
                                            currentIndex: modelData.relation || 0
                                            onActivated: i => {
                                                if (companionFlow && companionFlow.slots[index])
                                                    companionFlow.slots[index].relation = i;
                                            }
                                        }
                                        TextArea {
                                            id: slotScene
                                            objectName: "companion-scene-" + index
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 70
                                            readOnly: companionPanel.stage !== "prompts"
                                            color: ink
                                            placeholderTextColor: subtle
                                            wrapMode: TextEdit.Wrap
                                            padding: 8
                                            placeholderText: "Describe this screen's companion…"
                                            text: modelData.scene
                                            // The slot keeps what is typed; the list isn't
                                            // replaced, so the field isn't reset.
                                            onTextChanged: if (companionFlow && companionFlow.slots[index]) companionFlow.slots[index].scene = text
                                            background: Rectangle {
                                                color: panel
                                                border.color: slotScene.activeFocus ? highlight : line
                                            }
                                        }
                                    }
                                }
                            }
                            RowLayout {
                                visible: !(companionOutput && companionFlow && companionFlow.stage !== "main")
                                Layout.fillWidth: true
                                Section {
                                    text: companionOutput ? "Main options" : "Images"
                                }
                                Repeater {
                                    model: 4
                                    Btn {
                                        objectName: "count-" + (index + 1)
                                        text: index + 1
                                        active: count === index + 1
                                        onClicked: count = index + 1
                                    }
                                }
                            }
                            Btn {
                                text: advanced ? "− Advanced" : "+ Advanced"
                                onClicked: advanced = !advanced
                            }
                            Pick {
                                visible: advanced
                                Layout.fillWidth: true
                                model: ["High quality", "Medium quality", "Draft"]
                            }
                            Txt {
                                visible: advanced && !(making && studio.manualPrompt)
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                text: making ? themeName + " · " + studio.backendLabel + " · " + screens[target].name : "Sample only · " + themeName + " · " + scene.text
                            }
                            TextArea {
                                visible: making && advanced && studio.manualPrompt !== ""
                                Layout.fillWidth: true
                                readOnly: true
                                wrapMode: TextEdit.Wrap
                                color: ink
                                text: making ? studio.manualPrompt : ""
                                background: Rectangle {
                                    color: panel
                                    border.color: line
                                }
                            }
                            RowLayout {
                                visible: making && advanced && studio.manualPrompt !== ""
                                Btn {
                                    text: "Copy prompt"
                                    onClicked: studio.copyPrompt()
                                }
                                Btn {
                                    text: "Import result"
                                    onClicked: picker.open()
                                }
                            }
                        }
                    }
                    Btn {
                        Layout.fillWidth: true
                        implicitHeight: 38
                        primary: true
                        text: companionOutput && companionFlow && companionFlow.stage !== "main" ? "Generate companions · " + companionFlow.slots.length + "    Ctrl ↵" : (companionOutput ? "Generate options" : mode === 2 ? "Generate companion" : "Generate") + " · " + count + "    Ctrl ↵"
                        onClicked: generate()
                    }
                    Txt {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.maximumWidth: parent.width
                        text: !making ? "Local samples · no API calls" : studio.manual ? "Manual · paste the prompt into any image platform" : "Making images with " + studio.backendLabel
                        font.pixelSize: 11
                        color: subtle
                    }
                    Item {
                        Layout.fillHeight: true
                        Layout.verticalStretchFactor: 1
                    }
                    // Image Details for the selected image, pinned to the bottom:
                    // its name and actions, then where it came from. Opened, it
                    // grows upward to fit everything else, up to Generate.
                    Rectangle {
                        objectName: "details-panel"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: detailsRows.implicitHeight + 12
                        Layout.maximumHeight: detailsRows.implicitHeight + 12
                        Layout.minimumHeight: Math.min(detailsRows.implicitHeight + 12, detailsHead.implicitHeight + 12 + (inspect ? 80 : 0))
                        color: panel
                        border.color: line
                        border.width: 1
                        ColumnLayout {
                            id: detailsRows
                            anchors.fill: parent
                            anchors.margins: 6
                            anchors.leftMargin: 4
                            spacing: 2
                            RowLayout {
                                id: detailsHead
                                Layout.fillWidth: true
                                spacing: 4
                                Btn {
                                    text: favorites.includes(selected) ? "★" : "☆"
                                    objectName: "details-star"
                                    onClicked: favorites = listToggle(favorites, selected)
                                }
                                Txt {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    text: label(selected)
                                    elide: Text.ElideRight
                                }
                                Btn {
                                    visible: trashable
                                    text: "Trash"
                                    onClicked: trashSelected()
                                }
                                Btn {
                                    objectName: "details-toggle"
                                    text: (inspect ? "▾ " : "▸ ") + "Details"
                                    active: inspect
                                    onClicked: inspect = !inspect
                                }
                            }
                            RowLayout {
                                // Opened, the full details below say it all.
                                visible: !inspect
                                Layout.fillWidth: true
                                Layout.leftMargin: 9
                                Layout.rightMargin: 6
                                Layout.preferredHeight: 22
                                spacing: 7
                                Badge {
                                    visible: byEasel(selected)
                                    size: 18
                                }
                                Lock {
                                    visible: kind(selected) === "shipped"
                                }
                                Txt {
                                    objectName: "details-origin"
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    text: provenance(selected)
                                    color: subtle
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                    ToolTip.visible: originHover.containsMouse && truncated
                                    ToolTip.text: text
                                    MouseArea {
                                        id: originHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.NoButton
                                    }
                                }
                            }
                            ScrollView {
                                id: detailsMore
                                ScrollBar.vertical: SquareBar {}
                                objectName: "details-more"
                                visible: inspect
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.preferredHeight: moreColumn.implicitHeight
                                Layout.leftMargin: 9
                                Layout.rightMargin: 6
                                Layout.topMargin: 6
                                contentWidth: availableWidth
                                clip: true
                                ColumnLayout {
                                    id: moreColumn
                                    width: detailsMore.availableWidth
                                    spacing: 10
                                    Art {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 120
                                        art: selected
                                        fillMode: Image.PreserveAspectFit
                                    }
                                    // Image Details: the name (editable unless the
                                    // theme shipped it), then the file it lives in.
                                    TextField {
                                        id: imageName
                                        objectName: "image-name"
                                        Layout.fillWidth: true
                                        readOnly: !renamable(selected)
                                        text: label(selected)
                                        font.bold: true
                                        color: ink
                                        selectByMouse: true
                                        // Flush with the lines below until it's being edited.
                                        leftPadding: activeFocus ? 6 : 0
                                        ToolTip.visible: hovered && !activeFocus
                                        ToolTip.delay: 600
                                        ToolTip.text: readOnly ? "Shipped with the theme · locked" : "Click to rename · Enter to save"
                                        background: Rectangle {
                                            color: imageName.activeFocus ? panel : "transparent"
                                            border.color: imageName.activeFocus ? highlight : imageName.hovered && !imageName.readOnly ? line : "transparent"
                                        }
                                        onAccepted: {
                                            renameImage(selected, text);
                                            text = Qt.binding(() => label(selected));
                                            work.forceActiveFocus();
                                        }
                                        onActiveFocusChanged: {
                                            if (!activeFocus)
                                                text = Qt.binding(() => label(selected));
                                        }
                                        Keys.onEscapePressed: work.forceActiveFocus()
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 4
                                        Txt {
                                            objectName: "image-file"
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 1
                                            text: fileName(selected)
                                            color: subtle
                                            font.pixelSize: 12
                                            elide: Text.ElideMiddle
                                        }
                                        Btn {
                                            visible: live
                                            text: "Copy path"
                                            onClicked: {
                                                desktop.copyText(localPath(pics[selected]));
                                                notify("Copied " + localPath(pics[selected]));
                                            }
                                        }
                                        Btn {
                                            text: "Open"
                                            ToolTip.visible: hovered
                                            ToolTip.text: "Open in your image viewer"
                                            onClicked: Qt.openUrlExternally(pics[selected])
                                        }
                                    }
                                    Txt {
                                        text: (origin(selected) || "Imported") + " · " + ({shipped: "shipped with the theme", theme: "added to the theme", generated: "generated", imported: "imported"}[kind(selected)] || "")
                                        color: subtle
                                    }
                                    RowLayout {
                                        objectName: "attribution"
                                        visible: byEasel(selected)
                                        spacing: 7
                                        Badge {
                                            size: 18
                                        }
                                        Txt {
                                            Layout.fillWidth: true
                                            text: "Generated by Oma Easel" + (madeOn(selected) ? " · " + madeOn(selected) : "")
                                            color: ink
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                    Txt {
                                        visible: madeWith(selected) !== ""
                                        text: "Made with " + madeWith(selected)
                                        color: subtle
                                    }
                                    Txt {
                                        visible: kind(selected) === "shipped"
                                        text: "Locked: Oma Easel won't remove a background the theme shipped with."
                                        color: subtle
                                        wrapMode: Text.Wrap
                                        Layout.fillWidth: true
                                    }
                                    RowLayout {
                                        spacing: 4
                                        Btn {
                                            text: "Stage on " + screens[target].name
                                            onClicked: assign(selected, target)
                                        }
                                        Btn {
                                            text: "Remix"
                                            onClicked: changeMode(1)
                                        }
                                    }
                                    Item {
                                        implicitHeight: 4
                                    }
                                }
                            }
                        }
                    }
                }
                Rectangle {
                    visible: !compact
                    Layout.fillHeight: true
                    implicitWidth: 1
                    color: line
                }
                ColumnLayout {
                    id: work
                    visible: !compact || page !== 1
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 0
                    spacing: 0
                    RowLayout {
                        visible: compact ? page === 0 : !expanded
                        Layout.fillWidth: true
                        Layout.margins: 10
                        spacing: 1
                        Repeater {
                            // Compare is the latest batch, so it shows once there is one.
                            model: hasBatch ? [["Desktop", 0], ["Image", 1], ["Compare", 3]] : [["Desktop", 0], ["Image", 1]]
                            Btn {
                                text: modelData[0]
                                active: view === modelData[1]
                                onClicked: view = modelData[1]
                            }
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                    }
                    Rectangle {
                        visible: previewing
                        Layout.fillWidth: true
                        implicitHeight: 40
                        color: Qt.alpha(highlight, .14)
                        border.color: highlight
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 6
                            Txt {
                                Layout.fillWidth: true
                                text: "Previewing on the desktop · Revert or Apply"
                                color: highlight
                                font.bold: true
                            }
                            Btn {
                                text: "Revert  Ctrl R"
                                onClicked: revertPreview()
                            }
                            Btn {
                                text: "Apply"
                                primary: true
                                enabled: !applying
                                onClicked: applyStaged()
                            }
                        }
                    }
                    Rectangle {
                        id: canvas
                        visible: compact ? page === 0 : !expanded
                        color: bg.hslLightness > .5 ? "#e9e9e9" : "#101112"
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        clip: true
                        Item {
                            visible: view === 0
                            anchors.centerIn: parent
                            readonly property real factor: Math.max(.01, Math.min((canvas.width - 62) / spanW, (canvas.height - 56 - 34) / spanH))
                            width: spanW * factor
                            height: spanH * factor + 34
                            Repeater {
                                model: screens
                                Rectangle {
                                    x: (modelData.x - leftEdge) * parent.factor + 4
                                    y: (modelData.y - topEdge) * parent.factor + 4
                                    width: modelData.w * parent.factor - 8
                                    height: modelData.h * parent.factor - 8
                                    color: "#292929"
                                    border.width: 2
                                    border.color: target === index ? highlight : "#4c5052"
                                    Art {
                                        anchors.fill: parent
                                        anchors.margins: 4
                                        art: staged[index]
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            target = index;
                                            choose(staged[index]);
                                        }
                                        onDoubleClicked: view = 1
                                    }
                                    DropArea {
                                        objectName: "display-" + index
                                        anchors.fill: parent
                                        onDropped: d => assign(d.source.art, index)
                                    }
                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 12
                                        color: "#cc151719"
                                        width: tag.width + 16
                                        height: 26
                                        Txt {
                                            id: tag
                                            anchors.centerIn: parent
                                            color: "white"
                                            text: modelData.name
                                        }
                                    }
                                    ShortcutBar {
                                        anchors.top: parent.bottom
                                        anchors.topMargin: 3
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        art: staged[index]
                                        display: index
                                    }
                                }
                            }
                        }
                        Art {
                            id: single
                            visible: view === 1
                            anchors.fill: parent
                            anchors.margins: 12
                            anchors.bottomMargin: 12 + 34
                            art: selected
                            fillMode: Image.PreserveAspectFit
                        }
                        ShortcutBar {
                            visible: view === 1
                            // Under the picture itself, as wide as it's drawn.
                            x: single.x + (single.width - single.paintedWidth) / 2
                            y: single.y + (single.height + single.paintedHeight) / 2 + 3
                            width: Math.max(160, single.paintedWidth)
                            art: selected
                        }
                        Item {
                            id: split
                            visible: wiping
                            anchors.fill: parent
                            property real fraction: 0.5
                            Art {
                                anchors.fill: parent
                                art: selected
                                scale: zoom
                                fillMode: Image.PreserveAspectFit
                            }
                            Item {
                                width: parent.width * split.fraction
                                height: parent.height
                                clip: true
                                Art {
                                    width: split.width
                                    height: split.height
                                    art: wipeOther
                                    scale: zoom
                                    fillMode: Image.PreserveAspectFit
                                }
                            }
                            Rectangle {
                                x: parent.width * split.fraction
                                width: 2
                                height: parent.height
                                color: "white"
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.SplitHCursor
                                onPressed: mouse => split.fraction = mouse.x / width
                                onPositionChanged: mouse => split.fraction = Math.max(0, Math.min(1, mouse.x / width))
                            }
                        }
                        GridLayout {
                            visible: view === 3 && !wiping
                            anchors.fill: parent
                            anchors.margins: 12
                            columns: view === 3 && (making ? cells.length : pendingGrid ? jobs[0].batch.length : results.length) === 1 ? 1 : 2
                            Repeater {
                                model: pendingGrid ? jobs[0].batch.length : 0
                                Rectangle {
                                    Layout.fillHeight: true
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    Layout.preferredHeight: 1
                                    color: bg
                                    border.color: line
                                    clip: true
                                    Item {
                                        anchors.fill: parent
                                        anchors.margins: 2
                                        GenerationSkeleton {
                                            clock: generationClock
                                            ink: highlight
                                            labelWidth: caption.visible ? caption.width + 32 : 0
                                            labelHeight: caption.height + 20
                                        }
                                        Txt {
                                            id: caption
                                            anchors.centerIn: parent
                                            visible: parent.height > 56 && parent.width > implicitWidth + 32
                                            text: "Generating · " + (index + 1)
                                        }
                                    }
                                }
                            }
                            Repeater {
                                model: view === 3 && making ? cells : []
                                Rectangle {
                                    Layout.fillHeight: true
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    Layout.preferredHeight: 1
                                    color: modelData.art < 0 ? bg : "transparent"
                                    border.color: modelData.art >= 0 && selected === modelData.art ? highlight : modelData.art < 0 ? line : "transparent"
                                    clip: true
                                    GenerationSkeleton {
                                        visible: modelData.state === "pending"
                                        anchors.margins: 2
                                        clock: generationClock
                                        ink: highlight
                                        labelWidth: pendingCaption.visible ? pendingCaption.width + 32 : 0
                                        labelHeight: pendingCaption.height + 20
                                    }
                                    Txt {
                                        id: pendingCaption
                                        visible: modelData.art < 0 && parent.height > 56
                                        anchors.centerIn: parent
                                        width: Math.min(implicitWidth, parent.width - 32)
                                        wrapMode: Text.Wrap
                                        horizontalAlignment: Text.AlignHCenter
                                        text: modelData.state === "pending" ? "Generating · " + (index + 1) : "Failed · " + modelData.error
                                        color: modelData.state === "pending" ? ink : subtle
                                    }
                                    Art {
                                        id: cellArt
                                        visible: modelData.art >= 0
                                        anchors.fill: parent
                                        anchors.margins: 5
                                        art: Math.max(0, modelData.art)
                                        scale: zoom
                                        fillMode: Image.PreserveAspectFit
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        enabled: modelData.art >= 0
                                        onClicked: choose(modelData.art)
                                        onDoubleClicked: view = 1
                                    }
                                    Btn {
                                        objectName: "use-as-main-" + index
                                        visible: companionPicking && modelData.art >= 0
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        anchors.bottom: parent.bottom
                                        // On the picture, not in the letterboxing.
                                        anchors.bottomMargin: Math.max(14, (parent.height - cellArt.paintedHeight * cellArt.scale) / 2 + 14)
                                        primary: true
                                        text: "Make main"
                                        // Solid, so it reads over any picture.
                                        background: Rectangle {
                                            color: parent.down ? ink : parent.hovered ? Qt.tint(bg, Qt.alpha(highlight, .25)) : bg
                                            border.color: highlight
                                        }
                                        onClicked: useAsMain(modelData.art)
                                    }
                                }
                            }
                            Repeater {
                                model: view === 3 && !pendingGrid && !making ? results : []
                                Rectangle {
                                    Layout.fillHeight: true
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    Layout.preferredHeight: 1
                                    color: "transparent"
                                    clip: true
                                    border.color: selected === modelData ? highlight : "transparent"
                                    Art {
                                        id: sampleArt
                                        anchors.fill: parent
                                        anchors.margins: 5
                                        art: modelData
                                        scale: zoom
                                        fillMode: Image.PreserveAspectFit
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: choose(modelData)
                                        onDoubleClicked: view = 1
                                    }
                                    Btn {
                                        visible: companionPicking
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        anchors.bottom: parent.bottom
                                        anchors.bottomMargin: Math.max(14, (parent.height - sampleArt.paintedHeight * sampleArt.scale) / 2 + 14)
                                        primary: true
                                        text: "Make main"
                                        // Solid, so it reads over any picture.
                                        background: Rectangle {
                                            color: parent.down ? ink : parent.hovered ? Qt.tint(bg, Qt.alpha(highlight, .25)) : bg
                                            border.color: highlight
                                        }
                                        onClicked: useAsMain(modelData)
                                    }
                                }
                            }
                        }
                    }
                    RowLayout {
                        visible: compact ? page === 0 : !expanded
                        Layout.fillWidth: true
                        Layout.margins: 9
                        spacing: 3
                        Pick {
                            model: screens.map(s => s.name)
                            currentIndex: target
                            onActivated: i => target = i
                            Layout.preferredWidth: work.width < 440 ? 78 : 110
                        }
                        Btn {
                            enabled: !pendingGrid
                            text: view === 0 ? "Reset" : companionPicking ? "Make main" : "Stage"
                            onClicked: {
                                if (view !== 0 && companionPicking) {
                                    useAsMain(selected);
                                } else if (view === 0) {
                                    staged = applied.slice();
                                    choose(staged[target]);
                                } else
                                    assign(selected, target);
                            }
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        Btn {
                            visible: view === 3 && results.length > 1
                            text: wipe ? "Grid" : "Wipe"
                            onClicked: wipe = !wipe
                        }
                        Btn {
                            visible: view === 3 && results.length > 0
                            text: zoom + "×"
                            onClicked: zoom = zoom === 3 ? 1 : zoom + 1
                        }
                        Stage {
                            objectName: "stage-preview"
                            number: 1
                            visible: view === 0
                            text: work.width < 440 ? "View" : "Preview"
                            onClicked: previewStaged()
                        }
                        StageLink {}
                        Stage {
                            objectName: "stage-save"
                            number: 2
                            text: work.width < 500 ? "Save" : "Save set"
                            enabled: view === 0
                            visible: view === 0
                            onClicked: save.open()
                        }
                        StageLink {
                            // Apply has a border; keep clear of it.
                            Layout.rightMargin: 6
                        }
                        Stage {
                            id: applyButton
                            objectName: "stage-apply"
                            number: 3
                            text: applying ? "Applying" : "Apply"
                            visible: view === 0
                            enabled: !applying
                            primary: true
                            onClicked: applyStaged()
                        }
                    }
                    // The line above the library: drag it to give the library
                    // more height and the stage less; double-click to reset.
                    Rule {
                        objectName: "library-splitter"
                        z: 2
                        color: splitter.containsMouse || splitter.pressed ? highlight : line
                        MouseArea {
                            id: splitter
                            enabled: !compact && !expanded && !libraryHidden
                            anchors.fill: parent
                            anchors.topMargin: -5
                            anchors.bottomMargin: -5
                            hoverEnabled: true
                            cursorShape: enabled ? Qt.SizeVerCursor : Qt.ArrowCursor
                            preventStealing: true
                            property real startY
                            property real startHeight
                            onPressed: mouse => {
                                startY = mapToItem(win.contentItem, mouse.x, mouse.y).y;
                                startHeight = gallery.height;
                            }
                            onPositionChanged: mouse => {
                                if (!pressed)
                                    return;
                                const y = mapToItem(win.contentItem, mouse.x, mouse.y).y;
                                libraryHeight = startHeight + startY - y;
                            }
                            onDoubleClicked: libraryHeight = -1
                        }
                    }
                    RowLayout {
                        visible: !compact || page === 2
                        Layout.fillWidth: true
                        Layout.leftMargin: 9
                        Layout.rightMargin: 9
                        Layout.topMargin: 4
                        Layout.bottomMargin: libraryHidden ? 4 : 0
                        Btn {
                            objectName: "libraryToggle"
                            text: (compact ? "" : libraryHidden ? "▸ " : "▾ ") + "Background Library"
                            font.bold: true
                            enabled: !compact
                            onClicked: toggleLibrary()
                            ToolTip.visible: hovered && !compact
                            ToolTip.text: (libraryHidden ? "Show" : "Hide") + " the library · Ctrl+B"
                        }
                        Txt {
                            visible: libraryAutoHidden
                            text: "hidden while generating"
                            color: subtle
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                    }
                    RowLayout {
                        visible: (!compact || page === 2) && !libraryHidden
                        Layout.fillWidth: true
                        Layout.margins: 9
                        Layout.topMargin: 3
                        spacing: 1
                        // Tab order differs from the filter codes: 0 all, 1 theme,
                        // 2 stars, 3 sets, 4 results, 5 imports.
                        Repeater {
                            model: work.width > 730 ? [["Theme", 1], ["Stars", 2], ["Sets", 3], ["All", 0], ["Generated", 4], ["Imports", 5]]
                                                    : [["Theme", 1], ["Stars", 2], ["Sets", 3], ["All", 0]]
                            Btn {
                                text: modelData[0]
                                active: filter === modelData[1]
                                onClicked: filter = modelData[1]
                            }
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        TextField {
                            id: search
                            visible: work.width > 730 && filter !== 3
                            placeholderText: "Search"
                            implicitHeight: 30
                            Layout.preferredWidth: 125
                            color: ink
                            placeholderTextColor: subtle
                            background: Rectangle {
                                border.color: search.activeFocus ? highlight : line
                                color: panel
                            }
                        }
                        Txt {
                            visible: picked.length > 0 && filter !== 3
                            text: picked.length + " selected"
                            color: highlight
                            font.bold: true
                            leftPadding: 12
                            rightPadding: 4
                        }
                        // Some picks Oma Easel won't delete: it didn't make them.
                        Txt {
                            objectName: "picked-locked"
                            readonly property int locked: picked.filter(i => !canTrash(i) && !canDelete(i)).length
                            visible: picked.length > 0 && filter !== 3 && locked > 0
                            text: locked === picked.length ? "· locked, not made by Oma Easel"
                                                            : "· " + locked + " locked, not made by Oma Easel"
                            color: subtle
                        }
                        // Once picking, every orphan in view in one go.
                        Btn {
                            objectName: "pick-orphans"
                            readonly property var more: orphans.filter(i => matching.includes(i) && !picked.includes(i))
                            visible: picked.length > 0 && filter !== 3 && more.length > 0
                            text: "+ " + more.length + " orphaned"
                            ToolTip.visible: hovered
                            ToolTip.delay: 400
                            ToolTip.text: "Also select the orphans: drafts never saved to a theme, suggested for deletion"
                            onClicked: picked = [...new Set(picked.concat(more))]
                        }
                        Btn {
                            objectName: "clear-picked"
                            visible: picked.length > 0 && filter !== 3
                            text: "Clear"
                            ToolTip.visible: hovered
                            ToolTip.delay: 400
                            ToolTip.text: "Clear the selection · Esc"
                            onClicked: picked = []
                        }
                        Btn {
                            objectName: "library-trash"
                            visible: filter !== 3 && live
                            text: picked.length ? "Trash " + picked.length : "Trash"
                            enabled: canTrashTargets
                            onClicked: trashSelected()
                            ToolTip.visible: hovered
                            ToolTip.delay: 400
                            ToolTip.text: picked.length ? "Move the selected images to the trash · Shift+Delete"
                                                        : "Move " + label(selected) + " to the trash · Shift+Delete. Ctrl+click or Shift+click to select several"
                        }
                        Btn {
                            text: work.width < 800 ? "+" : "Import"
                            onClicked: picker.open()
                        }
                        Btn {
                            visible: !compact
                            text: expanded ? "Collapse" : "Expand"
                            onClicked: expanded = !expanded
                        }
                    }
                    ListView {
                        id: gallery
                        objectName: "gallery"
                        visible: (!compact || page === 2) && !libraryHidden
                        Layout.fillWidth: true
                        Layout.fillHeight: expanded || compact
                        Layout.preferredHeight: libraryHeight >= 0 ? Math.max(94, Math.min(libraryHeight, work.height - 260))
                                                : win.height > 1050 ? 94 * Math.floor(win.height * 0.42 / 94) : win.height < 760 || win.width < 1100 ? 94 : 188
                        Layout.leftMargin: 14
                        Layout.rightMargin: 14
                        clip: true
                        readonly property real cellWidth: width / columns
                        readonly property real cellHeight: 94
                        model: galleryRows
                        ScrollBar.vertical: SquareBar {}
                        Txt {
                            anchors.centerIn: parent
                            visible: gallery.count === 0
                            text: filter === 3 ? "Save a desktop to see it here" : "No matching artwork"
                            color: subtle
                        }
                        delegate: Item {
                            width: gallery.width
                            height: modelData.masonry ? Math.max(...modelData.masonry.map(c => c.height)) : rowHeight(modelData)
                            LibraryLine {
                                visible: !modelData.masonry
                                entry: modelData.masonry ? ({}) : modelData
                                width: gallery.width
                                cellWidth: gallery.cellWidth
                            }
                            // Wide: columns of rows.
                            Row {
                                spacing: blockGap
                                Repeater {
                                    model: modelData.masonry || []
                                    Column {
                                        width: blockWidth
                                        Repeater {
                                            model: modelData.rows
                                            LibraryLine {
                                                entry: modelData
                                                width: blockWidth
                                                cellWidth: blockWidth / blockCells
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Dialog {
        id: settings
        anchors.centerIn: parent
        title: making ? "Settings" : "Prototype settings"
        modal: true
        background: Rectangle {
            color: bg
            border.color: ink
        }
        standardButtons: Dialog.Close
        width: Math.min(win.width - 40, 460)
        // Global defaults; the right panel keeps only per-generation choices.
        ColumnLayout {
            width: parent.width
            spacing: 8
            CheckBox {
                visible: !making
                text: "Simulate active Omarchy plugin"
                checked: integration
                onToggled: integration = checked
            }
            Label {
                visible: !making
                text: "No changes to the system."
            }
            Section {
                visible: making
                text: "Image maker"
            }
            Pick {
                visible: making
                Layout.fillWidth: true
                model: making ? studio.backends.map(b => b.label + (b.available ? "" : " · not ready")) : []
                currentIndex: making ? studio.backends.findIndex(b => b.active) : -1
                onActivated: i => studio.chooseBackend(studio.backends[i].name)
            }
            Txt {
                visible: making
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: making ? studio.backendDetail : ""
                color: subtle
            }
            Repeater {
                model: making ? studio.backends.filter(b => b.keyed && !b.keyFromEnvironment) : []
                RowLayout {
                    Layout.fillWidth: true
                    TextField {
                        id: key
                        Layout.fillWidth: true
                        echoMode: TextInput.Password
                        placeholderText: "Key for " + modelData.label
                        color: ink
                        placeholderTextColor: subtle
                        background: Rectangle {
                            color: panel
                            border.color: key.activeFocus ? highlight : line
                        }
                    }
                    Btn {
                        text: "Save key"
                        enabled: key.text.length > 0
                        onClicked: {
                            studio.saveKey(modelData.name, key.text);
                            key.clear();
                        }
                    }
                }
            }
            RowLayout {
                readonly property var active: making ? studio.backends.find(b => b.active && b.keyed) : undefined
                visible: !!active
                Layout.fillWidth: true
                Txt {
                    text: "Model"
                    color: subtle
                }
                TextField {
                    id: modelField
                    Layout.fillWidth: true
                    text: parent.active ? parent.active.model : ""
                    placeholderText: "Model ID"
                    color: ink
                    placeholderTextColor: subtle
                    background: Rectangle {
                        color: panel
                        border.color: modelField.activeFocus ? highlight : line
                    }
                    onEditingFinished: {
                        if (!parent.active)
                            return;
                        if (parent.active.name === "gemini")
                            studio.settings.geminiModel = text;
                        else
                            studio.settings.openaiModel = text;
                        studio.refreshBackends();
                    }
                }
            }
            Rule {
                visible: making
            }
            Section {
                visible: making
                text: "Export into themes"
            }
            Txt {
                visible: making
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "Used when Apply or Save set adds artwork to a theme's backgrounds."
                color: subtle
            }
            RowLayout {
                visible: making
                Layout.fillWidth: true
                Repeater {
                    model: [["WebP", "webp"], ["JPEG", "jpeg"], ["PNG", "png"]]
                    Btn {
                        text: modelData[0]
                        active: making && studio.settings.exportFormat === modelData[1]
                        onClicked: studio.settings.exportFormat = modelData[1]
                    }
                }
                Item {
                    Layout.fillWidth: true
                }
                Txt {
                    text: "Quality"
                    color: subtle
                    visible: making && studio.settings.exportFormat !== "png"
                }
                SpinBox {
                    visible: making && studio.settings.exportFormat !== "png"
                    from: 40
                    to: 100
                    editable: true
                    value: making ? studio.settings.exportQuality : 85
                    onValueModified: studio.settings.exportQuality = value
                }
            }
            TextField {
                id: extraFolder
                visible: making
                Layout.fillWidth: true
                placeholderText: "Also copy exports to… (optional folder)"
                text: making ? studio.settings.exportFolder : ""
                color: ink
                placeholderTextColor: subtle
                onEditingFinished: studio.settings.exportFolder = text
                background: Rectangle {
                    color: panel
                    border.color: extraFolder.activeFocus ? highlight : line
                }
            }
        }
    }
    Popup {
        id: preview
        anchors.centerIn: parent
        width: win.width
        height: win.height
        modal: true
        background: Rectangle {
            color: bg.hslLightness > .5 ? "#e9e9e9" : "#101112"
        }
        contentItem: Item {
            Item {
                anchors.centerIn: parent
                readonly property real ratio: Math.min((parent.width - 20) / spanW, (parent.height - 96) / spanH)
                width: spanW * ratio
                height: spanH * ratio
                Repeater {
                    model: screens
                    Art {
                        x: (modelData.x - leftEdge) * parent.ratio + 2
                        y: (modelData.y - topEdge) * parent.ratio + 2
                        width: modelData.w * parent.ratio - 4
                        height: modelData.h * parent.ratio - 4
                        art: staged[index]
                    }
                }
            }
            Button {
                anchors.bottom: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Exit preview"
                onClicked: preview.close()
            }
        }
    }
    Dialog {
        id: save
        anchors.centerIn: parent
        objectName: "save-set"
        title: applyAfterSave ? "Save this set before applying?" : "Save desktop set"
        // A finished companion set suggests its scene as the name.
        onAboutToShow: {
            setName.text = stagedFinished() ? companionSetName(finishedSet.scene) : "Set " + (sets.length + 1);
            if (applyAfterSave) {
                standardButton(Dialog.Save).text = "Save and apply";
                standardButton(Dialog.Discard).text = "Apply without saving";
            }
        }
        onRejected: applyAfterSave = false
        onDiscarded: {
            applyAfterSave = false;
            close();
            applyStaged(true);
        }
        modal: true
        standardButtons: applyAfterSave ? Dialog.Save | Dialog.Discard | Dialog.Cancel : Dialog.Save | Dialog.Cancel
        Column {
            spacing: 6
            TextField {
                id: setName
                objectName: "set-name"
            }
            Txt {
                visible: live
                text: "Saves to " + themeName + "'s backgrounds"
                color: subtle
            }
        }
        onAccepted: {
            if (!live) {
                sets = sets.concat([
                    {
                        name: setName.text,
                        items: staged.slice()
                    }
                ]);
                return;
            }
            const applyNext = applyAfterSave;
            applyAfterSave = false;
            if (saveStaged(setName.text, stagedFinished() ? finishedSet.main : "") && applyNext)
                applyStaged(true);
        }
    }
    // Asks before anything a set depends on is deleted.
    Dialog {
        id: confirmDelete
        objectName: "confirm-delete"
        property string body: ""
        property bool offerImages: false
        property var run: null
        anchors.centerIn: parent
        width: Math.min(win.width - 40, 460)
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        background: Rectangle {
            color: bg
            border.color: ink
        }
        onAboutToShow: {
            alsoImages.checked = false;
            standardButton(Dialog.Ok).text = "Delete";
        }
        onAccepted: {
            if (run)
                run(alsoImages.checked);
            run = null;
        }
        onRejected: run = null
        ColumnLayout {
            width: parent.width
            spacing: 8
            Txt {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                elide: Text.ElideNone
                text: confirmDelete.body
            }
            CheckBox {
                id: alsoImages
                visible: confirmDelete.offerImages
                text: "Also move its images to the trash"
            }
        }
    }
    Dialog {
        id: queue
        anchors.centerIn: parent
        title: making ? "Queue" : "Sample queue"
        modal: true
        standardButtons: Dialog.Close
        Column {
            spacing: 6
            Txt {
                visible: making ? !studio.activity.length : !jobs.length
                text: making ? "Nothing is generating" : "No queued samples"
                color: ink
            }
            Repeater {
                model: making ? studio.activity : []
                RowLayout {
                    Txt {
                        Layout.preferredWidth: 300
                        text: modelData.themeName + " · " + (modelData.scene || "untitled").slice(0, 28) + " · " + (modelData.total - modelData.pending) + "/" + modelData.total + " · " + modelData.seconds + "s"
                    }
                    Btn {
                        text: modelData.current ? "Cancel" : "Show"
                        onClicked: {
                            if (modelData.current) {
                                studio.cancel();
                                return;
                            }
                            const at = themes.indexOf(modelData.theme);
                            if (at >= 0)
                                themeIndex = at;
                            studio.loadTheme(modelData.theme);
                            studio.openBatch(modelData.batch);
                            view = 3;
                            queue.close();
                        }
                    }
                }
            }
            Repeater {
                model: making ? [] : jobs
                Button {
                    text: "Cancel · " + modelData.name.slice(0, 30)
                    onClicked: cancelJob(index)
                }
            }
        }
    }
    Popup {
        id: commandPalette
        anchors.centerIn: parent
        width: Math.min(win.width - 40, 480)
        height: Math.min(win.height - 80, 420)
        modal: true
        focus: true
        padding: 8
        property var matches: actions.filter(a => a[0].toLowerCase().includes(query.text.toLowerCase()))
        function show() {
            query.clear();
            open();
            query.forceActiveFocus();
            list.currentIndex = 0;
        }
        function run(i) {
            const action = matches[i];
            close();
            if (action)
                action[2]();
        }
        background: Rectangle {
            color: bg
            border.color: ink
        }
        contentItem: ColumnLayout {
            spacing: 6
            TextField {
                id: query
                Layout.fillWidth: true
                placeholderText: "Type a command"
                color: ink
                placeholderTextColor: subtle
                background: Rectangle {
                    color: panel
                    border.color: query.activeFocus ? highlight : line
                }
                Keys.onDownPressed: list.incrementCurrentIndex()
                Keys.onUpPressed: list.decrementCurrentIndex()
                Keys.onReturnPressed: commandPalette.run(list.currentIndex)
                Keys.onEnterPressed: commandPalette.run(list.currentIndex)
                onTextChanged: list.currentIndex = 0
            }
            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: commandPalette.matches
                highlightMoveDuration: still ? 0 : 100
                delegate: Rectangle {
                    width: list.width
                    height: 30
                    color: ListView.isCurrentItem ? Qt.alpha(highlight, .16) : "transparent"
                    border.color: ListView.isCurrentItem ? highlight : "transparent"
                    Txt {
                        anchors.left: parent.left
                        anchors.leftMargin: 9
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData[0]
                    }
                    Txt {
                        anchors.right: parent.right
                        anchors.rightMargin: 9
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData[1]
                        color: subtle
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: commandPalette.run(index)
                    }
                }
            }
        }
    }
    // What a dragged thumbnail looks like while it is carried to a display
    // or to the references.
    Art {
        id: ghost
        visible: Drag.active
        z: 20
        width: 120
        height: 76
        opacity: .85
        fillMode: Image.PreserveAspectFit
        Drag.hotSpot.x: width / 2
        Drag.hotSpot.y: height / 2
    }
    Rectangle {
        visible: message !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        y: 68
        z: 10
        width: Math.min(win.width, notice.implicitWidth + 32)
        height: 40
        color: panel
        border.color: ink
        Txt {
            id: notice
            anchors.centerIn: parent
            text: message
        }
    }
    Connections {
        target: live ? desktop : null
        function onApplyFinished(ok, text) {
            if (ok)
                applied = applying;
            applying = null;
            notify(text);
        }
        function onPreviewFinished(ok, text) {
            notify(text);
        }
        function onPerScreenChanged() {
            if (making)
                studio.refreshMonitors();
            if (desktop.rendererMessage)
                notify(desktop.rendererMessage);
        }
    }
    Connections {
        target: making ? studio : null
        function onCandidatesChanged() {
            refreshCells();
            checkCompanions();
        }
        function onHistoryChanged() {
            refreshHistory();
            checkCompanions();
        }
        function onMessageChanged() {
            // Picking a main, the batch's "Keep the ones you like" says the wrong thing.
            if (studio.message && companionPicking && companionFlow.generated && !studio.busy && results.length)
                notify("Options ready · click “Make main” on the one you want");
            else if (studio.message)
                notify(studio.message);
        }
        function onSelectCandidate(i) {
            const cell = cells[i];
            if (cell && cell.art >= 0)
                choose(cell.art);
        }
    }
    // Closing the window ends a preview the way Revert does.
    onClosing: revertPreview()
    Component.onCompleted: {
        // --open=settings (or queue, palette, keys, collapsed, all) opens it, for screenshots.
        const opening = (Qt.application.arguments.find(a => a.startsWith("--open=")) || "").slice(7);
        const surfaces = {settings: settings, queue: queue, keys: keys};
        if (opening === "collapsed")
            libraryCollapsed = true;
        if (opening === "all") {
            filter = 0;
            expanded = true;
        }
        if (opening === "palette")
            commandPalette.show();
        else if (surfaces[opening])
            surfaces[opening].open();
        if (!making)
            return;
        if (studio.themeSlug !== themeName && studio.themes.some(t => t.slug === themeName))
            studio.loadTheme(themeName);
        refreshHistory();
        refreshCells();
    }
    // Local review snapshots, only when explicitly requested.
    Timer {
        running: Qt.application.arguments.includes("--snapshot")
        interval: 1100
        onTriggered: dashboard.grabToImage(r => {
            r.saveToFile("dashboard.png");
            Qt.quit();
        })
    }
}

// Throwaway review of one workspace in desktop, comparison and library layouts.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs as Files

ApplicationWindow {
    id: win
    visible: true
    title: live ? "Dashboard" : "Oma Easel · Dashboard prototype"
    width: 1360
    height: 880
    minimumWidth: 360
    minimumHeight: 480
    readonly property var dataSet: (/*LOCAL_DATA*/ {})
    readonly property var themes: Object.keys(dataSet.themes)
    property int themeIndex: Math.max(0, themes.indexOf(dataSet.active || ""))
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
    property bool integration: live ? desktop.perScreen : true
    property var applying: null
    // Images saved during this session, and the theme each belongs to.
    property var added: []
    property var addedOrigins: []
    function origin(i) {
        return i < dataSet.origins.length ? dataSet.origins[i] : addedOrigins[added.indexOf(pics[i])];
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
            items: items
        };
    }
    readonly property var pics: dataSet.images.concat(imports, added)
    Files.FileDialog {
        id: picker
        nameFilters: ["Images (*.webp *.jpg *.jpeg *.png)"]
        onAccepted: {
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
    property int filter: 0
    property int count: 1
    property bool expanded: false
    property bool inspect: false
    property bool advanced: false
    property int sourceArt: initial[0]
    property var drafts: ["", "", ""]
    property int relationship: 0
    property string message: ""
    property var library: pics.map((_, i) => i).filter(i => (filter === 0 || (filter === 4 && candidates.includes(i)) || (filter === 5 && imports.includes(pics[i])) || (filter === 1 && origin(i) === themeName) || (filter === 2 && favorites.includes(i))) && label(i).toLowerCase().includes(search.text.toLowerCase()))
    function label(i) {
        return decodeURIComponent(pics[i].split("/").pop()).replace(/\.[^.]+$/, "").replace(/[-_]/g, " ");
    }
    function notify(s) {
        message = s;
        toast.restart();
    }
    function toggle(a, i) {
        return a.includes(i) ? a.filter(n => n !== i) : a.concat(i);
    }
    function choose(i) {
        if (i !== selected)
            previous = selected;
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
        inspect = false;
        mode = i;
        sourceArt = selected;
        scene.text = drafts[i];
        if (i === 2 && screens.length > 1)
            target = (target + 1) % screens.length;
        page = 1;
    }
    SpinnerClock {
        id: generationClock
        host: win
        busy: jobs.length > 0
    }
    readonly property bool pendingGrid: view === 3 && jobs.length > 0
    function cancelJob(row) {
        jobs = jobs.filter((_, i) => i !== row);
        if (!jobs.length && view === 3 && !results.length)
            view = 0;
    }
    function generate() {
        if (inspect)
            return;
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
        running: jobs.length > 0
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
            inspect = false;
            scene.forceActiveFocus();
        }
    }
    Shortcut {
        sequence: "Escape"
        onActivated: {
            expanded = false;
            inspect = false;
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
            gallery.positionViewAtIndex(library.indexOf(selected), GridView.Contain);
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
        onActivated: {
            target = (target + 1) % screens.length;
            notify("Target · " + screens[target].name);
        }
    }
    Shortcut {
        sequence: "Alt+F"
        onActivated: favorites = toggle(favorites, selected)
    }
    Shortcut {
        sequence: "Alt+R"
        onActivated: refs = toggle(refs, selected)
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
            text: "Ctrl 1 / 2 / 3   Create / Remix / Pair\nCtrl L           Focus prompt\nCtrl Enter       Generate samples\nAlt ← / →        Browse images\nAlt D            Next display\nAlt Enter        Stage selection\nAlt F            Toggle favorite\nAlt R            Toggle reference\nEsc              Return to canvas"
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
        property int art: 0
        source: pics[art]
        asynchronous: true
        cache: true
        sourceSize.width: width < 250 ? 360 : 1500
        fillMode: Image.PreserveAspectCrop
        clip: true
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
                    Repeater {
                        model: mark.variant === 2 ? 0 : mark.rows.length * mark.columns
                        Rectangle {
                            required property int index
                            readonly property string pixel: mark.rows[Math.floor(index / mark.columns)][index % mark.columns]
                            visible: pixel !== "." && (mark.variant === 1 || "#syk".includes(pixel))
                            x: (index % mark.columns) * 3
                            y: Math.floor(index / mark.columns) * 3
                            width: pixel === "k" ? 2 : 2.55
                            height: width
                            radius: 1
                            color: mark.variant === 1 ? mark.hues[pixel] || ink : ink
                            opacity: pixel === "s" ? .62 : 1
                        }
                    }
                    Image {
                        anchors.fill: parent
                        visible: mark.variant === 2
                        source: dataSet.original
                        fillMode: Image.PreserveAspectFit
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        hoverEnabled: true
                        ToolTip.visible: containsMouse
                        ToolTip.text: "Click to compare logo styles"
                        onClicked: mark.variant = (mark.variant + 1) % 3
                    }
                }
                Txt {
                    text: "oma easel"
                    font.family: logo.name
                    font.pixelSize: 27
                    visible: win.width > 550
                }
                Pick {
                    model: themes.map(t => t.replace(/-/g, " "))
                    currentIndex: themeIndex
                    Layout.preferredWidth: 205
                    Layout.minimumWidth: 100
                    onActivated: i => {
                        themeIndex = i;
                        filter = 1;
                    }
                }
                Row {
                    visible: win.width > 1100
                    spacing: 5
                    Repeater {
                        model: ["red", "yellow", "green", "cyan", "blue", "magenta"]
                        Rectangle {
                            width: 14
                            height: 14
                            color: colors[modelData] || colors["color" + (index + 1)] || accent
                        }
                    }
                }
                Item {
                    Layout.fillWidth: true
                }
                Txt {
                    text: "Prototype"
                    color: subtle
                    visible: win.width > 960
                }
                Btn {
                    visible: win.width > 860
                    text: "F1 Keys"
                    onClicked: keys.open()
                }
                Btn {
                    leftPadding: jobs.length ? 30 : 9
                    implicitWidth: contentItem.implicitWidth + leftPadding + 11
                    GenerationSpinner {
                        clock: generationClock
                        ink: highlight
                        x: 5
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    text: (win.width < 480 ? "Q " : "Queue · ") + jobs.length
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
                            model: results.length || jobs.length ? ["Desktop", "Image", "Compare", "Results"] : ["Desktop", "Image", "Compare"]
                            Btn {
                                text: modelData
                                active: view === index
                                onClicked: view = index
                            }
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        Btn {
                            visible: work.width > 500
                            text: "Details"
                            active: inspect
                            onClicked: {
                                inspect = !inspect;
                                page = 1;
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
                            readonly property real factor: Math.max(.01, Math.min((canvas.width - 62) / spanW, (canvas.height - 56) / spanH))
                            width: spanW * factor
                            height: spanH * factor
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
                                }
                            }
                        }
                        Art {
                            visible: view === 1
                            anchors.fill: parent
                            anchors.margins: 12
                            art: selected
                            fillMode: Image.PreserveAspectFit
                        }
                        Item {
                            id: split
                            visible: view === 2 && wipe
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
                                    art: previous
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
                            visible: view === 3 || (view === 2 && !wipe)
                            anchors.fill: parent
                            anchors.margins: 12
                            columns: view === 3 && (pendingGrid ? jobs[0].batch.length : results.length) === 1 ? 1 : 2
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
                                model: view === 2 ? [previous, selected] : view === 3 && !pendingGrid ? results : []
                                Rectangle {
                                    Layout.fillHeight: true
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    Layout.preferredHeight: 1
                                    color: "transparent"
                                    clip: true
                                    border.color: selected === modelData ? highlight : "transparent"
                                    Art {
                                        anchors.fill: parent
                                        anchors.margins: 5
                                        art: modelData
                                        scale: view === 2 ? zoom : 1
                                        fillMode: Image.PreserveAspectFit
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: choose(modelData)
                                        onDoubleClicked: view = 1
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
                            text: view === 0 ? "Reset" : "Stage"
                            onClicked: {
                                if (view === 0) {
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
                            visible: view === 2
                            text: wipe ? "Side" : "Wipe"
                            onClicked: wipe = !wipe
                        }
                        Btn {
                            visible: view === 2
                            text: zoom + "×"
                            onClicked: zoom = zoom === 3 ? 1 : zoom + 1
                        }
                        Btn {
                            visible: view === 0
                            text: work.width < 440 ? "View" : "Preview"
                            onClicked: preview.open()
                        }
                        Btn {
                            text: work.width < 500 ? "Save" : "Save set"
                            enabled: view === 0
                            visible: view === 0
                            onClicked: save.open()
                        }
                        Btn {
                            id: applyButton
                            text: applying ? "Applying" : "Apply"
                            visible: view === 0
                            enabled: !applying
                            primary: true
                            onClicked: {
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
                        }
                    }
                    Rule {}
                    Section {
                        visible: !compact || page === 2
                        text: "Backgrounds"
                        Layout.leftMargin: 18
                        Layout.topMargin: 9
                    }
                    RowLayout {
                        visible: !compact || page === 2
                        Layout.fillWidth: true
                        Layout.margins: 9
                        Layout.topMargin: 3
                        spacing: 1
                        // Tab order differs from the filter codes: 0 all, 1 theme,
                        // 2 stars, 3 sets, 4 results, 5 imports.
                        Repeater {
                            model: work.width > 730 ? [["Theme", 1], ["Stars", 2], ["Sets", 3], ["All", 0], ["Results", 4], ["Imports", 5]]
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
                    GridView {
                        id: gallery
                        visible: !compact || page === 2
                        Layout.fillWidth: true
                        Layout.fillHeight: expanded || compact
                        Layout.preferredHeight: win.height > 1050 ? 94 * Math.floor(win.height * 0.42 / 94) : win.height < 760 || win.width < 1100 ? 94 : 188
                        Layout.leftMargin: 14
                        Layout.rightMargin: 14
                        clip: true
                        cellWidth: width / Math.max(1, Math.floor(width / 146))
                        cellHeight: 94
                        model: filter === 3 ? sets : library
                        ScrollBar.vertical: ScrollBar {}
                        Txt {
                            anchors.centerIn: parent
                            visible: gallery.count === 0
                            text: filter === 3 ? "Save a desktop to see it here" : "No matching artwork"
                            color: subtle
                        }
                        delegate: Item {
                            width: gallery.cellWidth
                            height: gallery.cellHeight
                            property int imageIndex: typeof modelData === "number" ? modelData : modelData.items[0]
                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 3
                                color: panel
                                border.color: selected === imageIndex ? highlight : "transparent"
                                border.width: 2
                                Art {
                                    id: thumb
                                    art: imageIndex
                                    x: 4
                                    y: 4
                                    width: parent.width - 8
                                    height: parent.height - 8
                                    fillMode: Image.PreserveAspectFit
                                    Drag.active: touch.drag.active
                                    Drag.hotSpot.x: width / 2
                                    Drag.hotSpot.y: height / 2
                                    states: State {
                                        when: touch.drag.active
                                        ParentChange {
                                            target: thumb
                                            parent: win.contentItem
                                        }
                                    }
                                    MouseArea {
                                        id: touch
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        drag.target: thumb
                                        onReleased: {
                                            if (drag.active)
                                                thumb.Drag.drop();
                                        }
                                        onClicked: {
                                            if (filter === 3) {
                                                staged = modelData.items.slice();
                                                if (modelData.theme && themes.indexOf(modelData.theme) >= 0)
                                                    themeIndex = themes.indexOf(modelData.theme);
                                                view = 0;
                                            } else {
                                                choose(imageIndex);
                                                view = 1;
                                            }
                                            expanded = false;
                                            page = 0;
                                        }
                                        onDoubleClicked: assign(imageIndex, target)
                                        ToolTip.visible: containsMouse && !drag.active
                                        ToolTip.text: filter === 3 && modelData.theme ? modelData.name + " · " + modelData.theme : label(imageIndex)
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
                Rectangle {
                    visible: !compact
                    Layout.fillHeight: true
                    implicitWidth: 1
                    color: line
                }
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
                                active: !inspect && mode === index
                                onClicked: changeMode(index)
                            }
                        }
                    }
                    Rule {}
                    ScrollView {
                        id: controls
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        contentWidth: availableWidth
                        clip: true
                        ColumnLayout {
                            width: controls.availableWidth
                            spacing: 12
                            Art {
                                visible: inspect || mode !== 0
                                Layout.fillWidth: true
                                Layout.preferredHeight: 120
                                art: inspect ? selected : sourceArt
                                fillMode: Image.PreserveAspectFit
                            }
                            Section {
                                visible: inspect || mode !== 0
                                text: label(inspect ? selected : sourceArt)
                            }
                            Txt {
                                visible: inspect
                                text: origin(selected) || "Imported"
                                color: subtle
                            }
                            Pick {
                                id: relations
                                visible: mode === 2 && !inspect
                                Layout.fillWidth: true
                                model: ["Same scene, recomposed", "Extended scene", "Another view", "Complementary artwork"]
                                currentIndex: relationship
                                onActivated: i => relationship = i
                            }
                            RowLayout {
                                visible: !inspect
                                Layout.fillWidth: true
                                Section {
                                    text: mode === 0 ? "Scene" : "Direction"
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
                                id: scene
                                visible: !inspect
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.min(240, Math.max(122, win.height - 810))
                                color: ink
                                placeholderTextColor: subtle
                                wrapMode: TextEdit.Wrap
                                padding: 12
                                placeholderText: mode === 0 ? "Describe a scene…" : "Optional changes…"
                                background: Rectangle {
                                    color: panel
                                    border.color: scene.activeFocus ? highlight : line
                                }
                            }
                            RowLayout {
                                visible: !inspect
                                Layout.fillWidth: true
                                Section {
                                    text: "References"
                                }
                                Btn {
                                    text: refs.includes(selected) ? "Remove selected" : "+ Selected"
                                    onClicked: refs = toggle(refs, selected)
                                }
                            }
                            Flow {
                                visible: !inspect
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
                                            onClicked: refs = toggle(refs, modelData)
                                        }
                                    }
                                }
                                Rectangle {
                                    width: refs.length ? 64 : parent.width
                                    height: 48
                                    color: panel
                                    border.color: line
                                    Txt {
                                        anchors.centerIn: parent
                                        text: refs.length ? "+" : "Drop artwork here"
                                        color: subtle
                                    }
                                    DropArea {
                                        anchors.fill: parent
                                        onDropped: d => {
                                            if (!refs.includes(d.source.art))
                                                refs = refs.concat(d.source.art);
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: {
                                            page = 2;
                                            expanded = true;
                                            filter = 0;
                                        }
                                    }
                                }
                            }
                            Rule {
                                visible: !inspect
                            }
                            RowLayout {
                                visible: !inspect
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
                                id: influence
                                visible: !inspect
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
                                visible: !inspect
                                text: "Output"
                            }
                            Pick {
                                Layout.fillWidth: true
                                visible: !inspect
                                model: screens.map(m => m.name + "   " + Math.round(m.w) + " × " + Math.round(m.h))
                                currentIndex: target
                                onActivated: i => target = i
                            }
                            RowLayout {
                                visible: !inspect
                                Layout.fillWidth: true
                                Section {
                                    text: "Images"
                                }
                                Repeater {
                                    model: 4
                                    Btn {
                                        text: index + 1
                                        active: count === index + 1
                                        onClicked: count = index + 1
                                    }
                                }
                            }
                            Btn {
                                visible: !inspect
                                text: advanced ? "− Advanced" : "+ Advanced"
                                onClicked: advanced = !advanced
                            }
                            Pick {
                                visible: advanced && !inspect
                                Layout.fillWidth: true
                                model: ["High quality", "Medium quality", "Draft"]
                            }
                            Txt {
                                visible: advanced && !inspect
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                text: "Sample only · " + themeName + " · " + scene.text
                            }
                            Btn {
                                visible: inspect
                                text: "Stage on " + screens[target].name
                                onClicked: assign(selected, target)
                            }
                        }
                    }
                    Rule {}
                    RowLayout {
                        Layout.fillWidth: true
                        Btn {
                            text: favorites.includes(selected) ? "★" : "☆"
                            onClicked: favorites = toggle(favorites, selected)
                        }
                        Txt {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            text: label(selected)
                            color: subtle
                        }
                        Btn {
                            text: inspect ? "Back" : "Info"
                            onClicked: inspect = !inspect
                        }
                    }
                    Btn {
                        Layout.fillWidth: true
                        implicitHeight: 38
                        primary: true
                        text: inspect ? "Remix selected" : (mode === 2 ? "Generate companion" : "Generate") + " · " + count + "    Ctrl ↵"
                        onClicked: {
                            if (inspect)
                                changeMode(1);
                            else
                                generate();
                        }
                    }
                    Txt {
                        Layout.alignment: Qt.AlignHCenter
                        text: "Local samples · no API calls"
                        font.pixelSize: 11
                        color: subtle
                    }
                }
            }
        }
    }
    Dialog {
        id: settings
        anchors.centerIn: parent
        title: "Prototype settings"
        modal: true
        standardButtons: Dialog.Close
        Column {
            CheckBox {
                text: "Simulate active Omarchy plugin"
                checked: integration
                onToggled: integration = checked
            }
            Label {
                text: "No changes to the system."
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
        title: "Save desktop set"
        modal: true
        standardButtons: Dialog.Save | Dialog.Cancel
        Column {
            spacing: 6
            TextField {
                id: setName
                text: "Set " + (sets.length + 1)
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
            const result = desktop.saveSet(themeName, setName.text, assignments(staged));
            if (!result.ok) {
                notify(result.message);
                return;
            }
            const fresh = result.files.filter(f => !pics.includes(f));
            addedOrigins = addedOrigins.concat(fresh.map(() => themeName));
            added = added.concat(fresh);
            const set = toSet(result.set);
            sets = sets.filter(s => s.name !== setName.text || s.theme !== themeName).concat(set ? [set] : []);
            if (set)
                staged = set.items.slice();
            notify(result.message);
        }
    }
    Dialog {
        id: queue
        anchors.centerIn: parent
        title: "Sample queue"
        modal: true
        standardButtons: Dialog.Close
        Column {
            Txt {
                visible: !jobs.length
                text: "No queued samples"
                color: ink
            }
            Repeater {
                model: jobs
                Button {
                    text: "Cancel · " + modelData.name.slice(0, 30)
                    onClicked: cancelJob(index)
                }
            }
        }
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

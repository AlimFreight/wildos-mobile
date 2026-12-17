import QtQuick
import QtQuick.Shapes
import Wild.Ui
import WildKeyboard
import WildKeyboard.Backend
import "Layouts.js" as Layouts

// The keyboard panel from the Conversation board and everything a key does:
// letters on release (or as soon as the next finger lands), the preview
// bubble, held letters' accents, shift and caps lock, sentence capitals,
// backspace that repeats, two spaces for a full stop, and suggestions with
// an autocorrect that one backspace undoes.
Item {
    id: kb
    property real s: width / 390
    // Set for screenshots: fixed suggestions and no input method.
    property bool preview: false

    property string page: "letters"
    property string shift: "off"          // off, auto, once, lock
    property string purposeKind: ""       // "", "email" or "url" for the bottom row
    property var suggestion: ({ items: [], autocorrect: "", typed: "" })
    property string lastAction: ""        // space, suggestion, fullstop, backspace, char
    property var lastCorrection: null     // { original, inserted }
    property var lastSwipe: null          // { inserted, words } after a swipe, for the bar
    property real lastShiftTap: 0

    readonly property var layoutRows: Layouts.rowsFor(System.layout)
    readonly property var pages: ({
        letters: Layouts.build("letters", System.layout, System.currency, purposeKind),
        numbers: Layouts.build("numbers", System.layout, System.currency, purposeKind),
        symbols: Layouts.build("symbols", System.layout, System.currency, purposeKind),
        numpad: Layouts.build("numpad", System.layout, System.currency, purposeKind),
        dialpad: Layouts.build("dialpad", System.layout, System.currency, purposeKind)
    })
    readonly property var keys: pages[page] || []
    // The tools row while suggestions are on (the cog shows it until the
    // next key), and a panel in place of the keys: "settings", "clipboard".
    property bool toolsShown: false
    property string panel: ""
    onPanelChanged: traceState()
    onToolsShownChanged: traceState()
    readonly property int clipCount: Clips.clips.length
    onClipCountChanged: traceState()

    // The clipboard never takes a copy while a password field has the
    // keyboard, and forgets copies after the time set.
    Binding { target: Clips; property: "sensitiveField"; value: Ime.active && !kb.textField }
    Binding { target: Clips; property: "keepMinutes"; value: System.clipboardMinutes }

    // Which keys are down, by touch point: { key, consumed, accents }.
    property var touches: ({})
    property var pressedIds: []

    readonly property int purpose: Ime.purpose
    readonly property int hint: Ime.hint
    readonly property bool textField: purpose !== Ime.Password && purpose !== Ime.Pin
                                      && !(hint & (Ime.HintHiddenText | Ime.HintSensitiveData))
    readonly property bool wordsAllowed: textField && purpose !== Ime.Terminal
                                         && purpose !== Ime.Email && purpose !== Ime.Url
                                         && purpose !== Ime.Digits && purpose !== Ime.Number
                                         && purpose !== Ime.Phone && purpose < Ime.Date

    Rectangle {
        anchors.fill: parent
        color: KeyColours.panel
    }

    ToolsBar {
        id: bar
        x: Math.round(Layouts.panelPad * kb.s)
        y: Math.round(Layouts.barTop * kb.s)
        width: Math.round(Layouts.contentWidth * kb.s)
        height: Math.round(Layouts.barHeight * kb.s)
        s: kb.s
        suggestionsOn: System.predictions && kb.wordsAllowed
        sensitive: !kb.textField
        canSuggest: kb.wordsAllowed
        toolsShown: kb.toolsShown
        items: kb.suggestion.items
        onPicked: (item) => kb.pick(item)
        onDismissed: { kb.cancelAll(); System.hiddenByRequest = true }
        onSettings: kb.panel = "settings"
        onClipboard: kb.panel = "clipboard"
        onCursor: (direction) => { System.tick(); Ime.arrow(direction) }
        onToggleSuggestions: {
            System.set("predictions", !System.predictions)
            kb.toolsShown = false
            kb.afterChange()
        }
        onShowTools: (shown) => kb.toolsShown = shown
    }

    // One set of keys per page, all built up front, so switching pages only
    // changes which is visible.
    Repeater {
        model: ["letters", "numbers", "symbols", "numpad", "dialpad"]
        Item {
            id: pageItem
            required property string modelData
            anchors.fill: parent
            visible: kb.page === modelData
            Repeater {
                model: kb.pages[pageItem.modelData]
                KeyCap {
                    key: modelData
                    s: kb.s
                    shift: pageItem.modelData === "letters" ? kb.shift : "off"
                    pressed: kb.pressedIds.indexOf(modelData.id) >= 0
                }
            }
        }
    }

    MultiPointTouchArea {
        id: touch
        enabled: kb.panel === "" && kb.page !== "emoji"
        x: 0
        y: Math.round((Layouts.keysTop - 5) * kb.s)
        width: parent.width
        height: parent.height - y
        mouseEnabled: true
        maximumTouchPoints: 5
        onPressed: (points) => { for (const p of points) kb.down(p) }
        onUpdated: (points) => { for (const p of points) kb.move(p) }
        onReleased: (points) => { for (const p of points) kb.up(p) }
        onCanceled: (points) => kb.cancelAll()
    }

    KeyPreview {
        id: bubble
        s: kb.s
    }

    AccentPicker {
        id: accents
        s: kb.s
    }

    EmojiPanel {
        visible: kb.page === "emoji"
        y: Math.round((Layouts.keysTop - 4) * kb.s)
        width: parent.width
        height: parent.height - y
        s: kb.s
        onPicked: (emoji) => {
            Ime.insert(emoji)
            if (emoji !== " ")
                recent = [emoji].concat(recent.filter((e) => e !== emoji)).slice(0, 16)
            kb.lastAction = emoji === " " ? "space" : "char"
            kb.afterChange()
        }
        onErase: kb.backspace()
        onBack: kb.page = "letters"
    }

    SettingsPanel {
        visible: kb.panel === "settings"
        anchors.fill: parent
        s: kb.s
        onDone: { kb.panel = ""; kb.afterChange() }
    }

    ClipboardPanel {
        visible: kb.panel === "clipboard"
        anchors.fill: parent
        s: kb.s
        onPicked: (text) => {
            Ime.insert(text)
            System.tick()
            kb.panel = ""
            kb.lastAction = "char"
            kb.afterChange()
        }
        onDone: kb.panel = ""
    }

    Timer {
        id: holdTimer
        property int pointId: -1
        interval: 380
        onTriggered: kb.openAccents(pointId)
    }

    // Backspace: one character on release, or held, one at once and then
    // repeating, faster after a dozen.
    Timer {
        id: repeatTimer
        property int count: 0
        interval: 450
        repeat: true
        onTriggered: {
            interval = count > 12 ? 40 : 75
            count += 1
            kb.backspace()
        }
    }

    // Gesture sizes, in design points.
    readonly property real cursorStart: 14     // along the space bar before the cursor moves
    readonly property real cursorStep: 10      // per character
    readonly property real eraseStart: 16      // left from backspace before words are picked
    readonly property real eraseStep: 28       // per word
    readonly property real swipeStart: 45      // path across the letters that makes a swipe

    // The swipe's trail as drawn, in pixels.
    property var trailPoints: []

    Shape {
        id: trail
        anchors.fill: parent
        opacity: kb.trailPoints.length > 1 ? 0.85 : 0
        Behavior on opacity { NumberAnimation { duration: System.reducedMotion ? 0 : 180 } }
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.selection
            strokeWidth: 6 * kb.s
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathPolyline { path: kb.trailPoints }
        }
    }

    // Touch handling. Points arrive in the touch area's coordinates; keys
    // are in design points from the top of the panel.
    function keyFor(p) {
        return Layouts.keyAt(keys, p.x / s, (p.y + touch.y) / s)
    }

    function down(p) {
        const key = keyFor(p)
        // A second finger landing finishes the first letter at once, so fast
        // two-thumb typing never waits on a release.
        for (const id in touches) {
            const t = touches[id]
            if (!t.consumed && !t.accents && !t.swiping && t.key && t.key.kind === "char") {
                type(t.key.value)
                t.consumed = true
            }
        }
        const x = p.x / s, y = (p.y + touch.y) / s
        touches[p.pointId] = { key: key, consumed: false, accents: false, startX: x, startY: y,
                               path: [x, y], length: 0, swiping: false, cursor: false, moved: 0,
                               erasing: false, words: 0 }
        if (!key)
            return
        if (Ime.traceLatency)
            Ime.trace("press " + key.label, Ime.lastEventTime)
        System.tick()
        setPressed()
        if (key.kind === "char") {
            // Wide keys (the pads, ".com") are big enough to see under a finger.
            if (key.w <= 60)
                showBubble(key)
            if (key.alts.length > 0) {
                holdTimer.pointId = p.pointId
                holdTimer.restart()
            }
        } else if (key.kind === "backspace") {
            repeatTimer.count = 0
            repeatTimer.interval = 450
            repeatTimer.restart()
        } else if (key.kind === "shift") {
            tapShift()
        }
    }

    function move(p) {
        const t = touches[p.pointId]
        if (!t || t.consumed || !t.key)
            return
        const x = p.x / s, y = (p.y + touch.y) / s
        if (t.accents) {
            accents.index = accents.optionAt(x)
            return
        }
        if (t.key.kind === "space")
            moveCursor(t, x)
        else if (t.key.kind === "backspace")
            pickWords(t, x)
        else if (t.key.kind === "char")
            trace(t, p, x, y)
    }

    // Along the space bar: the cursor follows, a character per step, with a
    // tick for each.
    function moveCursor(t, x) {
        const dx = x - t.startX
        if (!t.cursor) {
            if (Math.abs(dx) < cursorStart)
                return
            t.cursor = true
            t.startX += dx > 0 ? cursorStart : -cursorStart
        }
        const want = Math.trunc((x - t.startX) / cursorStep)
        while (t.moved !== want) {
            const step = want > t.moved ? 1 : -1
            Ime.arrow(step)
            t.moved += step
            System.tick()
        }
    }

    // Left from backspace: whole words before the cursor are selected (the
    // app highlights them), more the further the finger goes; back to the
    // key picks none.
    function pickWords(t, x) {
        if (repeatTimer.count > 0)
            return // already repeating
        const dx = t.startX - x
        if (!t.erasing) {
            if (dx < eraseStart)
                return
            t.erasing = true
            repeatTimer.stop()
        }
        const want = Math.max(0, 1 + Math.floor((dx - eraseStart) / eraseStep))
        while (t.words !== want) {
            const grow = want > t.words
            Ime.selectWord(grow ? -1 : 1)
            t.words += grow ? 1 : -1
            System.tick()
        }
    }

    // Across the letters: past a key and a bit it is a swipe, and the trail
    // is drawn; shorter, sliding onto a neighbour types the neighbour.
    function trace(t, p, x, y) {
        const lx = t.path[t.path.length - 2], ly = t.path[t.path.length - 1]
        const step = Math.hypot(x - lx, y - ly)
        if (step >= 2) {
            t.path.push(x, y)
            t.length += step
        }
        if (!t.swiping && t.length > swipeStart && page === "letters" && swipeAllowed()) {
            t.swiping = true
            holdTimer.stop()
            bubble.key = null
            setPressed()
        }
        if (t.swiping) {
            const pts = []
            for (let i = 0; i + 1 < t.path.length; i += 2)
                pts.push(Qt.point(t.path[i] * s, t.path[i + 1] * s))
            trailPoints = pts
            return
        }
        const key = keyFor(p)
        if (key && key.id !== t.key.id && key.kind === "char") {
            t.key = key
            setPressed()
            showBubble(key)
            if (key.alts.length > 0) {
                holdTimer.pointId = p.pointId
                holdTimer.restart()
            } else {
                holdTimer.stop()
            }
        }
    }

    function swipeAllowed() {
        return wordsAllowed && System.swipeTyping && Predictor.hasDictionary
    }

    function up(p) {
        const t = touches[p.pointId]
        delete touches[p.pointId]
        if (holdTimer.pointId === p.pointId)
            holdTimer.stop()
        const repeated = repeatTimer.count > 0
        if (t && t.key && t.key.kind === "backspace")
            repeatTimer.stop()
        if (t && !t.consumed && t.key) {
            const k = t.key
            if (t.accents)
                type(accents.options[accents.index])
            else if (t.swiping)
                swiped(t.path)
            else if (k.kind === "char")
                type(k.value)
            else if (k.kind === "space" && !t.cursor)
                space()
            else if (k.kind === "backspace" && t.erasing) {
                if (t.words > 0)
                    eraseSelection()
            } else if (k.kind === "backspace" && !repeated)
                backspace()
            else if (k.kind === "return")
                enter()
            else if (k.kind === "page")
                page = k.value
        }
        if (t && t.swiping)
            trailPoints = []
        if (t && t.accents)
            accents.key = null
        if (t && t.key && bubble.key && bubble.key.id === t.key.id)
            bubble.key = null
        setPressed()
    }

    function eraseSelection() {
        Ime.deleteSelection()
        lastAction = "backspace"
        lastCorrection = null
        afterChange()
    }

    function cancelAll() {
        trailPoints = []
        touches = {}
        holdTimer.stop()
        repeatTimer.stop()
        bubble.key = null
        accents.key = null
        setPressed()
    }

    function setPressed() {
        const list = []
        for (const id in touches) {
            if (touches[id].key)
                list.push(touches[id].key.id)
        }
        pressedIds = list
    }

    function showBubble(key) {
        bubble.text = page === "letters" && shift !== "off" && key.label.length === 1 && key.value !== "ß" ? key.label.toUpperCase() : key.label
        if (System.keyPopup) bubble.key = key
    }

    function openAccents(pointId) {
        const t = touches[pointId]
        if (!t || t.consumed || !t.key || t.key.alts.length === 0)
            return
        const up = page === "letters" && shift !== "off"
        const options = [t.key.value].concat(t.key.alts)
        accents.options = options.map((c) => up && c.length === 1 && c !== "ß" ? c.toUpperCase() : c)
        accents.index = Math.min(1, options.length - 1)
        accents.key = t.key
        bubble.key = null
        t.accents = true
        System.tick()
    }

    // Typing.
    function cased(ch) {
        if (ch.length > 1)
            return ch // ".com"
        return page === "letters" && shift !== "off" && ch !== "ß" ? ch.toUpperCase() : ch
    }

    function isWordChar(c) {
        return c.toLowerCase() !== c.toUpperCase() || (c >= "0" && c <= "9") || c === "'" || c === "’"
    }

    // The word just before the cursor, and the one before that ("" at the
    // start of a sentence), from the text the keyboard knows.
    function currentWord() {
        const t = Ime.textBefore
        let i = t.length
        while (i > 0 && isWordChar(t[i - 1]))
            i -= 1
        while (i < t.length && (t[i] === "'" || t[i] === "’"))
            i += 1
        return t.slice(i)
    }

    function previousWord(skip) {
        const t = Ime.textBefore.slice(0, Ime.textBefore.length - skip)
        let end = t.length
        while (end > 0 && !isWordChar(t[end - 1])) {
            if (".!?\n".indexOf(t[end - 1]) >= 0)
                return ""
            end -= 1
        }
        let start = end
        while (start > 0 && isWordChar(t[start - 1]))
            start -= 1
        return t.slice(start, end)
    }

    function type(ch) {
        let text = cased(ch)
        if (lastAction === "swipe" && isWordChar(ch) && lastSwipe && Ime.textBefore.endsWith(lastSwipe.inserted))
            text = " " + text // a letter after a swiped word starts the next word
        const word = currentWord()
        const prev = previousWord(word.length)
        if (".,?!;:".indexOf(ch) >= 0 && word.length > 0 && autocorrectFor(word) !== "") {
            // Punctuation ends a word as space does.
            const fixed = autocorrectFor(word)
            Ime.replaceBefore(word.length, fixed + text)
            lastCorrection = { original: word, inserted: fixed + text }
            learn(prev, fixed)
        } else if (".,?!;:".indexOf(ch) >= 0 && lastAction === "suggestion" && Ime.textBefore.endsWith(" ")) {
            // A picked word brought its own space; the mark goes before it.
            Ime.replaceBefore(1, text + " ")
            lastCorrection = null
        } else {
            if (!isWordChar(ch) && word.length > 0)
                learn(prev, word)
            Ime.insert(text)
            lastCorrection = null
        }
        if (Ime.traceLatency)
            Ime.trace("typed " + text, Ime.lastEventTime)
        lastAction = "char"
        lastSwipe = null
        if (shift === "once" || shift === "auto")
            shift = "off"
        afterChange()
    }

    function autocorrectFor(word) {
        if (!System.autocorrect || !System.predictions || !wordsAllowed || preview)
            return ""
        return suggestion.typed === word ? suggestion.autocorrect : ""
    }

    function space() {
        const before = Ime.textBefore
        const word = currentWord()
        const prev = previousWord(word.length)
        if (System.doubleSpaceFullStop && lastAction === "space" && before.endsWith(" ") && before.length >= 2
                && isWordChar(before[before.length - 2]) && wordsAllowedForFullStop()) {
            Ime.replaceBefore(1, ". ")
            lastAction = "fullstop"
            lastCorrection = null
            afterChange()
            return
        }
        const fixed = word.length > 0 ? autocorrectFor(word) : ""
        if (fixed !== "") {
            Ime.replaceBefore(word.length, fixed + " ")
            lastCorrection = { original: word, inserted: fixed + " " }
            learn(prev, fixed)
        } else {
            Ime.insert(" ")
            lastCorrection = null
            if (word.length > 0)
                learn(prev, word)
        }
        if (Ime.traceLatency)
            Ime.trace("typed space", Ime.lastEventTime)
        lastAction = "space"
        afterChange()
    }

    function wordsAllowedForFullStop() {
        return textField && purpose !== Ime.Email && purpose !== Ime.Url
               && purpose !== Ime.Terminal
    }

    function enter() {
        const word = currentWord()
        const prev = previousWord(word.length)
        const fixed = word.length > 0 ? autocorrectFor(word) : ""
        if (fixed !== "")
            Ime.replaceBefore(word.length, fixed)
        if (word.length > 0)
            learn(prev, fixed !== "" ? fixed : word)
        Ime.enter()
        lastAction = "return"
        lastCorrection = null
        afterChange()
    }

    function backspace() {
        const w = lastSwipe
        if (lastAction === "swipe" && w && Ime.textBefore.endsWith(w.inserted)) {
            // A swiped word goes as it came, whole.
            Ime.replaceBefore(w.inserted.length, "")
            lastSwipe = null
            lastAction = "backspace"
            repeatTimer.stop()
            afterChange()
            return
        }
        const c = lastCorrection
        if (c && Ime.textBefore.endsWith(c.inserted)) {
            // Undo the autocorrect: the word comes back as typed, and the
            // keyboard leaves it alone from now on.
            Ime.replaceBefore(c.inserted.length, c.original)
            if (System.learning && textField)
                Predictor.accept(c.original)
            lastCorrection = null
            lastAction = "undo"
            repeatTimer.stop()
            afterChange()
            return
        }
        Ime.backspace()
        lastAction = "backspace"
        lastCorrection = null
        afterChange()
    }

    function tapShift() {
        const now = Date.now()
        if (shift === "lock")
            shift = "off"
        else if (now - lastShiftTap < 350)
            shift = "lock"
        else
            shift = shift === "off" ? "once" : "off"
        lastShiftTap = now
    }

    function pick(item) {
        if (!item)
            return
        const w = lastSwipe
        if (lastAction === "swipe" && w && Ime.textBefore.endsWith(w.inserted)) {
            // Another of the swipe's words in place of the first.
            Ime.replaceBefore(w.inserted.length, item.text)
            lastSwipe = { inserted: item.text, words: w.words }
            if (System.learning && textField)
                Predictor.learn(previousWord(item.text.length), item.text)
            System.tick()
            afterChange()
            return
        }
        const word = currentWord()
        const prev = previousWord(word.length)
        if (word.length > 0)
            Ime.replaceBefore(word.length, item.text + " ")
        else
            Ime.insert(item.text + " ")
        if (System.learning && textField) {
            if (item.verbatim)
                Predictor.accept(item.text)
            Predictor.learn(prev, item.text)
        }
        System.tick()
        lastAction = "suggestion"
        lastCorrection = null
        afterChange()
    }

    function learn(previous, word) {
        if (System.learning && wordsAllowed && !preview)
            Predictor.learn(previous, word)
    }

    // After every change: the shift key for the next letter at once, the
    // suggestions once the frame with the key press is on its way.
    function afterChange(fromApp) {
        // The tools shown from the cog stay while the app's text moves (the
        // arrows) and give way to the suggestions at the next key.
        if (!fromApp)
            toolsShown = false
        updateShift()
        suggestionsTimer.restart()
    }

    // One line per change, for the emulator's tests, with the text before
    // the cursor. Off unless WILD_KEYBOARD_TEST_TRACE is set, which only
    // development images do.
    property LoggingCategory stateLog: LoggingCategory {
        name: "wild.keyboard.state"
        defaultLogLevel: LoggingCategory.Warning
    }
    property bool started: false
    Component.onCompleted: started = true
    function traceState() {
        if (!started)
            return
        console.info(stateLog, "visible=" + System.visible + " height=" + Math.round(height) + " page=" + page + " shift=" + shift
                     + " purpose=" + purpose + " layout=" + System.layout
                     + " suggestions=" + suggestion.items.map((i) => i.verbatim ? "\"" + i.text + "\"" : i.text).join("|")
                     + " autocorrect=" + (suggestion.autocorrect || "none")
                     + " selected=" + Ime.selectedLength
                     + " bar=" + (!(System.predictions && wordsAllowed) || toolsShown ? "tools" : "suggestions") + " panel=" + (panel || "none")
                     + " clips=" + Clips.clips.length
                     + (System.traceText ? " text=\"" + (textField ? Ime.textBefore.replace(/\n/g, "\\n") : "(hidden)")
                                           + "\"" : ""))
    }
    onPageChanged: traceState()
    onShiftChanged: traceState()
    onSuggestionChanged: traceState()
    readonly property int selectedLength: Ime.selectedLength
    onSelectedLengthChanged: traceState()
    Connections {
        target: System
        function onVisibleChanged() { kb.traceState() }
    }

    Timer {
        id: suggestionsTimer
        interval: 0
        onTriggered: kb.updateSuggestions()
    }

    function sentenceStart() {
        const t = Ime.textBefore
        if (t.length === 0)
            return true
        let i = t.length
        while (i > 0 && (t[i - 1] === " " || t[i - 1] === " "))
            i -= 1
        if (i === 0 || t[i - 1] === "\n")
            return true
        if (i === t.length)
            return false
        while (i > 0 && "\"')]”’".indexOf(t[i - 1]) >= 0)
            i -= 1
        return i > 0 && ".!?".indexOf(t[i - 1]) >= 0
    }

    function updateShift() {
        if (shift === "lock" || shift === "once")
            return
        if (hint & Ime.HintUppercase) {
            shift = "lock"
            return
        }
        let auto = false
        const capPurpose = purpose === Ime.Normal || purpose === Ime.Alpha || purpose === Ime.Name
        if (System.autoCapitalise && !(hint & Ime.HintLowercase) && textField && capPurpose) {
            const caps = (hint & Ime.HintAutoCapitalization) || (hint === 0 && purpose === Ime.Normal)
            const title = (hint & Ime.HintTitlecase) || purpose === Ime.Name
            if (title)
                auto = Ime.textBefore.length === 0 || /\s$/.test(Ime.textBefore)
            else if (caps)
                auto = sentenceStart()
        }
        shift = auto ? "auto" : "off"
    }

    function updateSuggestions() {
        if (preview)
            return
        if (!wordsAllowed) {
            suggestion = { items: [], autocorrect: "", typed: "" }
            return
        }
        if (lastAction === "swipe" && lastSwipe) {
            // The swipe's other readings, the one typed in the middle.
            const items = [{ text: lastSwipe.inserted, verbatim: false }]
            for (const w of lastSwipe.words) {
                if (w !== lastSwipe.inserted && items.length < 3)
                    items.push({ text: w, verbatim: false })
            }
            suggestion = { items: items, autocorrect: "", typed: "" }
            return
        }
        const word = currentWord()
        const start = sentenceStart()
        const prev = previousWord(word.length)
        const r = Predictor.suggest(prev, word, start)
        suggestion = { items: r.items, autocorrect: r.autocorrect, typed: word }
        if (Ime.traceLatency)
            Ime.trace("suggestions for '" + word + "'", 0)
    }

    // A new field: start on the page its purpose wants, with fresh state.
    function reset() {
        cancelAll()
        System.reload()
        Predictor.setLayoutRows(layoutRows)
        Predictor.setKeyCenters(keyCenters())
        // What the field is for picks the keys: a number pad for digits,
        // numbers and PINs, a dial pad for phone numbers, "@" or "/" and
        // ".com" for addresses.
        purposeKind = purpose === Ime.Email ? "email" : purpose === Ime.Url ? "url"
                    : purpose === Ime.Number ? "number" : ""
        page = purpose === Ime.Phone ? "dialpad"
             : (purpose === Ime.Digits || purpose === Ime.Number || purpose === Ime.Pin) ? "numpad"
             : "letters"
        shift = "off"
        lastAction = ""
        lastCorrection = null
        lastSwipe = null
        panel = ""
        toolsShown = false
        afterChange()
    }

    // Letter keys' centres in design points, for swipe typing.
    function keyCenters() {
        const centers = {}
        for (const k of pages.letters) {
            if (k.kind === "char" && k.value.length === 1)
                centers[k.value] = [k.x + k.w / 2, k.y + k.h / 2]
        }
        return centers
    }

    // A swipe across the letters: the likeliest word goes in (after a space
    // when it follows a word), the next two wait in the bar.
    function swiped(path) {
        const prev = previousWord(0)
        const capital = shift !== "off"
        const words = Predictor.decodeSwipe(path, prev, capital)
        if (Ime.traceLatency)
            Ime.trace("swipe " + words.join(","), Ime.lastEventTime)
        if (words.length === 0)
            return
        let text = shift === "lock" ? words[0].toUpperCase() : words[0]
        const before = Ime.textBefore
        const space = before.length > 0 && !/[\s(\["“]$/.test(before)
        Ime.insert((space ? " " : "") + text)
        if (System.learning && textField)
            Predictor.learn(prev, text)
        lastSwipe = { inserted: text, words: words }
        lastAction = "swipe"
        lastCorrection = null
        if (shift === "once" || shift === "auto")
            shift = "off"
        afterChange()
    }

    Connections {
        target: Ime
        function onActivated(fresh) { if (fresh) kb.reset(); else kb.afterChange() }
        function onContentTypeChanged() { if (Ime.active) kb.reset() }
        function onTextChanged() {
            // The app moved the cursor or changed the text itself.
            if (Ime.active)
                kb.afterChange(true)
        }
    }
}

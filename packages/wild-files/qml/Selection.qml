import QtQuick

// What a page has selected. Each page keeps its own, so going into a folder
// never carries a selection along with it.
QtObject {
    id: selection
    property bool selecting: false
    property var selected: ({})
    readonly property var selectedPaths: Object.keys(selected)
    readonly property int selectedCount: selectedPaths.length

    function isSelected(path) {
        return selected[path] === true
    }
    function toggle(path) {
        const s = Object.assign({}, selected)
        if (s[path]) delete s[path]
        else s[path] = true
        selected = s
    }
    function start(path) {
        selecting = true
        if (!isSelected(path)) toggle(path)
    }
    function selectAll(paths) {
        const s = Object.assign({}, selected)
        for (const p of paths) s[p] = true
        selected = s
    }
    function selectNone(paths) {
        const s = Object.assign({}, selected)
        for (const p of paths) delete s[p]
        selected = s
    }
    function end() {
        selecting = false
        selected = ({})
    }
}

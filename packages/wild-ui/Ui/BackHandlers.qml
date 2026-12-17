pragma Singleton
import QtQuick

// What the Back key closes first. Open sheets, dialogs and anything else
// that Back should dismiss add a function here while they are showing; Back
// calls the newest one before it pops a page.
QtObject {
    property var handlers: []

    function add(owner, fn) {
        remove(owner)
        handlers = handlers.concat([{ owner: owner, fn: fn }])
    }
    function remove(owner) {
        handlers = handlers.filter(h => h.owner !== owner)
    }
    // Returns true if something took the Back.
    function handle() {
        for (let i = handlers.length - 1; i >= 0; --i) {
            const h = handlers[i]
            if (h.owner && h.fn() !== false) return true
        }
        return false
    }
}

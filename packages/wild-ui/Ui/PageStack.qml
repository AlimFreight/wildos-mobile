import QtQuick

// Page navigation with the prototype's push: the new page slides in from
// the right edge while the old one moves a third of the way left and fades,
// on the soft spring. Pop runs it backwards.
//
// push(componentOrUrl, properties, immediate) returns the new page;
// immediate skips the slide, for opening straight onto a page. pop() goes
// back one page; popTo(page) goes back to a page further down; replaceAll()
// swaps the whole stack for one page without a slide.
Item {
    id: stack
    property Component initialItem
    property var pages: []
    readonly property int depth: pages.length
    readonly property Item currentItem: pages.length > 0 ? pages[pages.length - 1] : null
    readonly property bool busy: pushAnim.running || popAnim.running

    function _create(page, props) {
        const comp = page && typeof page.createObject === "function" ? page : Qt.createComponent(page)
        if (comp.status === Component.Error) {
            console.warn("PageStack:", comp.errorString())
            return null
        }
        const item = comp.createObject(stack, props || {})
        if (!item) {
            return null
        }
        item.width = Qt.binding(() => stack.width)
        item.height = Qt.binding(() => stack.height)
        if (item.pageStack !== undefined) {
            item.pageStack = stack
        }
        return item
    }

    function push(page, props, immediate) {
        if (busy) {
            pushAnim.complete()
            popAnim.complete()
        }
        const item = _create(page, props)
        if (!item) {
            return null
        }
        const prev = currentItem
        pages = pages.concat([item])
        if (prev && immediate) {
            prev.visible = false
        } else if (prev) {
            pushAnim.incoming = item
            pushAnim.outgoing = prev
            item.x = stack.width
            pushAnim.restart()
        }
        return item
    }

    function pop() {
        if (pages.length < 2) {
            return null
        }
        if (busy) {
            pushAnim.complete()
            popAnim.complete()
        }
        const top = pages[pages.length - 1]
        const below = pages[pages.length - 2]
        pages = pages.slice(0, pages.length - 1)
        below.visible = true
        popAnim.outgoing = top
        popAnim.incoming = below
        popAnim.restart()
        return top
    }

    function popTo(page) {
        while (pages.length > 1 && currentItem !== page) {
            if (pages[pages.length - 2] === page) {
                return pop()
            }
            const dropped = pages[pages.length - 1]
            pages = pages.slice(0, pages.length - 1)
            dropped.destroy()
        }
        return null
    }

    function replaceAll(page, props) {
        const item = _create(page, props)
        if (!item) {
            return null
        }
        const old = pages
        pages = [item]
        for (let i = 0; i < old.length; ++i) {
            old[i].destroy()
        }
        return item
    }

    Component.onCompleted: if (initialItem) push(initialItem)

    // One spring carries a push or pop from 0 to 1 (the brief: anything that
    // moves is a spring). Positions are clamped at the end so the page does
    // not overshoot past the edge and show a strip of the page behind it.
    component Slide: QtObject {
        id: slide
        property Item incoming
        property Item outgoing
        property bool forward: true
        readonly property bool running: progress.running
        signal finished()
        property Spring progress: Spring {
            token: Theme.springSoft
            precision: 0.001
            to: 0
            onValueChanged: slide._apply(value)
            onSettled: slide._end()
        }
        function _apply(v) {
            const w = stack.width, t = Math.max(0, Math.min(1, v))
            if (forward) {
                if (incoming) incoming.x = (1 - t) * w
                if (outgoing) { outgoing.x = -0.3 * w * t; outgoing.opacity = 1 - t }
            } else {
                if (outgoing) outgoing.x = t * w
                if (incoming) { incoming.x = -0.3 * w * (1 - t); incoming.opacity = t }
            }
        }
        function _end() {
            _apply(1)
            finished()
        }
        function restart() {
            progress.jump(0)
            _apply(0)
            // Reduce motion: the page is simply there.
            if (Theme.reducedMotion || Theme.motionScale === 0) {
                progress.jump(1)
                Qt.callLater(_end)
                return
            }
            progress.release(1, 0)
        }
        function complete() {
            if (!progress.running) return
            progress.jump(1)
            _end()
        }
    }

    Slide {
        id: pushAnim
        forward: true
        onFinished: if (outgoing) outgoing.visible = false
    }

    Slide {
        id: popAnim
        forward: false
        onFinished: if (outgoing) outgoing.destroy()
    }
}

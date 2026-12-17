import QtQuick

// For an app on a plain Window instead of AppWindow: puts the look from
// Settings (dark or light, accent, text and display size, bold text,
// motion) on Theme and keeps it there as it changes.
Item {
    StyleReader { id: read }
    Binding { target: Theme; property: "dark"; value: read.dark }
    Binding { target: Theme; property: "boldText"; value: read.boldText }
    Binding { target: Theme; property: "showPasswords"; value: read.showPasswords }
    Binding { target: Theme; property: "selectToSpeak"; value: read.selectToSpeak }
    Binding { target: Theme; property: "captions"; value: read.captions }
    Binding { target: Theme; property: "captionScale"; value: read.captionScale }
    Binding { target: Theme; property: "displayScale"; value: read.displayScale }
    Binding { target: Theme; property: "textScale"; value: read.textScale }
    Binding { target: Theme; property: "fontUi"; value: read.font }
    Binding { target: Theme; property: "reducedMotion"; value: read.reducedMotion }
    Binding { target: Theme; property: "motionScale"; value: read.motionScale }
    Binding {
        target: Theme
        property: "accent"
        when: /^#[0-9a-fA-F]{6}$/.test(read.accent)
        value: read.accent
    }
}

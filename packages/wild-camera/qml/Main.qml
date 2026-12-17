import QtQuick
import QtMultimedia
import Wild.Ui
import WildCamera.Backend

// The Camera board: full-bleed viewfinder with thirds, flash, "Location not
// saved", timer, zoom, modes, shutter, last photo and switch camera.
//
// Board positions are kept by measuring from the top of the board (y 0 is
// behind the status bar); on the phone the window starts under the shell's
// status bar, so boardTop is negative there.
AppWindow {
    id: win
    title: qsTr("Camera")
    color: "#000000"
    reducedMotion: Platform.reducedMotion
    textScale: Platform.textScale
    previewChrome: Platform.previewChrome
    initialPage: Component { CameraPage {} }
}

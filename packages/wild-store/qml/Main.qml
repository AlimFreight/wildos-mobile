import QtQuick
import Wild.Ui
import WildStore
import WildStore.Backend

AppWindow {
    id: win
    title: qsTr("Store")
    width: 390
    height: 844
    previewChrome: typeof storePreview !== "undefined" ? storePreview : false
    textScale: typeof storeTextScale !== "undefined" ? storeTextScale : 1.0
    color: Theme.bgApp

    initialPage: Component { StoreHome {} }

    Component.onCompleted: {
        if (typeof startApp !== "undefined" && startApp.length > 0) {
            Qt.callLater(() => win.push(Qt.resolvedUrl("AppPage.qml"), { appId: startApp }))
        }
    }
}

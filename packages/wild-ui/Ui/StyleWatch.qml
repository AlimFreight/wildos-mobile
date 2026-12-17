import QtCore
import QtQuick
import Qt.labs.folderlistmodel

// Tells AppWindow when style.conf has been saved. Kept apart so a missing
// folder model module costs only the live updates (AppWindow loads this
// with a Loader).
Item {
    id: watch
    signal changed()

    FolderListModel {
        folder: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/wildos"
        nameFilters: ["style.conf"]
        showDirs: false
        showDotAndDotDot: false
        // Sorting would be a second pass over a one-file listing.
        sortField: FolderListModel.Unsorted
        onDataChanged: watch.changed()
        onRowsInserted: watch.changed()
    }
}

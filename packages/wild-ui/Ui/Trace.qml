pragma Singleton
import QtQuick

// One line per Wild.Ui interaction (overscroll, refresh, selection, Back)
// for the emulator's tests. Off unless QT_LOGGING_RULES turns on
// wild.ui.trace.info.
QtObject {
    property LoggingCategory category: LoggingCategory {
        name: "wild.ui.trace"
        defaultLogLevel: LoggingCategory.Warning
    }
    function log(message) { console.info(category, message) }
}

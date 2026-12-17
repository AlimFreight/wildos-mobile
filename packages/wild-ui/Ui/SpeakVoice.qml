import QtQuick
import QtTextToSpeech

// The voice for Select to speak (TextSelection's Speak): speech-dispatcher
// through Qt TextToSpeech, in the phone's language. Loaded only when it is
// used, so an app without the module still runs.
TextToSpeech {
    engine: "speechd"
    locale: Qt.locale()
}

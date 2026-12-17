// wild-keyboard: the Wild OS on-screen keyboard. A Qt Quick layer-shell
// surface that types into the focused field through the Wayland input
// method protocol (zwp_input_method_v2), as Squeekboard does on Phoc.
//
// Environment, for development:
//   WILD_KEYBOARD_DATA   directory with the word lists (default: installed)
//   WILD_KEYBOARD_TRACE  log key timings (input event to text sent)
//   WILD_KEYBOARD_TEST_TRACE  state trace for tests/emu, with the typed text
//
// wild-keyboard --fields opens a window of test fields (FieldsTest.qml).

#include "clipboard.h"
#include "emojiglyph.h"
#include "inputmethod.h"
#include "predictor.h"
#include "service.h"

#include <LayerShellQt/Window>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QGuiApplication>
#include <QInputEvent>
#include <QLoggingCategory>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>
#include <QElapsedTimer>
#include <QTextStream>

#include <cmath>

Q_LOGGING_CATEGORY(lcMain, "wild.keyboard")

namespace {
// The shell's home bar reserves this much at the bottom of the screen
// (wild-shell qml/Main.qml, homeBarWindow). The keys' panel reaches under
// it, so the home indicator sits on the keyboard as on the board.
constexpr int HomeBarPoints = 24;

// Remembers when the last touch or click happened, in the compositor's
// clock, so key timings can be measured from the real input event.
class EventClock : public QObject
{
public:
    explicit EventClock(InputMethod *im) : m_im(im) {}

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
            m_im->setProperty("lastEventTime", double(static_cast<QInputEvent *>(event)->timestamp()));
            break;
        default:
            break;
        }
        return false;
    }

private:
    InputMethod *m_im;
};
} // namespace

int main(int argc, char *argv[])
{
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
    // --fields: a plain app window with a field of every kind (FieldsTest.qml),
    // for tests and for trying the keyboard. It types like any app.
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--fields") == 0) {
            QGuiApplication app(argc, argv);
            app.setDesktopFileName(QStringLiteral("org.wildos.KeyboardFields"));
            QQmlApplicationEngine engine;
            engine.loadFromModule("WildKeyboard", "FieldsTest");
            return engine.rootObjects().isEmpty() ? 1 : app.exec();
        }
    }
    // The keyboard must not ask for a keyboard of its own.
    qunsetenv("QT_IM_MODULE");
    qputenv("QT_IM_MODULES", "none");

    QGuiApplication app(argc, argv);
    // Development images set this for tests/emu: one line per change of
    // state, with what is typed. Never set on a phone.
    if (qEnvironmentVariableIsSet("WILD_KEYBOARD_TEST_TRACE")) {
        QLoggingCategory::setFilterRules(QStringLiteral("wild.keyboard.state.info=true"));
    }
    app.setOrganizationName(QStringLiteral("wildos"));
    app.setApplicationName(QStringLiteral("keyboard"));
    app.setDesktopFileName(QStringLiteral("org.wildos.Keyboard"));

    // --grab FILE draws the keyboard as on the board (with its three
    // suggestions) into a PNG and exits; it runs off screen too
    // (QT_QPA_PLATFORM=offscreen), for comparing with the design.
    const QStringList args = app.arguments();
    const int grabAt = args.indexOf(QStringLiteral("--grab"));
    const QString grabFile = grabAt > 0 && grabAt + 1 < args.size() ? args.at(grabAt + 1) : QString();
    const bool wayland = QGuiApplication::platformName() == QLatin1String("wayland");

    // --suggest LANGUAGE PREVIOUS TYPED... prints what the bar would offer for
    // each typed word, for checking the word lists without a screen.
    const int suggestAt = args.indexOf(QStringLiteral("--suggest"));
    if (suggestAt > 0 && suggestAt + 3 < args.size()) {
        Predictor predictor;
        predictor.setLanguage(args.at(suggestAt + 1));
        QTextStream out(stdout);
        for (int i = suggestAt + 3; i < args.size(); ++i) {
            QElapsedTimer t;
            t.start();
            const QVariantMap r = predictor.suggest(args.at(suggestAt + 2), args.at(i), false);
            const qint64 us = t.nsecsElapsed() / 1000;
            QStringList items;
            for (const QVariant &v : r.value(QStringLiteral("items")).toList()) {
                const QVariantMap m = v.toMap();
                items << (m.value(QStringLiteral("verbatim")).toBool() ? u'"' + m.value(QStringLiteral("text")).toString() + u'"'
                                                                         : m.value(QStringLiteral("text")).toString());
            }
            out << args.at(i) << " -> " << items.join(QStringLiteral(" | ")) << "  autocorrect: "
                << r.value(QStringLiteral("autocorrect")).toString() << "  (" << us << " us)" << Qt::endl;
        }
        return 0;
    }
    if (!wayland && grabFile.isEmpty()) {
        qCCritical(lcMain) << "wild-keyboard needs a Wayland compositor";
        return 1;
    }

    auto *im = new InputMethod(&app);
    auto *predictor = new Predictor(&app);
    auto *system = new System(predictor, &app);

    if (grabFile.isEmpty()) {
        new OskAdaptor(system);
        new KeyboardAdaptor(system);
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.registerObject(QStringLiteral("/sm/puri/OSK0"), system);
        bus.registerObject(QStringLiteral("/org/wildos/Keyboard"), system);
        // Takes the name from Squeekboard or phosh-osk-stub if one is
        // running with --allow-replacement; they quit and free the input
        // method.
        bus.interface()->registerService(QStringLiteral("sm.puri.OSK0"),
                                         QDBusConnectionInterface::ReplaceExistingService,
                                         QDBusConnectionInterface::DontAllowReplacement);
        bus.registerService(QStringLiteral("org.wildos.Keyboard"));
        new SessionClient(&app);
    }

    qmlRegisterType<EmojiGlyph>("WildKeyboard.Backend", 1, 0, "EmojiGlyph");
    qmlRegisterSingletonInstance("WildKeyboard.Backend", 1, 0, "Ime", im);
    qmlRegisterSingletonInstance("WildKeyboard.Backend", 1, 0, "Predictor", predictor);
    qmlRegisterSingletonInstance("WildKeyboard.Backend", 1, 0, "System", system);
    qmlRegisterSingletonInstance("WildKeyboard.Backend", 1, 0, "Clips", new Clipboard(&app));

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("WildKeyboard", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window) {
        return 1;
    }

    if (!grabFile.isEmpty()) {
        // The emulator's screen width, whatever the off-screen platform says.
        window->setWidth(440);
        const QVariantList items {
            QVariantMap {{QStringLiteral("text"), QStringLiteral("I'm")}, {QStringLiteral("verbatim"), false}},
            QVariantMap {{QStringLiteral("text"), QStringLiteral("I'll")}, {QStringLiteral("verbatim"), false}},
            QVariantMap {{QStringLiteral("text"), QStringLiteral("I")}, {QStringLiteral("verbatim"), false}},
        };
        QMetaObject::invokeMethod(window, "showPreview", Q_ARG(QVariant, items), Q_ARG(QVariant, QString()));
        QTimer::singleShot(800, window, [window, grabFile] {
            window->grabWindow().save(grabFile);
            QCoreApplication::quit();
        });
        return app.exec();
    }

    window->setFlag(Qt::WindowDoesNotAcceptFocus);
    window->installEventFilter(new EventClock(im));

    // The keys sit at the very bottom of the screen whatever else reserves
    // space there, with the shell's home indicator drawn over their panel
    // as on the board; they reserve nothing themselves.
    auto *layer = LayerShellQt::Window::get(window);
    layer->setScope(QStringLiteral("osk")); // Phoc raises the surface named "osk" over focused shell panels
    layer->setLayer(LayerShellQt::Window::LayerTop);
    layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorBottom
                                                    | LayerShellQt::Window::AnchorLeft
                                                    | LayerShellQt::Window::AnchorRight));
    layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
    layer->setExclusiveZone(-1);

    // Apps make room through a second, empty surface below them, which
    // reserves the keys' height less the home bar's (already reserved by
    // the shell), so app content ends where the keys start.
    auto *spacer = qvariant_cast<QWindow *>(window->property("spacer"));
    if (spacer) {
        spacer->setFlags(spacer->flags() | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
        auto *space = LayerShellQt::Window::get(spacer);
        space->setScope(QStringLiteral("osk-space"));
        space->setLayer(LayerShellQt::Window::LayerBottom);
        space->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorBottom
                                                        | LayerShellQt::Window::AnchorLeft
                                                        | LayerShellQt::Window::AnchorRight));
        space->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        auto place = [window, space] {
            const int homeBar = int(std::round(HomeBarPoints * window->width() / 390.0));
            space->setExclusiveZone(qMax(1, window->height() - homeBar));
        };
        QObject::connect(window, &QWindow::heightChanged, window, place);
        QObject::connect(window, &QWindow::widthChanged, window, place);
        place();
    }

    return app.exec();
}

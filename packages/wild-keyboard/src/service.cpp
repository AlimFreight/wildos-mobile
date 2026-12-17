#include "service.h"

#include "predictor.h"

#include <QDBusConnection>
#include <QCoreApplication>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QLocale>
#include <QProcess>
#include <QSettings>

#include <tuple>

namespace {
constexpr auto OskPath = "/sm/puri/OSK0";

QString languageFromLocale()
{
    // "en_GB.UTF-8" -> "en-GB"; the session's language is the one picked in
    // Welcome or Settings > Language.
    QString name = QLocale::system().name();
    if (name == QLatin1String("C") || name.isEmpty()) {
        name = QStringLiteral("en_GB");
    }
    return name.replace(QLatin1Char('_'), QLatin1Char('-'));
}
} // namespace

System::System(Predictor *predictor, QObject *parent)
    : QObject(parent)
    , m_predictor(predictor)
{
    // The GNOME setting is the one the shell and accessibility settings use.
    QProcess p;
    p.start(QStringLiteral("gsettings"), {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.interface"),
                                          QStringLiteral("enable-animations")});
    if (p.waitForFinished(1000)) {
        m_reducedMotion = QString::fromUtf8(p.readAllStandardOutput()).trimmed() == QLatin1String("false");
    }
    reload();
}

void System::reload()
{
    QSettings s(QStringLiteral("wildos"), QStringLiteral("keyboard"));
    const QString language = s.value(QStringLiteral("language")).toString().isEmpty()
                                 ? languageFromLocale()
                                 : s.value(QStringLiteral("language")).toString();
    QString layout = s.value(QStringLiteral("layout")).toString();
    if (layout.isEmpty()) {
        layout = language.section(QLatin1Char('-'), 0, 0);
    }
    const QLocale locale(QString(language).replace(QLatin1Char('-'), QLatin1Char('_')));
    QString currency = locale.currencySymbol(QLocale::CurrencySymbol);
    if (currency.isEmpty() || currency.size() > 2) {
        currency = QStringLiteral("$");
    }

    auto flag = [&s](const char *key, bool fallback) { return s.value(QLatin1String(key), fallback).toBool(); };
    const auto before = std::make_tuple(m_language, m_layout, m_currency, m_autocorrect, m_autoCapitalise,
                                        m_predictions, m_learning, m_doubleSpace, m_haptics, m_swipe,
                                        m_clipMinutes, m_keyPopup, m_keySound);
    m_language = language;
    m_layout = layout;
    m_currency = currency;
    m_autocorrect = flag("autocorrect", true);
    m_autoCapitalise = flag("autoCapitalise", true);
    // Off until the user turns them on, as the Conversation board draws it.
    m_predictions = flag("predictions", false);
    m_learning = flag("learning", true);
    m_doubleSpace = flag("doubleSpaceFullStop", true);
    m_haptics = flag("haptics", true);
    m_swipe = flag("swipeTyping", true);
    m_keyPopup = flag("keyPopup", true);
    m_keySound = flag("keySound", false);
    m_clipMinutes = qBound(1, s.value(QStringLiteral("clipboardMinutes"), 60).toInt(), 24 * 60);
    const bool changed = before != std::make_tuple(m_language, m_layout, m_currency, m_autocorrect,
                                                   m_autoCapitalise, m_predictions, m_learning, m_doubleSpace,
                                                   m_haptics, m_swipe, m_clipMinutes, m_keyPopup, m_keySound);
    m_predictor->setLanguage(m_language);
    if (changed) {
        emit settingsChanged();
    }
}

void System::set(const QString &key, const QVariant &value)
{
    QSettings s(QStringLiteral("wildos"), QStringLiteral("keyboard"));
    s.setValue(key, value);
    s.sync();
    reload();
}

// The tick vibrates only ("quiet": the phone theme's button-pressed also
// has a sound in "full"); Key sound is the shell theme's wildos-key, in
// "full" so the ringer still silences it.
void System::tick()
{
    auto send = [](const QString &event, const QString &profile) {
        // Fire and forget: the reply would only say feedbackd heard us, and
        // waiting for it would hold the key press.
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.sigxcpu.Feedback"),
                                                        QStringLiteral("/org/sigxcpu/Feedback"),
                                                        QStringLiteral("org.sigxcpu.Feedback"),
                                                        QStringLiteral("TriggerFeedback"));
        m << QStringLiteral("org.wildos.Keyboard") << event << QVariantMap{{QStringLiteral("profile"), profile}} << -1;
        m.setAutoStartService(false);
        QDBusConnection::sessionBus().send(m);
    };
    if (m_haptics) {
        send(QStringLiteral("button-pressed"), QStringLiteral("quiet"));
    }
    if (m_keySound) {
        send(QStringLiteral("wildos-key"), QStringLiteral("full"));
    }
}

void System::setVisible(bool visible)
{
    if (visible == m_visible) {
        return;
    }
    m_visible = visible;
    emit visibleChanged();
    QDBusMessage changed = QDBusMessage::createSignal(QString::fromLatin1(OskPath),
                                                      QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("PropertiesChanged"));
    changed << QStringLiteral("sm.puri.OSK0") << QVariantMap {{QStringLiteral("Visible"), visible}} << QStringList();
    QDBusConnection::sessionBus().send(changed);
    QDBusMessage ours = QDBusMessage::createSignal(QStringLiteral("/org/wildos/Keyboard"),
                                                   QStringLiteral("org.freedesktop.DBus.Properties"),
                                                   QStringLiteral("PropertiesChanged"));
    ours << QStringLiteral("org.wildos.Keyboard")
         << QVariantMap {{QStringLiteral("Visible"), visible}, {QStringLiteral("Height"), height()}} << QStringList();
    QDBusConnection::sessionBus().send(ours);
}

void System::setHiddenByRequest(bool hidden)
{
    if (hidden != m_hiddenByRequest) {
        m_hiddenByRequest = hidden;
        emit hiddenByRequestChanged();
    }
}

void System::clearLearned()
{
    m_predictor->clearLearned();
}

OskAdaptor::OskAdaptor(System *system)
    : QDBusAbstractAdaptor(system)
    , m_system(system)
{
}

bool OskAdaptor::visible() const
{
    return m_system->visible();
}

void OskAdaptor::SetVisible(bool visible)
{
    // A shell asking to hide the keyboard (or show it again) while a field
    // has focus; the next field brings it back either way.
    m_system->setHiddenByRequest(!visible);
}

KeyboardAdaptor::KeyboardAdaptor(System *system)
    : QDBusAbstractAdaptor(system)
    , m_system(system)
{
}

bool KeyboardAdaptor::visible() const
{
    return m_system->visible();
}

void KeyboardAdaptor::ClearLearned()
{
    m_system->clearLearned();
}

SessionClient::SessionClient(QObject *parent)
    : QObject(parent)
{
    const QString startupId = qEnvironmentVariable("DESKTOP_AUTOSTART_ID");
    qunsetenv("DESKTOP_AUTOSTART_ID");
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.gnome.SessionManager"),
                                                       QStringLiteral("/org/gnome/SessionManager"),
                                                       QStringLiteral("org.gnome.SessionManager"),
                                                       QStringLiteral("RegisterClient"));
    call << QStringLiteral("org.wildos.Keyboard") << startupId;
    call.setAutoStartService(false);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 2000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return; // not started by gnome-session
    }
    m_path = qvariant_cast<QDBusObjectPath>(reply.arguments().first()).path();
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString iface = QStringLiteral("org.gnome.SessionManager.ClientPrivate");
    const QString service = QStringLiteral("org.gnome.SessionManager");
    bus.connect(service, m_path, iface, QStringLiteral("QueryEndSession"), this, SLOT(queryEndSession(uint)));
    bus.connect(service, m_path, iface, QStringLiteral("EndSession"), this, SLOT(endSession(uint)));
    bus.connect(service, m_path, iface, QStringLiteral("Stop"), this, SLOT(stop()));
}

void SessionClient::respond()
{
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.gnome.SessionManager"), m_path,
                                                       QStringLiteral("org.gnome.SessionManager.ClientPrivate"),
                                                       QStringLiteral("EndSessionResponse"));
    call << true << QString();
    QDBusConnection::sessionBus().send(call);
}

void SessionClient::queryEndSession(uint)
{
    respond();
}

void SessionClient::endSession(uint)
{
    respond();
    QCoreApplication::quit();
}

void SessionClient::stop()
{
    QCoreApplication::quit();
}

int KeyboardAdaptor::height() const
{
    return m_system->height();
}

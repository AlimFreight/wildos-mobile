#pragma once

#include <QDBusAbstractAdaptor>
#include <QObject>
#include <QString>

class Predictor;

// Everything the keyboard shares with the rest of the phone: settings from
// ~/.config/wildos/keyboard.conf, the haptic tick through feedbackd, and two
// D-Bus names. sm.puri.OSK0 is the interface Phosh-style shells and
// gnome-session expect of an on-screen keyboard; org.wildos.Keyboard adds
// what Settings needs (clear what the keyboard has learned).
class System : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool visible READ visible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(int height READ height WRITE setHeight NOTIFY visibleChanged)
    Q_PROPERTY(bool hiddenByRequest READ hiddenByRequest WRITE setHiddenByRequest NOTIFY hiddenByRequestChanged)
    Q_PROPERTY(QString layout READ layout NOTIFY settingsChanged)
    Q_PROPERTY(QString language READ language NOTIFY settingsChanged)
    Q_PROPERTY(QString currency READ currency NOTIFY settingsChanged)
    Q_PROPERTY(bool autocorrect READ autocorrect NOTIFY settingsChanged)
    Q_PROPERTY(bool autoCapitalise READ autoCapitalise NOTIFY settingsChanged)
    Q_PROPERTY(bool predictions READ predictions NOTIFY settingsChanged)
    Q_PROPERTY(bool learning READ learning NOTIFY settingsChanged)
    Q_PROPERTY(bool doubleSpaceFullStop READ doubleSpaceFullStop NOTIFY settingsChanged)
    Q_PROPERTY(bool haptics READ haptics NOTIFY settingsChanged)
    Q_PROPERTY(bool swipeTyping READ swipeTyping NOTIFY settingsChanged)
    // The letter shown above the finger (Settings > System > Keyboard).
    Q_PROPERTY(bool keyPopup READ keyPopup NOTIFY settingsChanged)
    Q_PROPERTY(int clipboardMinutes READ clipboardMinutes NOTIFY settingsChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion CONSTANT)
    Q_PROPERTY(bool traceText READ traceText CONSTANT)

public:
    explicit System(Predictor *predictor, QObject *parent = nullptr);

    bool visible() const { return m_visible; }
    void setVisible(bool visible);
    // The keys' height in pixels while shown, for a shell that keeps its own
    // fields above the keyboard.
    int height() const { return m_visible ? m_height : 0; }
    void setHeight(int height) { m_height = height; }
    bool hiddenByRequest() const { return m_hiddenByRequest; }
    void setHiddenByRequest(bool hidden);

    QString layout() const { return m_layout; }
    QString language() const { return m_language; }
    QString currency() const { return m_currency; }
    bool autocorrect() const { return m_autocorrect; }
    bool autoCapitalise() const { return m_autoCapitalise; }
    bool predictions() const { return m_predictions; }
    bool learning() const { return m_learning; }
    bool doubleSpaceFullStop() const { return m_doubleSpace; }
    bool haptics() const { return m_haptics; }
    bool swipeTyping() const { return m_swipe; }
    bool keyPopup() const { return m_keyPopup; }
    int clipboardMinutes() const { return m_clipMinutes; }
    bool reducedMotion() const { return m_reducedMotion; }
    // Development images only: the state trace may then include what is typed.
    bool traceText() const { return qEnvironmentVariableIsSet("WILD_KEYBOARD_TEST_TRACE"); }

    // Re-reads keyboard.conf; called each time a text field asks for the
    // keyboard, so a change in Settings applies to the next field.
    Q_INVOKABLE void reload();
    // Changes one keyboard.conf key (the settings panel, the suggestions pill).
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    Q_INVOKABLE void tick();
    void clearLearned();

signals:
    void visibleChanged();
    void hiddenByRequestChanged();
    void settingsChanged();

private:
    Predictor *m_predictor;
    bool m_visible = false;
    int m_height = 0;
    bool m_hiddenByRequest = false;
    QString m_layout;
    QString m_language;
    QString m_currency;
    bool m_autocorrect = true;
    bool m_autoCapitalise = true;
    bool m_predictions = true;
    bool m_learning = true;
    bool m_doubleSpace = true;
    bool m_haptics = true;
    bool m_swipe = true;
    bool m_keyPopup = true;
    bool m_keySound = false;
    int m_clipMinutes = 60;
    bool m_reducedMotion = false;
};

class OskAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "sm.puri.OSK0")
    Q_PROPERTY(bool Visible READ visible)

public:
    explicit OskAdaptor(System *system);
    bool visible() const;

public slots:
    void SetVisible(bool visible);

private:
    System *m_system;
};

class KeyboardAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Keyboard")
    Q_PROPERTY(bool Visible READ visible)
    Q_PROPERTY(int Height READ height)

public:
    explicit KeyboardAdaptor(System *system);
    bool visible() const;
    int height() const;

public slots:
    void ClearLearned();

private:
    System *m_system;
};

// Registers with gnome-session, which starts the keyboard as the session's
// input method component and waits for it to say it is up.
class SessionClient : public QObject
{
    Q_OBJECT

public:
    explicit SessionClient(QObject *parent = nullptr);

private slots:
    void queryEndSession(uint flags);
    void endSession(uint flags);
    void stop();

private:
    void respond();
    QString m_path;
};

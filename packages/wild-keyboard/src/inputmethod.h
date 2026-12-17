#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QtWaylandClient/QWaylandClientExtensionTemplate>

#include "qwayland-input-method-unstable-v2.h"
#include "qwayland-virtual-keyboard-unstable-v1.h"

#include <memory>

class InputMethodManager : public QWaylandClientExtensionTemplate<InputMethodManager>,
                           public QtWayland::zwp_input_method_manager_v2
{
public:
    InputMethodManager() : QWaylandClientExtensionTemplate(1) { initialize(); }
};

class VirtualKeyboardManager : public QWaylandClientExtensionTemplate<VirtualKeyboardManager>,
                               public QtWayland::zwp_virtual_keyboard_manager_v1
{
public:
    VirtualKeyboardManager() : QWaylandClientExtensionTemplate(1) { initialize(); }
};

class VirtualKeyboard : public QtWayland::zwp_virtual_keyboard_v1
{
public:
    explicit VirtualKeyboard(struct ::zwp_virtual_keyboard_v1 *object);
    ~VirtualKeyboard() override;
    void tap(uint32_t evdevKey);
    void tapWith(uint32_t evdevKey, uint32_t modifiers);
    void setShift(bool down);

private:
    QElapsedTimer m_clock;
};

// The keyboard's side of the text field: zwp_input_method_v2 for text and
// what the field is for, zwp_virtual_keyboard_v1 for the keys an app expects
// as key presses (backspace, return, arrows).
//
// textBefore is what the keyboard believes is before the cursor. It changes
// at once when the keyboard types, because the app's own report arrives a
// round trip later; the app's report wins when the user moved the cursor or
// the app changed the text itself.
class InputMethod : public QObject, public QtWayland::zwp_input_method_v2
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(int hint READ hint NOTIFY contentTypeChanged)
    Q_PROPERTY(int purpose READ purpose NOTIFY contentTypeChanged)
    Q_PROPERTY(QString textBefore READ textBefore NOTIFY textChanged)
    Q_PROPERTY(QString textAfter READ textAfter NOTIFY textChanged)
    Q_PROPERTY(bool surroundingKnown READ surroundingKnown NOTIFY textChanged)
    // Characters the app has selected (highlighted), as it last reported.
    Q_PROPERTY(int selectedLength READ selectedLength NOTIFY textChanged)
    Q_PROPERTY(bool traceLatency READ traceLatency CONSTANT)
    Q_PROPERTY(double lastEventTime MEMBER m_lastEventTime)

public:
    // zwp_text_input_v3 content hints and purposes.
    enum Hint {
        HintCompletion = 0x1, HintSpellcheck = 0x2, HintAutoCapitalization = 0x4,
        HintLowercase = 0x8, HintUppercase = 0x10, HintTitlecase = 0x20,
        HintHiddenText = 0x40, HintSensitiveData = 0x80, HintLatin = 0x100, HintMultiline = 0x200,
    };
    Q_ENUM(Hint)
    enum Purpose {
        Normal, Alpha, Digits, Number, Phone, Url, Email, Name, Password, Pin,
        Date, Time, DateTime, Terminal,
    };
    Q_ENUM(Purpose)

    explicit InputMethod(QObject *parent = nullptr);
    ~InputMethod() override;

    bool available() const { return m_available; }
    bool active() const { return m_active; }
    int hint() const { return m_hint; }
    int purpose() const { return m_purpose; }
    QString textBefore() const { return m_before; }
    QString textAfter() const { return m_after; }
    bool surroundingKnown() const { return m_surroundingKnown; }
    int selectedLength() const { return m_selectedLength; }
    bool traceLatency() const { return m_trace; }

    // Types text at the cursor.
    Q_INVOKABLE void insert(const QString &text);
    // Replaces the last `count` characters before the cursor with text.
    Q_INVOKABLE void replaceBefore(int count, const QString &text);
    Q_INVOKABLE void backspace();
    Q_INVOKABLE void enter();
    Q_INVOKABLE void arrow(int direction);
    // Grows (-1) or shrinks (+1) a selection a word at a time from the
    // cursor backwards, with the app's own word keys (Ctrl+Shift+arrow), so
    // the app highlights it; backspace then deletes it.
    Q_INVOKABLE void selectWord(int direction);
    Q_INVOKABLE void deleteSelection();
    // Milliseconds on the monotonic clock, comparable with input event times.
    Q_INVOKABLE double now() const;
    Q_INVOKABLE void trace(const QString &what, double eventTime) const;

signals:
    void availableChanged();
    void activeChanged();
    void contentTypeChanged();
    void textChanged();
    // A field asked for the keyboard: fresh after none had it, or again (the
    // same field tapped, or the app moving focus straight to another).
    void activated(bool fresh);

protected:
    void zwp_input_method_v2_activate() override;
    void zwp_input_method_v2_deactivate() override;
    void zwp_input_method_v2_surrounding_text(const QString &text, uint32_t cursor, uint32_t anchor) override;
    void zwp_input_method_v2_text_change_cause(uint32_t cause) override;
    void zwp_input_method_v2_content_type(uint32_t hint, uint32_t purpose) override;
    void zwp_input_method_v2_done() override;
    void zwp_input_method_v2_unavailable() override;

private:
    void bind();
    void flush();
    void dropBefore(int count);

    std::unique_ptr<InputMethodManager> m_manager;
    std::unique_ptr<VirtualKeyboardManager> m_vkManager;
    std::unique_ptr<VirtualKeyboard> m_vk;
    bool m_bound = false;
    int m_retries = 0;
    bool m_available = false;

    struct State {
        bool active = false;
        bool activated = false; // an activate came, even while already active
        bool hasSurrounding = false;
        QByteArray text;
        uint32_t cursor = 0;
        uint32_t anchor = 0;
        uint32_t cause = 0;
        uint32_t hint = 0;
        uint32_t purpose = 0;
    };
    State m_pending;
    uint32_t m_serial = 0;

    bool m_active = false;
    int m_hint = 0;
    int m_purpose = 0;
    QString m_before;
    QString m_after;
    bool m_surroundingKnown = false;
    bool m_selection = false;
    int m_selectedLength = 0;
    QElapsedTimer m_sinceTyped;
    QElapsedTimer m_sinceDeactivated;
    QTimer m_resync;
    bool m_held = false;
    QString m_heldBefore;
    QString m_heldAfter;
    bool m_trace = false;
    double m_lastEventTime = 0;
};

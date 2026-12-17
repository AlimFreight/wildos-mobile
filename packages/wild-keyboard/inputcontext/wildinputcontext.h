#pragma once

#include <QByteArray>
#include <QPointer>
#include <QRect>
#include <QTimer>
#include <QString>
#include <QtWaylandClient/QWaylandClientExtensionTemplate>
#include <qpa/qplatforminputcontext.h>

#include "qwayland-text-input-unstable-v3.h"

#include <memory>

class TextInputManager : public QWaylandClientExtensionTemplate<TextInputManager>,
                         public QtWayland::zwp_text_input_manager_v3
{
public:
    TextInputManager() : QWaylandClientExtensionTemplate(1) { initialize(); }
};

// Qt's input context for Wild OS: zwp_text_input_v3 driven by the focused
// field, as GTK does it. Qt's own (6.8) enables text input whenever a
// window has keyboard focus, so the on-screen keyboard would show over any
// Qt app, and its first commit carries no content type or surrounding
// text, so the compositor never passes them on. Here the text input is
// enabled only while an editable item has focus and the user has tapped it
// (or the app called Qt.inputMethod.show()), and every enable carries what
// the field is for and the text around the cursor.
class WildInputContext : public QPlatformInputContext, public QtWayland::zwp_text_input_v3
{
    Q_OBJECT

public:
    WildInputContext();
    ~WildInputContext() override;

    bool isValid() const override { return true; }
    bool hasCapability(Capability capability) const override;
    void setFocusObject(QObject *object) override;
    void update(Qt::InputMethodQueries queries) override;
    void reset() override;
    void commit() override;
    void showInputPanel() override;
    void hideInputPanel() override;
    bool isInputPanelVisible() const override { return m_enabled; }

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

    void zwp_text_input_v3_enter(struct ::wl_surface *surface) override;
    void zwp_text_input_v3_leave(struct ::wl_surface *surface) override;
    void zwp_text_input_v3_preedit_string(const QString &text, int32_t cursorBegin, int32_t cursorEnd) override;
    void zwp_text_input_v3_commit_string(const QString &text) override;
    void zwp_text_input_v3_delete_surrounding_text(uint32_t beforeLength, uint32_t afterLength) override;
    void zwp_text_input_v3_done(uint32_t serial) override;

private:
    void bind();
    void sync(bool force);
    bool sendState(Qt::InputMethodQueries queries, bool always);
    void send();
    struct ::wl_surface *focusSurface() const;

    std::unique_ptr<TextInputManager> m_manager;
    bool m_bound = false;
    struct ::wl_surface *m_entered = nullptr;
    bool m_enabled = false;
    bool m_asked = false; // the user tapped the field, or the app called show()
    QPointer<QObject> m_focus;
    uint32_t m_commits = 0;
    bool m_fromInputMethod = false;
    QTimer m_reshow;

    // What the compositor was last told, to send only changes.
    QByteArray m_surrounding;
    int m_cursor = -1;
    int m_anchor = -1;
    uint32_t m_hint = 0;
    uint32_t m_purpose = 0;
    QRect m_cursorRect;

    // Pending until done.
    QString m_preedit;
    int m_preeditBegin = 0;
    int m_preeditEnd = 0;
    QString m_commitText;
    uint32_t m_deleteBefore = 0;
    uint32_t m_deleteAfter = 0;
    QString m_shownPreedit;
};

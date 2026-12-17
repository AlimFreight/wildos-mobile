#include "wildinputcontext.h"

#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QInputMethodQueryEvent>
#include <QMouseEvent>
#include <QTouchEvent>
#include <QLoggingCategory>
#include <QTextCharFormat>
#include <QTimer>
#include <QWindow>
#include <qpa/qplatformnativeinterface.h>

Q_LOGGING_CATEGORY(lcWildIc, "wild.inputcontext")

namespace {
using TI = QtWayland::zwp_text_input_v3;

constexpr Qt::InputMethodQueries StateQueries = Qt::ImSurroundingText | Qt::ImCursorPosition
                                                | Qt::ImAnchorPosition | Qt::ImHints | Qt::ImCursorRectangle;
// The protocol caps a message at 4 KiB; the text around the cursor is cut
// to this much either side.
constexpr int SurroundingBytes = 1800;

wl_seat *seat()
{
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    return app ? app->seat() : nullptr;
}

struct ContentType {
    uint32_t hint = 0;
    uint32_t purpose = TI::content_purpose_normal;
};

ContentType contentType(Qt::InputMethodHints hints)
{
    ContentType t;
    if (!(hints & Qt::ImhNoAutoUppercase)) {
        t.hint |= TI::content_hint_auto_capitalization;
    }
    if (!(hints & Qt::ImhNoPredictiveText)) {
        t.hint |= TI::content_hint_completion | TI::content_hint_spellcheck;
    }
    if (hints & Qt::ImhHiddenText) {
        t.hint |= TI::content_hint_hidden_text;
    }
    if (hints & Qt::ImhSensitiveData) {
        t.hint |= TI::content_hint_sensitive_data;
    }
    if (hints & Qt::ImhUppercaseOnly) {
        t.hint |= TI::content_hint_uppercase;
    }
    if (hints & Qt::ImhLowercaseOnly) {
        t.hint |= TI::content_hint_lowercase;
    }
    if (hints & Qt::ImhLatinOnly) {
        t.hint |= TI::content_hint_latin;
    }
    if (hints & Qt::ImhMultiLine) {
        t.hint |= TI::content_hint_multiline;
    }

    if ((hints & Qt::ImhHiddenText) && (hints & (Qt::ImhSensitiveData | Qt::ImhNoPredictiveText))) {
        t.purpose = (hints & Qt::ImhDigitsOnly) ? TI::content_purpose_pin : TI::content_purpose_password;
        t.hint &= ~uint32_t(TI::content_hint_completion | TI::content_hint_spellcheck
                            | TI::content_hint_auto_capitalization);
    } else if (hints & Qt::ImhDigitsOnly) {
        t.purpose = TI::content_purpose_digits;
    } else if (hints & Qt::ImhFormattedNumbersOnly) {
        t.purpose = TI::content_purpose_number;
    } else if (hints & Qt::ImhDialableCharactersOnly) {
        t.purpose = TI::content_purpose_phone;
    } else if (hints & Qt::ImhEmailCharactersOnly) {
        t.purpose = TI::content_purpose_email;
    } else if (hints & Qt::ImhUrlCharactersOnly) {
        t.purpose = TI::content_purpose_url;
    } else if ((hints & Qt::ImhDate) && (hints & Qt::ImhTime)) {
        t.purpose = TI::content_purpose_datetime;
    } else if (hints & Qt::ImhDate) {
        t.purpose = TI::content_purpose_date;
    } else if (hints & Qt::ImhTime) {
        t.purpose = TI::content_purpose_time;
    }
    if (t.purpose == TI::content_purpose_email || t.purpose == TI::content_purpose_url) {
        t.hint &= ~uint32_t(TI::content_hint_auto_capitalization);
    }
    return t;
}

// Byte offset in UTF-8 <-> character offset in UTF-16.
int bytesToChars(const QByteArray &utf8, int bytes)
{
    return QString::fromUtf8(utf8.left(qBound(0, bytes, int(utf8.size())))).size();
}
} // namespace

WildInputContext::WildInputContext()
{
    m_manager = std::make_unique<TextInputManager>();
    connect(m_manager.get(), &TextInputManager::activeChanged, this, &WildInputContext::bind);
    bind();
    // To see taps on the focused field (below).
    qApp->installEventFilter(this);
    // The item's own request and the tap seen here come together; one
    // enable answers both.
    m_reshow.setSingleShot(true);
    m_reshow.setInterval(0);
    connect(&m_reshow, &QTimer::timeout, this, [this] { sync(true); });
    // Another window (or none) taking focus, the app's window hiding: the
    // field no longer has the keyboard.
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this] { sync(false); });
}

WildInputContext::~WildInputContext()
{
    if (m_bound) {
        destroy();
    }
}

void WildInputContext::bind()
{
    if (m_bound || !m_manager->isActive() || !seat()) {
        return;
    }
    init(m_manager->get_text_input(seat()));
    m_bound = true;
}

bool WildInputContext::hasCapability(Capability capability) const
{
    return capability == HiddenTextCapability;
}

wl_surface *WildInputContext::focusSurface() const
{
    QWindow *window = QGuiApplication::focusWindow();
    if (!window || !window->handle()) {
        return nullptr;
    }
    return static_cast<wl_surface *>(
        QGuiApplication::platformNativeInterface()->nativeResourceForWindow("surface", window));
}

void WildInputContext::setFocusObject(QObject *object)
{
    const bool changed = object != m_focus;
    m_focus = object;
    if (changed && !(m_enabled && inputMethodAccepted())) {
        // Focus that arrives without a tap (a page focusing its first field)
        // does not bring the keyboard up; moving on from a field that has it
        // (return to the next field) keeps it.
        m_asked = false;
    }
    sync(changed);
}

// Enabled exactly while the window with keyboard focus has an editable
// item focused. A different field is a fresh enable, which tells the
// keyboard to start over (and to come back if it had been put away).
void WildInputContext::sync(bool force)
{
    if (!m_bound) {
        return;
    }
    const bool want = m_asked && m_entered && m_focus && inputMethodAccepted() && focusSurface() == m_entered;
    if (want && (!m_enabled || force)) {
        if (m_enabled) {
            // The compositor treats an enable while enabled as an update, so
            // the keyboard would not hear of the new field or the tap.
            disable();
            send();
        }
        enable();
        m_enabled = true;
        m_surrounding.clear();
        m_cursor = m_anchor = -1;
        m_hint = 0;
        m_purpose = 0;
        m_cursorRect = QRect();
        // The compositor takes only the state sent with the enable, so all
        // of it goes in this commit.
        sendState(StateQueries, true);
        send();
    } else if (!want && m_enabled) {
        disable();
        m_enabled = false;
        send();
    }
}

bool WildInputContext::sendState(Qt::InputMethodQueries queries, bool always)
{
    QObject *focus = m_focus;
    if (!focus) {
        return false;
    }
    QInputMethodQueryEvent query(queries);
    QCoreApplication::sendEvent(focus, &query);
    bool sent = false;

    if (queries & (Qt::ImSurroundingText | Qt::ImCursorPosition | Qt::ImAnchorPosition)) {
        // A password or PIN never leaves the app: the keyboard is told the
        // field is empty, as Android does for hidden text.
        QInputMethodQueryEvent hints(Qt::ImHints);
        QCoreApplication::sendEvent(focus, &hints);
        const bool hidden = Qt::InputMethodHints(hints.value(Qt::ImHints).toInt())
                            & (Qt::ImhHiddenText | Qt::ImhSensitiveData);
        const QString text = hidden ? QString() : query.value(Qt::ImSurroundingText).toString();
        const int cursor = qBound(0, query.value(Qt::ImCursorPosition).toInt(), int(text.size()));
        const int anchor = qBound(0, query.value(Qt::ImAnchorPosition).toInt(), int(text.size()));
        QByteArray before = text.left(qMin(cursor, anchor)).toUtf8();
        QByteArray selected = text.mid(qMin(cursor, anchor), qAbs(cursor - anchor)).toUtf8();
        QByteArray after = text.mid(qMax(cursor, anchor)).toUtf8();
        if (before.size() > SurroundingBytes) {
            before = before.right(SurroundingBytes);
            // Do not start in the middle of a character.
            while (!before.isEmpty() && (uchar(before.at(0)) & 0xC0) == 0x80) {
                before.remove(0, 1);
            }
        }
        if (after.size() > SurroundingBytes) {
            after.truncate(SurroundingBytes);
            while (!after.isEmpty() && (uchar(after.back()) & 0xC0) == 0x80) {
                after.chop(1);
            }
        }
        selected = selected.left(SurroundingBytes);
        const QByteArray all = before + selected + after;
        const int c = int(cursor <= anchor ? before.size() : before.size() + selected.size());
        const int a = int(cursor <= anchor ? before.size() + selected.size() : before.size());
        if (always || all != m_surrounding || c != m_cursor || a != m_anchor) {
            set_surrounding_text(QString::fromUtf8(all), c, a);
            // Lengths only: what people type stays out of the journal.
            qCDebug(lcWildIc) << "sent surrounding of" << all.size() << "bytes, cursor" << c << "anchor" << a;
            m_surrounding = all;
            m_cursor = c;
            m_anchor = a;
            sent = true;
        }
    }
    if (queries & Qt::ImHints) {
        const ContentType t = contentType(Qt::InputMethodHints(query.value(Qt::ImHints).toInt()));
        if (always || t.hint != m_hint || t.purpose != m_purpose) {
            set_content_type(t.hint, t.purpose);
            m_hint = t.hint;
            m_purpose = t.purpose;
            sent = true;
        }
    }
    if (queries & Qt::ImCursorRectangle) {
        QWindow *window = QGuiApplication::focusWindow();
        const QRect r = query.value(Qt::ImCursorRectangle).toRect();
        const QRect rect = window ? QGuiApplication::inputMethod()->inputItemTransform().mapRect(r) : QRect();
        if (always || rect != m_cursorRect) {
            set_cursor_rectangle(rect.x(), rect.y(), rect.width(), rect.height());
            m_cursorRect = rect;
            sent = true;
        }
    }
    if (sent) {
        set_text_change_cause(m_fromInputMethod ? TI::change_cause_input_method : TI::change_cause_other);
    }
    return sent;
}

void WildInputContext::send()
{
    QtWayland::zwp_text_input_v3::commit();
    ++m_commits;
}

void WildInputContext::update(Qt::InputMethodQueries queries)
{
    if (!m_enabled) {
        // The item may have just become editable (or stopped being).
        sync(false);
        return;
    }
    if (!inputMethodAccepted()) {
        sync(false);
        return;
    }
    if (sendState(queries & StateQueries, false)) {
        send();
    }
}

void WildInputContext::reset()
{
    // A preedit the app is about to drop: keep it as text, as the user
    // typed it.
    if (!m_shownPreedit.isEmpty() && m_focus) {
        QInputMethodEvent event;
        event.setCommitString(m_shownPreedit);
        m_shownPreedit.clear();
        QCoreApplication::sendEvent(m_focus, &event);
    }
}

void WildInputContext::commit()
{
    reset();
}

void WildInputContext::showInputPanel()
{
    m_asked = true;
    // A tap on a field that already has focus: enabling again asks the
    // keyboard to come back if the user put it away.
    m_reshow.start();
}

void WildInputContext::hideInputPanel()
{
    m_asked = false;
    if (m_enabled) {
        disable();
        m_enabled = false;
        send();
    }
}

void WildInputContext::zwp_text_input_v3_enter(struct ::wl_surface *surface)
{
    m_entered = surface;
    sync(true);
}

void WildInputContext::zwp_text_input_v3_leave(struct ::wl_surface *surface)
{
    if (surface != m_entered) {
        return;
    }
    m_entered = nullptr;
    // Coming back to the window (a panel reopened, an app switched back to)
    // waits for a tap again.
    m_asked = false;
    if (m_enabled) {
        disable();
        m_enabled = false;
        send();
    }
    m_shownPreedit.clear();
}

void WildInputContext::zwp_text_input_v3_preedit_string(const QString &text, int32_t cursorBegin, int32_t cursorEnd)
{
    m_preedit = text;
    m_preeditBegin = cursorBegin;
    m_preeditEnd = cursorEnd;
}

void WildInputContext::zwp_text_input_v3_commit_string(const QString &text)
{
    m_commitText = text;
}

void WildInputContext::zwp_text_input_v3_delete_surrounding_text(uint32_t beforeLength, uint32_t afterLength)
{
    m_deleteBefore = beforeLength;
    m_deleteAfter = afterLength;
}

void WildInputContext::zwp_text_input_v3_done(uint32_t)
{
    const QString preedit = m_preedit;
    const QString commitText = m_commitText;
    const uint32_t deleteBefore = m_deleteBefore;
    const uint32_t deleteAfter = m_deleteAfter;
    const int preeditBegin = m_preeditBegin;
    const int preeditEnd = m_preeditEnd;
    m_preedit.clear();
    m_commitText.clear();
    m_deleteBefore = m_deleteAfter = 0;

    QObject *focus = m_focus;
    if (!focus || !m_enabled) {
        return;
    }

    QList<QInputMethodEvent::Attribute> attributes;
    if (!preedit.isEmpty()) {
        QTextCharFormat format;
        format.setFontUnderline(true);
        attributes.append({QInputMethodEvent::TextFormat, 0, int(preedit.size()), format});
        const int cursor = preeditBegin < 0 ? -1 : bytesToChars(preedit.toUtf8(), preeditBegin);
        attributes.append({QInputMethodEvent::Cursor, qMax(0, cursor), cursor < 0 ? 0 : 1, QVariant()});
        Q_UNUSED(preeditEnd);
    }
    QInputMethodEvent event(preedit, attributes);
    if (!commitText.isEmpty() || deleteBefore || deleteAfter) {
        // Lengths arrive in bytes of the text the compositor was given.
        const int cursorChars = bytesToChars(m_surrounding, m_cursor);
        const int before = cursorChars - bytesToChars(m_surrounding, m_cursor - int(deleteBefore));
        const int after = bytesToChars(m_surrounding, m_cursor + int(deleteAfter)) - cursorChars;
        event.setCommitString(commitText, -before, before + after);
        qCDebug(lcWildIc) << "done: commit" << commitText << "delete" << deleteBefore << deleteAfter
                          << "chars" << before << after << "surrounding" << m_surrounding << m_cursor;
    }
    m_shownPreedit = preedit;

    m_fromInputMethod = true;
    QCoreApplication::sendEvent(focus, &event);
    // The item reports its new state (update()) as a result of the event,
    // now or within this turn of the event loop; that report is the input
    // method's doing.
    QTimer::singleShot(0, this, [this] { m_fromInputMethod = false; });
}

// Taps in the focused window. On the focused field: enabling again asks the
// keyboard to come back if the user put it away (items do not always say
// so themselves; Qt Quick's TextEdit asks only when it gains focus). On
// nothing in particular (empty space, the background, a list's blank
// area): the keyboard goes, as on other phones, though the field keeps its
// focus for a hardware keyboard and a tap brings the keys back. A tap
// that something took (a button, a link) leaves the keyboard where it is,
// so sending a message does not close it.
bool WildInputContext::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() != QEvent::MouseButtonRelease && event->type() != QEvent::TouchEnd) {
        return false;
    }
    if (!object->isWindowType() || object != QGuiApplication::focusWindow()) {
        return false;
    }
    auto *pointer = static_cast<QPointerEvent *>(event);
    if (pointer->points().isEmpty()) {
        return false;
    }
    const QEventPoint &point = pointer->points().first();
    if (!inputMethodAccepted()) {
        // On touch, Qt Quick gives a field focus when the finger lifts
        // (QStyleHints::setFocusOnTouchRelease), after this filter has run:
        // nothing editable has focus yet. Look again once the release has
        // been delivered; a field that took focus from this tap asks for
        // the keyboard.
        const QPointF at = point.position();
        QTimer::singleShot(0, this, [this, at] {
            if (!inputMethodAccepted()) {
                return;
            }
            const QRectF field = QGuiApplication::inputMethod()->inputItemClipRectangle().adjusted(-12, -12, 12, 12);
            if (field.contains(at)) {
                m_asked = true;
                sync(true);
            }
        });
        return false;
    }
    // A finger's width around the field counts as the field.
    const QRectF field = QGuiApplication::inputMethod()->inputItemClipRectangle().adjusted(-12, -12, 12, 12);
    if (field.contains(point.position())) {
        m_asked = true;
        m_reshow.start();
        return false;
    }
    // Who took the press: an exclusive grab (MouseArea, a control) or a
    // passive one (TapHandler). A Flickable takes presses nothing else
    // wanted, so it counts as empty space.
    auto taken = [](QObject *o) { return o && !o->inherits("QQuickFlickable"); };
    bool handled = taken(pointer->exclusiveGrabber(point));
    for (const auto &passive : pointer->passiveGrabbers(point)) {
        handled = handled || taken(passive.data());
    }
    if (m_enabled && !handled) {
        m_reshow.stop();
        hideInputPanel();
    }
    return false;
}

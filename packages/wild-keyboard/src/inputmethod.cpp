#include "inputmethod.h"

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QTextBoundaryFinder>
#include <QTimer>

#include <cmath>
#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

Q_LOGGING_CATEGORY(lcIm, "wild.keyboard.im")

namespace {
// How long after the keyboard types the app's report of the text is taken
// to be an echo of an earlier state rather than news.
constexpr int EchoWindowMs = 400;
// What the keyboard keeps of the text before the cursor; enough for the
// current sentence.
constexpr int KeepChars = 200;

wl_display *display()
{
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    return app ? app->display() : nullptr;
}

wl_seat *seat()
{
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    return app ? app->seat() : nullptr;
}

int previousGrapheme(const QString &text)
{
    if (text.isEmpty()) {
        return 0;
    }
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    finder.setPosition(text.size());
    const int start = finder.toPreviousBoundary();
    return start < 0 ? 1 : text.size() - start;
}
} // namespace

VirtualKeyboard::VirtualKeyboard(struct ::zwp_virtual_keyboard_v1 *object)
    : QtWayland::zwp_virtual_keyboard_v1(object)
{
    m_clock.start();
    // A plain US keymap: the virtual keyboard only sends keys that mean the
    // same in every layout (backspace, return, arrows). Text goes through the
    // input method, so the layout never matters for letters.
    xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    const xkb_rule_names names {"evdev", "pc105", "us", "", ""};
    xkb_keymap *km = ctx ? xkb_keymap_new_from_names(ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS) : nullptr;
    char *text = km ? xkb_keymap_get_as_string(km, XKB_KEYMAP_FORMAT_TEXT_V1) : nullptr;
    if (text) {
        const size_t size = strlen(text) + 1;
        const int fd = memfd_create("wild-keyboard-keymap", MFD_CLOEXEC);
        if (fd >= 0 && write(fd, text, size) == ssize_t(size)) {
            keymap(1 /* WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 */, fd, size);
        }
        if (fd >= 0) {
            close(fd);
        }
        free(text);
    } else {
        qCWarning(lcIm) << "no xkb keymap; backspace and return will not reach apps";
    }
    if (km) {
        xkb_keymap_unref(km);
    }
    if (ctx) {
        xkb_context_unref(ctx);
    }
}

VirtualKeyboard::~VirtualKeyboard()
{
    destroy();
}

void VirtualKeyboard::tap(uint32_t evdevKey)
{
    const uint32_t t = uint32_t(m_clock.elapsed());
    key(t, evdevKey, 1);
    key(t, evdevKey, 0);
}

void VirtualKeyboard::tapWith(uint32_t evdevKey, uint32_t mods)
{
    modifiers(mods, 0, 0, 0);
    tap(evdevKey);
    modifiers(0, 0, 0, 0);
}

void VirtualKeyboard::setShift(bool down)
{
    // Shift is the first modifier bit in every xkb keymap.
    modifiers(down ? 1 : 0, 0, 0, 0);
}

InputMethod::InputMethod(QObject *parent)
    : QObject(parent)
    , m_trace(qEnvironmentVariableIsSet("WILD_KEYBOARD_TRACE"))
{
    m_resync.setSingleShot(true);
    m_resync.setInterval(EchoWindowMs);
    connect(&m_resync, &QTimer::timeout, this, [this] {
        if (m_held && m_active) {
            m_before = m_heldBefore;
            m_after = m_heldAfter;
            m_held = false;
            emit textChanged();
        }
    });
    if (QGuiApplication::platformName() != QLatin1String("wayland")) {
        return; // a screenshot off screen: nothing to type into
    }
    m_manager = std::make_unique<InputMethodManager>();
    m_vkManager = std::make_unique<VirtualKeyboardManager>();
    connect(m_manager.get(), &InputMethodManager::activeChanged, this, &InputMethod::bind);
    connect(m_vkManager.get(), &VirtualKeyboardManager::activeChanged, this, &InputMethod::bind);
    QTimer::singleShot(0, this, &InputMethod::bind);
}

InputMethod::~InputMethod()
{
    if (m_bound) {
        destroy();
    }
}

void InputMethod::bind()
{
    if (m_bound || !m_manager || !m_manager->isActive() || !m_vkManager->isActive() || !seat()) {
        return;
    }
    init(m_manager->get_input_method(seat()));
    if (!m_vk) {
        m_vk = std::make_unique<VirtualKeyboard>(m_vkManager->create_virtual_keyboard(seat()));
    }
    m_bound = true;
    m_available = true;
    emit availableChanged();
    flush();
    qCInfo(lcIm) << "input method bound";
}

void InputMethod::zwp_input_method_v2_activate()
{
    // Every activation starts from a clean state (protocol requirement).
    m_pending = State();
    m_pending.active = true;
    m_pending.activated = true;
}

void InputMethod::zwp_input_method_v2_deactivate()
{
    m_pending.active = false;
}

void InputMethod::zwp_input_method_v2_surrounding_text(const QString &text, uint32_t cursor, uint32_t anchor)
{
    m_pending.hasSurrounding = true;
    m_pending.text = text.toUtf8();
    m_pending.cursor = cursor;
    m_pending.anchor = anchor;
}

void InputMethod::zwp_input_method_v2_text_change_cause(uint32_t cause)
{
    m_pending.cause = cause;
}

void InputMethod::zwp_input_method_v2_content_type(uint32_t hint, uint32_t purpose)
{
    m_pending.hint = hint;
    m_pending.purpose = purpose;
}

void InputMethod::zwp_input_method_v2_done()
{
    ++m_serial;
    qCDebug(lcIm) << "done: active" << m_pending.active << "surrounding" << m_pending.hasSurrounding
                  << m_pending.cursor << "cause" << m_pending.cause << "hint" << m_pending.hint
                  << "purpose" << m_pending.purpose;
    const bool wasActive = m_active;
    m_active = m_pending.active;
    // An app moving focus to another field, or a field tapped again, turns
    // the input method off and on within a moment: the same session.
    const bool fresh = m_active && !wasActive
                       && (!m_sinceDeactivated.isValid() || m_sinceDeactivated.elapsed() > 250);

    if (m_active && !wasActive) {
        m_before.clear();
        m_after.clear();
        m_surroundingKnown = false;
        m_held = false;
    }
    if (m_active && m_pending.hasSurrounding) {
        const QString before = QString::fromUtf8(m_pending.text.left(m_pending.cursor)).right(KeepChars);
        const QString after = QString::fromUtf8(m_pending.text.mid(m_pending.cursor));
        // While the user types quickly the app's report trails the keyboard
        // by a key or two; taking it would undo letters already counted. It
        // is held and applied once typing pauses, so a real difference (the
        // app refused a character) still wins.
        const bool typing = m_sinceTyped.isValid() && m_sinceTyped.elapsed() < EchoWindowMs;
        if (typing && before != m_before) {
            m_heldBefore = before;
            m_heldAfter = after;
            m_held = true;
            m_resync.start();
        } else {
            m_before = before;
            m_after = after;
            m_held = false;
        }
        m_selection = m_pending.cursor != m_pending.anchor;
        m_selectedLength = int(QString::fromUtf8(m_pending.text.mid(qMin(m_pending.cursor, m_pending.anchor),
                                                                    qAbs(int(m_pending.cursor) - int(m_pending.anchor))))
                                   .size());
        m_surroundingKnown = true;
        m_pending.hasSurrounding = false;
    }
    if (m_hint != int(m_pending.hint) || m_purpose != int(m_pending.purpose)) {
        m_hint = int(m_pending.hint);
        m_purpose = int(m_pending.purpose);
        emit contentTypeChanged();
    }
    if (m_active != wasActive) {
        emit activeChanged();
    }
    if (!m_active && wasActive) {
        m_sinceDeactivated.start();
    }
    if (m_active && m_pending.activated) {
        m_pending.activated = false;
        emit activated(fresh);
    }
    emit textChanged();
}

void InputMethod::zwp_input_method_v2_unavailable()
{
    // Another keyboard holds the seat's input method.
    if (m_available || m_retries == 0) {
        qCWarning(lcIm) << "input method unavailable: another on-screen keyboard is running";
    }
    m_available = false;
    emit availableChanged();
    if (m_active) {
        m_active = false;
        emit activeChanged();
    }
    // The other keyboard may be on its way out (it gave up sm.puri.OSK0 to
    // us); ask again until the seat is free.
    destroy();
    m_bound = false;
    ++m_retries;
    QTimer::singleShot(m_retries < 10 ? 1000 : 10000, this, &InputMethod::bind);
}

void InputMethod::flush()
{
    // Sent now rather than when the event loop next idles: this is the
    // keypress's whole path to the app.
    if (wl_display *d = display()) {
        wl_display_flush(d);
    }
}

void InputMethod::dropBefore(int count)
{
    m_before.chop(qMin(count, int(m_before.size())));
}

void InputMethod::insert(const QString &text)
{
    if (!m_bound || !m_active || text.isEmpty()) {
        return;
    }
    commit_string(text);
    commit(m_serial);
    flush();
    m_before = (m_before + text).right(KeepChars);
    m_sinceTyped.restart();
    if (m_held) {
        m_resync.start();
    }
    emit textChanged();
}

void InputMethod::replaceBefore(int count, const QString &text)
{
    if (!m_bound || !m_active) {
        return;
    }
    count = qMin(count, int(m_before.size()));
    // Measured on the keyboard's own copy of the text: an app that does
    // not report its text still knows its own and applies the lengths to it.
    if (count > 0) {
        delete_surrounding_text(uint32_t(m_before.right(count).toUtf8().size()), 0);
    }
    if (!text.isEmpty()) {
        commit_string(text);
    }
    commit(m_serial);
    flush();
    dropBefore(count);
    m_before = (m_before + text).right(KeepChars);
    m_sinceTyped.restart();
    if (m_held) {
        m_resync.start();
    }
    emit textChanged();
}

void InputMethod::backspace()
{
    if (!m_bound || !m_active) {
        return;
    }
    const int count = previousGrapheme(m_before);
    if (m_surroundingKnown && !m_selection && count > 0) {
        // Through the input method, like the letters: apps apply key
        // presses later than input method text, so a key here could land
        // after the next letter.
        delete_surrounding_text(uint32_t(m_before.right(count).toUtf8().size()), 0);
        commit(m_serial);
    } else {
        // A selection to delete, or text the keyboard cannot see.
        m_vk->tap(KEY_BACKSPACE);
    }
    flush();
    dropBefore(count);
    m_sinceTyped.restart();
    if (m_held) {
        m_resync.start();
    }
    emit textChanged();
}

void InputMethod::enter()
{
    if (!m_bound || !m_active) {
        return;
    }
    m_vk->tap(KEY_ENTER);
    flush();
    m_before = (m_before + QLatin1Char('\n')).right(KeepChars);
    m_sinceTyped.restart();
    if (m_held) {
        m_resync.start();
    }
    emit textChanged();
}

void InputMethod::arrow(int direction)
{
    if (!m_bound || !m_active) {
        return;
    }
    m_vk->tap(direction < 0 ? KEY_LEFT : KEY_RIGHT);
    flush();
    // Where the cursor lands is the app's to say; forget the local copy so
    // the next report is taken as it is.
    m_sinceTyped.invalidate();
}

void InputMethod::selectWord(int direction)
{
    if (!m_bound || !m_active) {
        return;
    }
    // Shift and Control are the first and third modifiers in every xkb keymap.
    m_vk->tapWith(direction < 0 ? KEY_LEFT : KEY_RIGHT, (1 << 0) | (1 << 2));
    flush();
    m_sinceTyped.invalidate();
}

void InputMethod::deleteSelection()
{
    if (!m_bound || !m_active) {
        return;
    }
    m_vk->tap(KEY_BACKSPACE);
    flush();
    m_sinceTyped.invalidate();
}

double InputMethod::now() const
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return double(ts.tv_sec) * 1000.0 + double(ts.tv_nsec) / 1e6;
}

void InputMethod::trace(const QString &what, double eventTime) const
{
    if (!m_trace) {
        return;
    }
    // Wayland event times are milliseconds on the monotonic clock, cut to
    // 32 bits.
    const double t = now();
    const double since = eventTime > 0 ? std::fmod(t, 4294967296.0) - eventTime : -1;
    qCInfo(lcIm).noquote() << QStringLiteral("trace %1 at %2 ms, %3 ms after the input event")
                                  .arg(what).arg(t, 0, 'f', 2).arg(since, 0, 'f', 2);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// The emulator: libvterm's screen plus the scrollback libvterm leaves to
// its user, and the escape sequences Terminal's own shell setup sends
// (OSC 7 for the folder, OSC 777 for the command just run).
#pragma once

#include <QByteArray>
#include <QString>

#include <deque>
#include <functional>
#include <vector>

extern "C" {
#include <vterm.h>
}

class TermEngine
{
public:
    TermEngine(int rows, int cols, int scrollback = 5000);
    ~TermEngine();
    TermEngine(const TermEngine &) = delete;
    TermEngine &operator=(const TermEngine &) = delete;

    void feed(const QByteArray &bytes);
    void resize(int rows, int cols);
    int rows() const { return m_rows; }
    int cols() const { return m_cols; }

    // Lines below 0 are scrollback, -1 the newest of them.
    int scrollback() const { return int(m_sb.size()); }
    bool cell(int line, int col, VTermScreenCell *out) const;
    QString lineText(int line) const;
    // From (line0, col0) up to and including (line1, col1), in reading order.
    QString text(int line0, int col0, int line1, int col1) const;
    // The word under a cell, as columns [first, last]; false on a blank.
    bool wordAt(int line, int col, int *first, int *last) const;

    VTermPos cursor() const;
    bool cursorVisible() const { return m_cursorVisible; }
    bool altScreen() const { return m_altScreen; }
    bool mouseReporting() const { return m_mouse != VTERM_PROP_MOUSE_NONE; }
    QString title() const { return m_title; }
    QString cwd() const { return m_cwd; }
    // Lines that went into the scrollback since the engine was made.
    quint64 pushed() const { return m_pushed; }

    void key(VTermKey key, VTermModifier mod = VTERM_MOD_NONE);
    void unichar(uint32_t c, VTermModifier mod = VTERM_MOD_NONE);
    void paste(const QString &text);
    void wheel(bool up, int line, int col);

    std::function<void(const char *, size_t)> onOutput;
    std::function<void()> onDamage;
    std::function<void()> onBell;
    std::function<void(const QString &)> onTitle;
    std::function<void(const QString &)> onCwd;
    // Bash's "history 1" line at each prompt ("  12  ls -la"), split into
    // its number and command; 0 and nothing while the history is empty.
    std::function<void(int, const QString &)> onCommand;

private:
    static int damage(VTermRect, void *user);
    static int moverect(VTermRect, VTermRect, void *user);
    static int movecursor(VTermPos, VTermPos, int visible, void *user);
    static int settermprop(VTermProp prop, VTermValue *val, void *user);
    static int bell(void *user);
    static int pushline(int cols, const VTermScreenCell *cells, void *user);
    static int popline(int cols, VTermScreenCell *cells, void *user);
    static int clearScrollback(void *user);
    static int osc(int command, VTermStringFragment frag, void *user);
    static void output(const char *s, size_t len, void *user);
    void handleOsc(int command, const QByteArray &data);
    VTermScreenCell blank() const;

    VTerm *m_vt = nullptr;
    VTermScreen *m_screen = nullptr;
    VTermState *m_state = nullptr;
    int m_rows;
    int m_cols;
    size_t m_max;
    std::deque<std::vector<VTermScreenCell>> m_sb;
    quint64 m_pushed = 0;
    bool m_cursorVisible = true;
    bool m_altScreen = false;
    int m_mouse = VTERM_PROP_MOUSE_NONE;
    QString m_title;
    QByteArray m_titleBuf;
    QString m_cwd;
    QByteArray m_oscBuf;
};

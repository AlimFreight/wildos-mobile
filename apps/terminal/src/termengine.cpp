// SPDX-License-Identifier: GPL-3.0-or-later
#include "termengine.h"

#include <QUrl>

#include <algorithm>

TermEngine::TermEngine(int rows, int cols, int scrollback)
    : m_rows(std::max(1, rows)), m_cols(std::max(1, cols)), m_max(size_t(std::max(0, scrollback)))
{
    m_vt = vterm_new(m_rows, m_cols);
    vterm_set_utf8(m_vt, 1);
    vterm_output_set_callback(m_vt, &TermEngine::output, this);
    m_state = vterm_obtain_state(m_vt);
    // Bold text in the eight basic colours uses their bright pair, as
    // xterm and every terminal people are used to do.
    vterm_state_set_bold_highbright(m_state, 1);
    m_screen = vterm_obtain_screen(m_vt);

    static const VTermScreenCallbacks callbacks = {
        &TermEngine::damage,
        &TermEngine::moverect,
        &TermEngine::movecursor,
        &TermEngine::settermprop,
        &TermEngine::bell,
        nullptr,
        &TermEngine::pushline,
        &TermEngine::popline,
        &TermEngine::clearScrollback,
    };
    vterm_screen_set_callbacks(m_screen, &callbacks, this);
    static const VTermStateFallbacks fallbacks = {
        nullptr, nullptr, &TermEngine::osc, nullptr, nullptr, nullptr, nullptr,
    };
    vterm_screen_set_unrecognised_fallbacks(m_screen, &fallbacks, this);
    vterm_screen_enable_altscreen(m_screen, 1);
    // Turning the phone rewraps long lines instead of cutting them.
    vterm_screen_enable_reflow(m_screen, true);
    vterm_screen_set_damage_merge(m_screen, VTERM_DAMAGE_SCROLL);
    vterm_screen_reset(m_screen, 1);
}

TermEngine::~TermEngine()
{
    vterm_free(m_vt);
}

void TermEngine::feed(const QByteArray &bytes)
{
    if (bytes.isEmpty()) {
        return;
    }
    vterm_input_write(m_vt, bytes.constData(), size_t(bytes.size()));
    vterm_screen_flush_damage(m_screen);
}

void TermEngine::resize(int rows, int cols)
{
    rows = std::max(1, rows);
    cols = std::max(1, cols);
    if (rows == m_rows && cols == m_cols) {
        return;
    }
    m_rows = rows;
    m_cols = cols;
    vterm_set_size(m_vt, rows, cols);
    vterm_screen_flush_damage(m_screen);
    if (onDamage) {
        onDamage();
    }
}

VTermScreenCell TermEngine::blank() const
{
    VTermScreenCell c{};
    c.width = 1;
    vterm_state_get_default_colors(m_state, &c.fg, &c.bg);
    c.fg.type |= VTERM_COLOR_DEFAULT_FG;
    c.bg.type |= VTERM_COLOR_DEFAULT_BG;
    return c;
}

bool TermEngine::cell(int line, int col, VTermScreenCell *out) const
{
    if (col < 0 || col >= m_cols || line >= m_rows || line < -scrollback()) {
        return false;
    }
    if (line >= 0) {
        return vterm_screen_get_cell(m_screen, VTermPos{line, col}, out) != 0;
    }
    const auto &row = m_sb[m_sb.size() - size_t(-line)];
    *out = col < int(row.size()) ? row[size_t(col)] : blank();
    return true;
}

QString TermEngine::lineText(int line) const
{
    return text(line, 0, line, m_cols - 1);
}

QString TermEngine::text(int line0, int col0, int line1, int col1) const
{
    if (line1 < line0 || (line1 == line0 && col1 < col0)) {
        std::swap(line0, line1);
        std::swap(col0, col1);
    }
    QString all;
    for (int line = line0; line <= line1; ++line) {
        const int from = line == line0 ? col0 : 0;
        const int to = line == line1 ? col1 : m_cols - 1;
        QString row;
        VTermScreenCell c;
        for (int col = from; col <= to; ++col) {
            if (!cell(line, col, &c)) {
                break;
            }
            // The right half of a wide character.
            if (c.chars[0] == uint32_t(-1)) {
                continue;
            }
            if (c.chars[0] == 0) {
                row += QLatin1Char(' ');
                continue;
            }
            for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && c.chars[i]; ++i) {
                const char32_t ch = c.chars[i];
                row += QString::fromUcs4(&ch, 1);
            }
        }
        // Trailing blanks are the screen's, not the text's.
        while (row.endsWith(QLatin1Char(' '))) {
            row.chop(1);
        }
        all += row;
        if (line != line1) {
            all += QLatin1Char('\n');
        }
    }
    return all;
}

bool TermEngine::wordAt(int line, int col, int *first, int *last) const
{
    // Paths, addresses and options stay whole: only spaces, quotes and
    // brackets end a word.
    static const QString stops = QStringLiteral(" \t\"'`()[]{}<>|;,");
    auto isWord = [&](int c) {
        VTermScreenCell cl;
        if (!cell(line, c, &cl) || cl.chars[0] == 0) {
            return false;
        }
        if (cl.chars[0] == uint32_t(-1)) {
            return true;
        }
        return cl.chars[0] > 0x7f || !stops.contains(QChar(char16_t(cl.chars[0])));
    };
    if (!isWord(col)) {
        return false;
    }
    int a = col;
    int b = col;
    while (a > 0 && isWord(a - 1)) {
        --a;
    }
    while (b < m_cols - 1 && isWord(b + 1)) {
        ++b;
    }
    *first = a;
    *last = b;
    return true;
}

VTermPos TermEngine::cursor() const
{
    VTermPos p;
    vterm_state_get_cursorpos(m_state, &p);
    return p;
}

void TermEngine::key(VTermKey key, VTermModifier mod)
{
    vterm_keyboard_key(m_vt, key, mod);
}

void TermEngine::unichar(uint32_t c, VTermModifier mod)
{
    vterm_keyboard_unichar(m_vt, c, mod);
}

void TermEngine::paste(const QString &text)
{
    QString t = text;
    // Pasted line ends are Enter presses, as in every terminal.
    t.replace(QStringLiteral("\r\n"), QStringLiteral("\r"));
    t.replace(QLatin1Char('\n'), QLatin1Char('\r'));
    vterm_keyboard_start_paste(m_vt);
    const QByteArray bytes = t.toUtf8();
    if (onOutput) {
        onOutput(bytes.constData(), size_t(bytes.size()));
    }
    vterm_keyboard_end_paste(m_vt);
}

void TermEngine::wheel(bool up, int line, int col)
{
    vterm_mouse_move(m_vt, line, col, VTERM_MOD_NONE);
    vterm_mouse_button(m_vt, up ? 4 : 5, true, VTERM_MOD_NONE);
}

int TermEngine::damage(VTermRect, void *user)
{
    auto *e = static_cast<TermEngine *>(user);
    if (e->onDamage) {
        e->onDamage();
    }
    return 1;
}

int TermEngine::moverect(VTermRect, VTermRect, void *user)
{
    return damage(VTermRect{}, user);
}

int TermEngine::movecursor(VTermPos, VTermPos, int visible, void *user)
{
    auto *e = static_cast<TermEngine *>(user);
    e->m_cursorVisible = visible;
    return damage(VTermRect{}, user);
}

int TermEngine::settermprop(VTermProp prop, VTermValue *val, void *user)
{
    auto *e = static_cast<TermEngine *>(user);
    switch (prop) {
    case VTERM_PROP_CURSORVISIBLE:
        e->m_cursorVisible = val->boolean;
        break;
    case VTERM_PROP_ALTSCREEN:
        e->m_altScreen = val->boolean;
        break;
    case VTERM_PROP_MOUSE:
        e->m_mouse = val->number;
        break;
    case VTERM_PROP_TITLE:
        if (val->string.initial) {
            e->m_titleBuf.clear();
        }
        e->m_titleBuf.append(val->string.str, qsizetype(val->string.len));
        if (val->string.final) {
            e->m_title = QString::fromUtf8(e->m_titleBuf);
            if (e->onTitle) {
                e->onTitle(e->m_title);
            }
        }
        break;
    default:
        break;
    }
    return damage(VTermRect{}, user);
}

int TermEngine::bell(void *user)
{
    auto *e = static_cast<TermEngine *>(user);
    if (e->onBell) {
        e->onBell();
    }
    return 1;
}

int TermEngine::pushline(int cols, const VTermScreenCell *cells, void *user)
{
    auto *e = static_cast<TermEngine *>(user);
    if (e->m_max == 0) {
        return 1;
    }
    // Blank cells at the end cost memory and say nothing.
    int used = cols;
    while (used > 0 && cells[used - 1].chars[0] == 0 && VTERM_COLOR_IS_DEFAULT_BG(&cells[used - 1].bg)) {
        --used;
    }
    e->m_sb.emplace_back(cells, cells + used);
    if (e->m_sb.size() > e->m_max) {
        e->m_sb.pop_front();
    }
    ++e->m_pushed;
    return 1;
}

int TermEngine::popline(int cols, VTermScreenCell *cells, void *user)
{
    auto *e = static_cast<TermEngine *>(user);
    if (e->m_sb.empty()) {
        return 0;
    }
    const auto row = std::move(e->m_sb.back());
    e->m_sb.pop_back();
    const VTermScreenCell b = e->blank();
    for (int i = 0; i < cols; ++i) {
        cells[i] = i < int(row.size()) ? row[size_t(i)] : b;
    }
    return 1;
}

int TermEngine::clearScrollback(void *user)
{
    auto *e = static_cast<TermEngine *>(user);
    e->m_sb.clear();
    return damage(VTermRect{}, user);
}

int TermEngine::osc(int command, VTermStringFragment frag, void *user)
{
    auto *e = static_cast<TermEngine *>(user);
    if (command != 7 && command != 777) {
        return 0;
    }
    if (frag.initial) {
        e->m_oscBuf.clear();
    }
    // A runaway sequence is dropped rather than kept growing.
    if (e->m_oscBuf.size() < 64 * 1024) {
        e->m_oscBuf.append(frag.str, qsizetype(frag.len));
    }
    if (frag.final) {
        e->handleOsc(command, e->m_oscBuf);
        e->m_oscBuf.clear();
    }
    return 1;
}

void TermEngine::handleOsc(int command, const QByteArray &data)
{
    if (command == 7) {
        const QUrl url(QString::fromUtf8(data));
        if (url.scheme() == u"file" && !url.path().isEmpty()) {
            m_cwd = url.path();
            if (onCwd) {
                onCwd(m_cwd);
            }
        }
        return;
    }
    static const QByteArray tag = "wild-cmd;";
    if (!data.startsWith(tag) || !onCommand) {
        return;
    }
    const QString line = QString::fromUtf8(data.mid(tag.size())).trimmed();
    const qsizetype gap = line.indexOf(QLatin1Char(' '));
    // An empty history still reports, so the first command is known as new.
    if (gap <= 0) {
        onCommand(0, QString());
        return;
    }
    bool ok = false;
    const int number = line.left(gap).toInt(&ok);
    const QString cmd = line.mid(gap).trimmed();
    if (ok && !cmd.isEmpty()) {
        onCommand(number, cmd);
    }
}

void TermEngine::output(const char *s, size_t len, void *user)
{
    auto *e = static_cast<TermEngine *>(user);
    if (e->onOutput) {
        e->onOutput(s, len);
    }
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "session.h"

#include "hostshell.h"

#include <QHash>
#include <QRegularExpression>

Session::Session(const QString &kind, const QString &name, const QString &target, const QString &shellName,
                 const Launch &launch, QObject *parent)
    : QObject(parent), m_kind(kind), m_name(name), m_target(target), m_shellName(shellName), m_launch(launch),
      m_engine(24, 80)
{
    m_engine.onOutput = [this](const char *s, size_t len) { m_pty.write(QByteArray(s, qsizetype(len))); };
    m_engine.onDamage = [this] { emit updated(); };
    m_engine.onBell = [this] { emit bell(); };
    m_engine.onTitle = [this](const QString &t) { emit titleChanged(t); };
    m_engine.onCwd = [this](const QString &) { emit cwdChanged(); };
    m_engine.onCommand = [this](int number, const QString &cmd) {
        m_shellReports = true;
        const bool fresh = m_lastReport >= 0 && number != m_lastReport && !cmd.isEmpty();
        m_lastReport = number;
        if (fresh) {
            emit command(cmd);
        }
    };
    connect(&m_pty, &Pty::received, this, [this](const QByteArray &b) { m_engine.feed(b); });
    connect(&m_pty, &Pty::finished, this, [this](int status) {
        m_ended = true;
        m_exitStatus = status;
        setLine(QString(), true);
        emit runningChanged();
    });
}

void Session::setName(const QString &name)
{
    if (name != m_name) {
        m_name = name;
        emit nameChanged();
    }
}

void Session::setSize(int rows, int cols)
{
    if (rows < 2 || cols < 2) {
        return;
    }
    const bool changed = rows != m_engine.rows() || cols != m_engine.cols();
    m_engine.resize(rows, cols);
    m_pty.resize(rows, cols);
    if (changed) {
        emit sizeChanged();
    }
    if (!m_sized) {
        m_sized = true;
        start();
    }
}

void Session::start()
{
    m_ended = false;
    m_shellReports = false;
    m_lastReport = -1;
    m_started = QDateTime::currentDateTime();
    // With Developer options > Administrator access on, the shell runs on
    // the phone itself, where sudo works; otherwise (and if the broker
    // says no) in the app's own space, as before.
    if (m_kind == u"local" || m_kind == u"root") {
        const int fd = hostshell::open(m_engine.rows(), m_engine.cols(), m_kind == u"root");
        if (fd >= 0 && m_pty.adopt(fd)) {
            setLine(QString(), true);
            emit runningChanged();
            return;
        }
        if (m_kind == u"root") {
            m_engine.feed("Administrator access is off: turn it on in Settings, Developer options.\r\n");
            m_ended = true;
            m_exitStatus = 1;
            setLine(QString(), true);
            emit runningChanged();
            return;
        }
    }
    if (!m_pty.start(m_launch.program, m_launch.args, m_launch.env, m_launch.cwd, m_engine.rows(),
                     m_engine.cols())) {
        m_ended = true;
        m_exitStatus = 127;
    }
    setLine(QString(), true);
    emit runningChanged();
}

void Session::restart()
{
    if (m_pty.running()) {
        return;
    }
    // A fresh line under what the last one left, as a new shell would.
    m_engine.feed("\x1b[0m\r\n");
    start();
}

void Session::close()
{
    m_pty.hangUp();
}

void Session::send(const QByteArray &bytes)
{
    m_pty.write(bytes);
}

void Session::setLine(const QString &line, bool known)
{
    if (line != m_line || known != m_lineKnown) {
        m_line = line;
        m_lineKnown = known;
        emit lineChanged();
    }
}

void Session::type(const QString &text, bool ctrl, bool alt)
{
    for (const char32_t c : text.toUcs4()) {
        QByteArray out;
        if (alt) {
            out += '\x1b';
        }
        if (ctrl) {
            char code = 0;
            bool mapped = true;
            if (c >= U'a' && c <= U'z') {
                code = char(c - U'a' + 1);
            } else if (c >= U'@' && c <= U'_') {
                code = char(c - U'@');
            } else if (c == U' ' || c == U'2') {
                code = 0;
            } else if (c == U'-' || c == U'/') {
                code = 0x1f;
            } else if (c == U'?' || c == U'8') {
                code = 0x7f;
            } else {
                mapped = false;
            }
            if (mapped) {
                out += code;
                send(out);
                // ^C and ^U leave an empty prompt; any other control
                // character may have edited the line in ways not followed here.
                setLine(QString(), code == 0x03 || code == 0x15);
                continue;
            }
        }
        out += QString::fromUcs4(&c, 1).toUtf8();
        send(out);
        if (alt) {
            setLine(QString(), false);
        } else if (m_lineKnown) {
            setLine(m_line + QString::fromUcs4(&c, 1), true);
        }
    }
}

void Session::press(const QString &key, bool ctrl, bool alt, bool shift)
{
    static const QHash<QString, VTermKey> keys = {
        {"Esc", VTERM_KEY_ESCAPE},    {"Tab", VTERM_KEY_TAB},    {"Up", VTERM_KEY_UP},
        {"Down", VTERM_KEY_DOWN},     {"Left", VTERM_KEY_LEFT},  {"Right", VTERM_KEY_RIGHT},
        {"Home", VTERM_KEY_HOME},     {"End", VTERM_KEY_END},    {"PgUp", VTERM_KEY_PAGEUP},
        {"PgDn", VTERM_KEY_PAGEDOWN}, {"Enter", VTERM_KEY_ENTER}, {"Backspace", VTERM_KEY_BACKSPACE},
        {"Delete", VTERM_KEY_DEL},    {"Insert", VTERM_KEY_INS},
    };
    VTermKey k = keys.value(key, VTERM_KEY_NONE);
    if (key.size() >= 2 && key.startsWith(QLatin1Char('F'))) {
        bool ok = false;
        const int n = key.mid(1).toInt(&ok);
        if (ok && n >= 1 && n <= 12) {
            k = VTermKey(VTERM_KEY_FUNCTION(n));
        }
    }
    if (k == VTERM_KEY_NONE) {
        return;
    }
    const int mod = (ctrl ? VTERM_MOD_CTRL : 0) | (alt ? VTERM_MOD_ALT : 0) | (shift ? VTERM_MOD_SHIFT : 0);
    if (k == VTERM_KEY_ENTER && mod == 0) {
        enter();
        return;
    }
    m_engine.key(k, VTermModifier(mod));
    if (k == VTERM_KEY_BACKSPACE && mod == 0) {
        if (m_lineKnown && !m_line.isEmpty()) {
            const QList<uint> chars = m_line.toUcs4();
            QString shorter;
            for (qsizetype i = 0; i + 1 < chars.size(); ++i) {
                const char32_t c = chars[i];
                shorter += QString::fromUcs4(&c, 1);
            }
            setLine(shorter, true);
        }
        return;
    }
    setLine(QString(), false);
}

void Session::enter()
{
    const QString typed = m_line.trimmed();
    // Bash says what it ran itself. Elsewhere (sh, a remote shell, the
    // phone's own login shell) the typed line counts only if the terminal
    // is echoing and the screen shows it at the cursor, and never when it
    // is only digits: a PIN typed while sudo waits for the fingerprint is
    // echoed, and must not become a suggestion.
    static const QRegularExpression onlyDigits(QStringLiteral("^[0-9]+$"));
    if (!m_shellReports && m_lineKnown && !typed.isEmpty() && !m_engine.altScreen() && m_pty.echoing()
        && !onlyDigits.match(typed).hasMatch()) {
        const VTermPos c = m_engine.cursor();
        const QString shown = m_engine.text(c.row, 0, c.row, std::max(0, c.col - 1)).trimmed();
        if (shown.endsWith(typed)) {
            emit command(typed);
        }
    }
    m_engine.key(VTERM_KEY_ENTER, VTERM_MOD_NONE);
    setLine(QString(), true);
}

void Session::paste(const QString &text)
{
    m_engine.paste(text);
    if (m_lineKnown && !text.contains(QLatin1Char('\n'))) {
        setLine(m_line + text, true);
    } else {
        setLine(QString(), false);
    }
}

void Session::run(const QString &cmd)
{
    if (!m_pty.running()) {
        return;
    }
    send(cmd.toUtf8() + '\r');
    if (!m_shellReports) {
        emit command(cmd.trimmed());
    }
    setLine(QString(), true);
}

void Session::complete(const QString &command)
{
    if (m_lineKnown && command.startsWith(m_line)) {
        send(command.mid(m_line.size()).toUtf8());
    } else {
        // ^U empties the line in bash, sh and every cooked terminal.
        send("\x15" + command.toUtf8());
    }
    setLine(command, true);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// The emulator fed bytes as a shell would write them, checked cell by
// cell; and a real shell on a real pseudo terminal.
#include "termpty.h"
#include "termengine.h"

#include <QSignalSpy>
#include <QTest>

class EngineTest : public QObject
{
    Q_OBJECT

private slots:
    void textAndWrap()
    {
        TermEngine e(4, 10);
        e.feed("hello\r\nworld");
        QCOMPARE(e.lineText(0), QStringLiteral("hello"));
        QCOMPARE(e.lineText(1), QStringLiteral("world"));
        QCOMPARE(e.cursor().row, 1);
        QCOMPARE(e.cursor().col, 5);
        e.feed("\r\n0123456789abc");
        QCOMPARE(e.lineText(2), QStringLiteral("0123456789"));
        QCOMPARE(e.lineText(3), QStringLiteral("abc"));
    }

    void coloursAndAttributes()
    {
        TermEngine e(3, 20);
        // 256 colours, true colour, bold, underline, reverse.
        e.feed("\x1b[38;5;196mR\x1b[0m\x1b[38;2;10;20;30mT\x1b[0m\x1b[1;4mB\x1b[0m\x1b[7mV\x1b[0m");
        VTermScreenCell c;
        QVERIFY(e.cell(0, 0, &c));
        QCOMPARE(c.chars[0], uint32_t('R'));
        QVERIFY(VTERM_COLOR_IS_INDEXED(&c.fg));
        QCOMPARE(int(c.fg.indexed.idx), 196);
        QVERIFY(e.cell(0, 1, &c));
        QVERIFY(VTERM_COLOR_IS_RGB(&c.fg));
        QCOMPARE(int(c.fg.rgb.red), 10);
        QCOMPARE(int(c.fg.rgb.green), 20);
        QCOMPARE(int(c.fg.rgb.blue), 30);
        QVERIFY(e.cell(0, 2, &c));
        QVERIFY(c.attrs.bold);
        QCOMPARE(int(c.attrs.underline), int(VTERM_UNDERLINE_SINGLE));
        QVERIFY(e.cell(0, 3, &c));
        QVERIFY(c.attrs.reverse);
        QVERIFY(!c.attrs.bold);
    }

    void scrollbackKeepsWhatScrolledOff()
    {
        TermEngine e(3, 10, 2000);
        for (int i = 0; i < 2500; ++i) {
            e.feed(QByteArray::number(i) + "\r\n");
        }
        QCOMPARE(e.scrollback(), 2000);
        QCOMPARE(e.lineText(0), QStringLiteral("2498"));
        QCOMPARE(e.lineText(-1), QStringLiteral("2497"));
        QCOMPARE(e.lineText(-2000), QStringLiteral("498"));
        // Clearing the scrollback (clear, ED 3) empties it.
        e.feed("\x1b[3J");
        QCOMPARE(e.scrollback(), 0);
    }

    void alternateScreen()
    {
        TermEngine e(3, 10);
        e.feed("shell$ ");
        e.feed("\x1b[?1049h\x1b[H\x1b[2Jvim here");
        QVERIFY(e.altScreen());
        QCOMPARE(e.lineText(0), QStringLiteral("vim here"));
        e.feed("\x1b[?1049l");
        QVERIFY(!e.altScreen());
        QCOMPARE(e.lineText(0), QStringLiteral("shell$"));
    }

    void resizeReflows()
    {
        TermEngine e(4, 20);
        e.feed("abcdefghijklmnop");
        e.resize(4, 8);
        QCOMPARE(e.lineText(0), QStringLiteral("abcdefgh"));
        QCOMPARE(e.lineText(1), QStringLiteral("ijklmnop"));
        QCOMPARE(e.cols(), 8);
    }

    void shellReports()
    {
        TermEngine e(3, 40);
        QString cwd;
        int number = -1;
        QString command;
        e.onCwd = [&](const QString &c) { cwd = c; };
        e.onCommand = [&](int n, const QString &c) {
            number = n;
            command = c;
        };
        e.feed("\x1b]7;file://phone/home/wild/projects%20x\x07");
        QCOMPARE(cwd, QStringLiteral("/home/wild/projects x"));
        e.feed("\x1b]777;wild-cmd;   12  git status\x07");
        QCOMPARE(number, 12);
        QCOMPARE(command, QStringLiteral("git status"));
        e.feed("\x1b]777;wild-cmd;\x07");
        QCOMPARE(number, 0);
        QVERIFY(command.isEmpty());
        // Nothing of either sequence lands on the screen.
        QCOMPARE(e.lineText(0), QString());
    }

    void keysAndWords()
    {
        TermEngine e(2, 40);
        QByteArray out;
        e.onOutput = [&](const char *s, size_t n) { out.append(s, qsizetype(n)); };
        e.key(VTERM_KEY_UP);
        QCOMPARE(out, QByteArray("\x1b[A"));
        out.clear();
        e.key(VTERM_KEY_ENTER);
        QCOMPARE(out, QByteArray("\r"));
        out.clear();
        e.feed("\x1b[?2004h");
        e.paste(QStringLiteral("a\nb"));
        QCOMPARE(out, QByteArray("\x1b[200~a\rb\x1b[201~"));

        e.feed("cat /etc/hosts | less");
        int a = 0;
        int b = 0;
        QVERIFY(e.wordAt(0, 6, &a, &b));
        QCOMPARE(e.text(0, a, 0, b), QStringLiteral("/etc/hosts"));
        QVERIFY(!e.wordAt(0, 3, &a, &b));
    }

    void realShell()
    {
        Pty pty;
        TermEngine e(5, 40);
        e.onOutput = [&](const char *s, size_t n) { pty.write(QByteArray(s, qsizetype(n))); };
        connect(&pty, &Pty::received, this, [&](const QByteArray &b) { e.feed(b); });
        QSignalSpy finished(&pty, &Pty::finished);
        QVERIFY(pty.start("/bin/sh", {"-c", "stty size; printf '\\033[32mok\\033[0m\\n'; exit 3"},
                          {"TERM=xterm-256color", "PATH=/usr/bin:/bin"}, "/", 5, 40));
        QVERIFY(finished.wait(5000));
        QCOMPARE(finished.first().first().toInt(), 3);
        QCOMPARE(e.lineText(0), QStringLiteral("5 40"));
        QCOMPARE(e.lineText(1), QStringLiteral("ok"));
        VTermScreenCell c;
        QVERIFY(e.cell(1, 0, &c));
        QCOMPARE(int(c.fg.indexed.idx), 2);
    }
};

QTEST_GUILESS_MAIN(EngineTest)
#include "engine_test.moc"

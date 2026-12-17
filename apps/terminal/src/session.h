// SPDX-License-Identifier: GPL-3.0-or-later
// One open session: the emulator, the program on its terminal, and what
// the Session board shows about it (name, kind, folder, how long open).
#pragma once

#include "termpty.h"
#include "termengine.h"

#include <QDateTime>
#include <QObject>
#include <QQmlEngine>
#include <QStringList>

class Session : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Sessions come from app.newLocal and app.connect")
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString target READ target CONSTANT)
    Q_PROPERTY(QString shellName READ shellName CONSTANT)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool ended READ ended NOTIFY runningChanged)
    Q_PROPERTY(int exitStatus READ exitStatus NOTIFY runningChanged)
    Q_PROPERTY(QDateTime started READ started NOTIFY runningChanged)
    Q_PROPERTY(QString cwd READ cwd NOTIFY cwdChanged)
    Q_PROPERTY(int rows READ rows NOTIFY sizeChanged)
    Q_PROPERTY(int cols READ cols NOTIFY sizeChanged)
    Q_PROPERTY(QString line READ line NOTIFY lineChanged)
    Q_PROPERTY(bool lineKnown READ lineKnown NOTIFY lineChanged)
    Q_PROPERTY(bool altScreen READ altScreen NOTIFY updated)

public:
    struct Launch {
        QString program;
        QStringList args;
        QStringList env;
        QString cwd;
    };

    Session(const QString &kind, const QString &name, const QString &target, const QString &shellName,
            const Launch &launch, QObject *parent = nullptr);

    QString name() const { return m_name; }
    void setName(const QString &name);
    QString kind() const { return m_kind; }
    QString target() const { return m_target; }
    QString shellName() const { return m_shellName; }
    bool running() const { return m_pty.running(); }
    bool ended() const { return m_ended; }
    int exitStatus() const { return m_exitStatus; }
    QDateTime started() const { return m_started; }
    QString cwd() const { return m_engine.cwd(); }
    int rows() const { return m_engine.rows(); }
    int cols() const { return m_engine.cols(); }
    QString line() const { return m_line; }
    bool lineKnown() const { return m_lineKnown; }
    bool altScreen() const { return m_engine.altScreen(); }

    TermEngine &engine() { return m_engine; }

    // The terminal's size in cells; the first one starts the program, so
    // its first prompt is already drawn for the screen it is on.
    void setSize(int rows, int cols);

    Q_INVOKABLE void restart();
    Q_INVOKABLE void close();
    // Typing: one character or a key name, with the sticky modifiers.
    Q_INVOKABLE void type(const QString &text, bool ctrl = false, bool alt = false);
    Q_INVOKABLE void press(const QString &key, bool ctrl = false, bool alt = false, bool shift = false);
    Q_INVOKABLE void paste(const QString &text);
    // A command as if typed, then Enter (snippets).
    Q_INVOKABLE void run(const QString &cmd);
    // Puts a whole command on the prompt in place of what was typed
    // (a suggestion chip); Enter is left to the person.
    Q_INVOKABLE void complete(const QString &command);

signals:
    void nameChanged();
    void runningChanged();
    void cwdChanged();
    void sizeChanged();
    void lineChanged();
    void titleChanged(const QString &title);
    void updated();
    void bell();
    // A command the shell ran, for suggestions; never a password typed
    // at a prompt (see type()).
    void command(const QString &command);

private:
    void start();
    void send(const QByteArray &bytes);
    void setLine(const QString &line, bool known);
    void enter();

    QString m_kind;
    QString m_name;
    QString m_target;
    QString m_shellName;
    Launch m_launch;
    TermEngine m_engine;
    Pty m_pty;
    bool m_sized = false;
    bool m_ended = false;
    int m_exitStatus = 0;
    QDateTime m_started;
    QString m_line;
    bool m_lineKnown = true;
    // Bash reports what it ran itself (bashrc, OSC 777); its numbers say
    // which report is new.
    bool m_shellReports = false;
    int m_lastReport = -1;
};

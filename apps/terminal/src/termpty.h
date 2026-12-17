// SPDX-License-Identifier: GPL-3.0-or-later
// A program on a pseudo terminal: the shell, or ssh.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <QTimer>

#include <sys/types.h>

class QSocketNotifier;

class Pty : public QObject
{
    Q_OBJECT

public:
    explicit Pty(QObject *parent = nullptr);
    ~Pty() override;

    bool start(const QString &program, const QStringList &args, const QStringList &env, const QString &cwd,
               int rows, int cols);
    // A terminal someone else started the program on (the broker's host
    // shell): only its master side is ours, so the program's end is seen
    // as the terminal closing, and hanging up closes it.
    bool adopt(int masterFd);
    void write(const QByteArray &bytes);
    void resize(int rows, int cols);
    bool running() const { return m_pid > 0 || m_adopted; }
    // Whether the program has the terminal echoing what is typed: a
    // password prompt turns it off.
    bool echoing() const;
    void hangUp();

signals:
    void received(const QByteArray &bytes);
    // The exit status as the shell reports it: the code, or 128 plus the signal.
    void finished(int status);

private:
    void readMaster();
    void flush();
    void reap();
    void closeMaster();
    void watchMaster();

    int m_fd = -1;
    pid_t m_pid = -1;
    bool m_adopted = false;
    QSocketNotifier *m_read = nullptr;
    QSocketNotifier *m_write = nullptr;
    QByteArray m_pending;
    QTimer m_reaper;
};

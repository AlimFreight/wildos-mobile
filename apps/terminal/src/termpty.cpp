// SPDX-License-Identifier: GPL-3.0-or-later
#include "termpty.h"

#include <QSocketNotifier>

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <pty.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

Pty::Pty(QObject *parent) : QObject(parent)
{
    // A shell whose children keep the terminal open never gives the
    // master an end of file, so its exit is also looked for directly.
    m_reaper.setInterval(1000);
    connect(&m_reaper, &QTimer::timeout, this, &Pty::reap);
}

Pty::~Pty()
{
    // Closing the master is the hang-up for an adopted terminal; no signal
    // may go out to a session that is being destroyed.
    m_adopted = false;
    hangUp();
    closeMaster();
}

bool Pty::start(const QString &program, const QStringList &args, const QStringList &env, const QString &cwd,
                int rows, int cols)
{
    if (m_pid > 0) {
        return false;
    }
    // Everything the child needs is made before fork: after it, only
    // async-signal-safe calls.
    std::vector<std::string> argStore{program.toStdString()};
    for (const QString &a : args) {
        argStore.push_back(a.toStdString());
    }
    std::vector<std::string> envStore;
    for (const QString &e : env) {
        envStore.push_back(e.toStdString());
    }
    std::vector<char *> argv;
    for (auto &s : argStore) {
        argv.push_back(s.data());
    }
    argv.push_back(nullptr);
    std::vector<char *> envp;
    for (auto &s : envStore) {
        envp.push_back(s.data());
    }
    envp.push_back(nullptr);
    const std::string dir = cwd.toStdString();
    const std::string prog = program.toStdString();

    winsize ws{};
    ws.ws_row = static_cast<unsigned short>(rows);
    ws.ws_col = static_cast<unsigned short>(cols);
    termios tio{};
    cfmakeraw(&tio);
    // The usual cooked line discipline, UTF-8 aware, so a shell without
    // line editing (sh) still erases whole characters.
    tio.c_iflag = ICRNL | IXON | IUTF8;
    tio.c_oflag = OPOST | ONLCR;
    tio.c_cflag = CS8 | CREAD;
    tio.c_lflag = ISIG | ICANON | ECHO | ECHOE | ECHOK | IEXTEN | ECHOCTL | ECHOKE;
    tio.c_cc[VINTR] = 0x03;
    tio.c_cc[VQUIT] = 0x1c;
    tio.c_cc[VERASE] = 0x7f;
    tio.c_cc[VKILL] = 0x15;
    tio.c_cc[VEOF] = 0x04;
    tio.c_cc[VSTART] = 0x11;
    tio.c_cc[VSTOP] = 0x13;
    tio.c_cc[VSUSP] = 0x1a;
    tio.c_cc[VWERASE] = 0x17;
    tio.c_cc[VLNEXT] = 0x16;
    tio.c_cc[VMIN] = 1;
    tio.c_cc[VTIME] = 0;
    cfsetispeed(&tio, B38400);
    cfsetospeed(&tio, B38400);

    int fd = -1;
    const pid_t pid = forkpty(&fd, nullptr, &tio, &ws);
    if (pid < 0) {
        return false;
    }
    if (pid == 0) {
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, nullptr);
        for (int s : {SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGPIPE, SIGCHLD}) {
            signal(s, SIG_DFL);
        }
        if (chdir(dir.c_str()) != 0) {
            (void)chdir("/");
        }
        execve(prog.c_str(), argv.data(), envp.data());
        _exit(127);
    }
    m_fd = fd;
    m_pid = pid;
    watchMaster();
    m_reaper.start();
    return true;
}

bool Pty::adopt(int masterFd)
{
    if (m_pid > 0 || m_adopted || masterFd < 0) {
        return false;
    }
    m_fd = masterFd;
    m_adopted = true;
    watchMaster();
    return true;
}

void Pty::watchMaster()
{
    fcntl(m_fd, F_SETFL, fcntl(m_fd, F_GETFL) | O_NONBLOCK);
    fcntl(m_fd, F_SETFD, FD_CLOEXEC);
    m_read = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_read, &QSocketNotifier::activated, this, &Pty::readMaster);
    m_write = new QSocketNotifier(m_fd, QSocketNotifier::Write, this);
    m_write->setEnabled(false);
    connect(m_write, &QSocketNotifier::activated, this, &Pty::flush);
}

void Pty::readMaster()
{
    char buf[16384];
    QByteArray got;
    for (int i = 0; i < 8; ++i) {
        const ssize_t n = ::read(m_fd, buf, sizeof buf);
        if (n > 0) {
            got.append(buf, qsizetype(n));
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
            break;
        }
        // EIO: every copy of the other side is closed, the program is gone.
        if (!got.isEmpty()) {
            emit received(got);
            got.clear();
        }
        m_read->setEnabled(false);
        if (m_adopted) {
            m_adopted = false;
            closeMaster();
            emit finished(0);
            return;
        }
        reap();
        if (m_pid > 0) {
            QTimer::singleShot(50, this, &Pty::reap);
        }
        return;
    }
    if (!got.isEmpty()) {
        emit received(got);
    }
}

void Pty::write(const QByteArray &bytes)
{
    if (m_fd < 0 || !running()) {
        return;
    }
    m_pending.append(bytes);
    flush();
}

void Pty::flush()
{
    while (!m_pending.isEmpty()) {
        const ssize_t n = ::write(m_fd, m_pending.constData(), size_t(m_pending.size()));
        if (n > 0) {
            m_pending.remove(0, qsizetype(n));
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
    m_write->setEnabled(!m_pending.isEmpty());
}

bool Pty::echoing() const
{
    termios t{};
    return m_fd < 0 || tcgetattr(m_fd, &t) != 0 || (t.c_lflag & ECHO);
}

void Pty::resize(int rows, int cols)
{
    if (m_fd < 0) {
        return;
    }
    winsize ws{};
    ws.ws_row = static_cast<unsigned short>(rows);
    ws.ws_col = static_cast<unsigned short>(cols);
    ioctl(m_fd, TIOCSWINSZ, &ws);
}

void Pty::hangUp()
{
    if (m_adopted) {
        // The last master closing hangs the terminal up: the shell and its
        // job get SIGHUP from the kernel.
        m_adopted = false;
        closeMaster();
        emit finished(0);
        return;
    }
    if (m_pid > 0) {
        // The whole job: the shell and what it is running.
        ::kill(-m_pid, SIGHUP);
        ::kill(m_pid, SIGHUP);
    }
}

void Pty::reap()
{
    if (m_pid <= 0) {
        return;
    }
    int st = 0;
    const pid_t r = waitpid(m_pid, &st, WNOHANG);
    if (r == 0) {
        return;
    }
    m_pid = -1;
    m_reaper.stop();
    // Whatever the program wrote last is shown before it is said to be gone.
    if (m_read && m_read->isEnabled()) {
        readMaster();
    }
    closeMaster();
    int status = 0;
    if (r > 0) {
        status = WIFEXITED(st) ? WEXITSTATUS(st) : WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 0;
    }
    emit finished(status);
}

void Pty::closeMaster()
{
    delete m_read;
    m_read = nullptr;
    delete m_write;
    m_write = nullptr;
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
    m_pending.clear();
}

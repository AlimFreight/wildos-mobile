// SPDX-License-Identifier: GPL-3.0-or-later
#include "hostshell.h"

#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace hostshell
{

// One request to the broker: the answer's "ok", and the descriptor that
// came with it (or -1).
static int ask(const QJsonObject &request, bool *ok)
{
    *ok = false;
    const QByteArray path = qgetenv("WILD_BROKER");
    sockaddr_un addr{};
    if (path.isEmpty() || size_t(path.size()) >= sizeof(addr.sun_path)) {
        return -1;
    }
    const int sock = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (sock < 0) {
        return -1;
    }
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, path.constData(), size_t(path.size()));
    int pty = -1;
    const QByteArray line = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    if (::connect(sock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0
        && ::send(sock, line.constData(), size_t(line.size()), MSG_NOSIGNAL) == line.size()) {
        // The broker answers at once (no prompt for this): a short wait so
        // an absent or stuck broker never holds the window.
        pollfd p{sock, POLLIN, 0};
        if (::poll(&p, 1, 3000) == 1) {
            char buf[512];
            iovec iov{buf, sizeof(buf) - 1};
            alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int))] = {};
            msghdr msg{};
            msg.msg_iov = &iov;
            msg.msg_iovlen = 1;
            msg.msg_control = control;
            msg.msg_controllen = sizeof(control);
            const ssize_t n = ::recvmsg(sock, &msg, MSG_CMSG_CLOEXEC);
            int fd = -1;
            for (cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
                if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS && c->cmsg_len >= CMSG_LEN(sizeof(int))) {
                    memcpy(&fd, CMSG_DATA(c), sizeof(int));
                }
            }
            if (n > 0) {
                QByteArray reply(buf, qsizetype(n));
                reply.truncate(reply.indexOf('\n'));
                *ok = QJsonDocument::fromJson(reply).object().value("ok").toBool();
                if (*ok && fd >= 0) {
                    pty = fd;
                    fd = -1;
                }
            }
            if (fd >= 0) {
                ::close(fd);
            }
        }
    }
    ::close(sock);
    return pty;
}

int open(int rows, int cols, bool root)
{
    bool ok = false;
    return ask(QJsonObject{{"op", "host-shell"}, {"rows", rows}, {"cols", cols}, {"root", root}}, &ok);
}

bool allowed()
{
    bool ok = false;
    const int fd = ask(QJsonObject{{"op", "host-shell"}, {"probe", true}}, &ok);
    if (fd >= 0) {
        ::close(fd);
    }
    return ok;
}

}

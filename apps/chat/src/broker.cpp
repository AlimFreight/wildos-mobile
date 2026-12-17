#include "broker.h"

#include <QByteArray>
#include <QJsonDocument>
#include <QMetaObject>
#include <QPointer>
#include <QThread>

#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

QJsonObject exchange(const QJsonObject &request, int *fdOut)
{
    *fdOut = -1;
    const QByteArray path = qgetenv("WILD_BROKER");
    const int s = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0) return {{"ok", false}, {"error", "failed"}};
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, path.constData(), sizeof(addr.sun_path) - 1);
    if (::connect(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        ::close(s);
        return {{"ok", false}, {"error", "absent"}};
    }
    const QByteArray line = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    if (::send(s, line.constData(), line.size(), MSG_NOSIGNAL) != line.size()) {
        ::close(s);
        return {{"ok", false}, {"error", "failed"}};
    }
    QByteArray reply;
    while (!reply.contains('\n')) {
        char buf[1024];
        char control[CMSG_SPACE(sizeof(int))] = {};
        iovec iov{buf, sizeof(buf)};
        msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = control;
        msg.msg_controllen = sizeof(control);
        const ssize_t n = ::recvmsg(s, &msg, MSG_CMSG_CLOEXEC);
        if (n <= 0) break;
        for (cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
            if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) std::memcpy(fdOut, CMSG_DATA(c), sizeof(int));
        }
        reply.append(buf, n);
    }
    ::close(s);
    return QJsonDocument::fromJson(reply.left(reply.indexOf('\n'))).object();
}

}

bool Broker::available() { return !qEnvironmentVariableIsEmpty("WILD_BROKER"); }

void Broker::call(QObject *context, const QJsonObject &request, std::function<void(const QJsonObject &, int)> done)
{
    if (!available()) {
        done({{"ok", false}, {"error", "absent"}, {"answer", "deny"}}, -1);
        return;
    }
    QPointer<QObject> guard(context);
    QThread *t = QThread::create([guard, request, done] {
        int fd = -1;
        const QJsonObject r = exchange(request, &fd);
        if (!guard) {
            if (fd >= 0) ::close(fd);
            return;
        }
        QMetaObject::invokeMethod(guard.data(), [r, fd, done] { done(r, fd); }, Qt::QueuedConnection);
    });
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

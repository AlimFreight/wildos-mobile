// SPDX-License-Identifier: GPL-3.0-or-later
#include "broker.h"

#include <QJsonDocument>
#include <QMetaObject>
#include <QPointer>
#include <QThread>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace broker
{

bool available()
{
    return !qEnvironmentVariableIsEmpty("WILD_BROKER");
}

void call(QObject *context, const QJsonObject &request, const std::function<void(const QJsonObject &)> &done)
{
    const QByteArray path = qgetenv("WILD_BROKER");
    QPointer<QObject> guard(context);
    QThread *t = QThread::create([path, request, guard, done] {
        QJsonObject reply{{"ok", false}, {"error", "unavailable"}};
        const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        if (fd >= 0 && !path.isEmpty() && size_t(path.size()) < sizeof(addr.sun_path)) {
            memcpy(addr.sun_path, path.constData(), size_t(path.size()));
            if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0) {
                const QByteArray line = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
                if (::send(fd, line.constData(), size_t(line.size()), MSG_NOSIGNAL) == line.size()) {
                    QByteArray in;
                    char buf[4096];
                    while (!in.contains('\n') && in.size() < 1 << 20) {
                        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
                        if (n <= 0) {
                            break;
                        }
                        in.append(buf, n);
                    }
                    const QJsonObject o = QJsonDocument::fromJson(in.left(in.indexOf('\n'))).object();
                    if (!o.isEmpty()) {
                        reply = o;
                    }
                    in.fill('\0');
                }
            }
        }
        if (fd >= 0) {
            ::close(fd);
        }
        if (guard) {
            QMetaObject::invokeMethod(guard, [done, reply] { done(reply); }, Qt::QueuedConnection);
        }
    });
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

}

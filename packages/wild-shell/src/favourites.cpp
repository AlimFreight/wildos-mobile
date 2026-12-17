#include "favourites.h"

#include "dbusasync.h"

#include <QDBusConnection>

static const char *Service = "org.wildos.Pim";
static const char *Path = "/org/wildos/Pim";
static const char *Iface = "org.wildos.Pim.Contacts";

// The avatar gradients of the Home board, picked by name so a person keeps
// the same colours from one start to the next.
static const char *Gradients[][2] = {
    {"#ffb37a", "#ff5f8a"},
    {"#7cb8ff", "#5f2fd0"},
    {"#86ecd9", "#12968a"},
    {"#ffd66b", "#f08a24"},
    {"#c9a4ff", "#7a3fe0"},
};

Favourites::Favourites(QObject *parent)
    : QObject(parent)
{
    QDBusConnection::sessionBus().connect(Service, Path, Iface, "Changed", this, SLOT(refresh()));
    refresh();
}

void Favourites::refresh()
{
    DBusAsync::call(QDBusConnection::sessionBus(), Service, Path, Iface, "Favourites", {3}, this,
                    [this](const QDBusMessage &reply) {
                        QVariantList out;
                        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                            QVariantList list;
                            const QVariant v = reply.arguments().first();
                            if (v.canConvert<QDBusArgument>()) {
                                v.value<QDBusArgument>() >> list;
                            } else {
                                list = v.toList();
                            }
                            for (const QVariant &item : list) {
                                const QVariantMap c = DBusAsync::toMap(DBusAsync::plain(item));
                                const QString name = c.value("name").toString();
                                QString initial = c.value("initial").toString();
                                if (initial.isEmpty() && !name.isEmpty()) {
                                    initial = name.left(1).toUpper();
                                }
                                const auto &g = Gradients[qHash(name) % (sizeof(Gradients) / sizeof(Gradients[0]))];
                                out.append(QVariantMap{{"id", c.value("id")}, {"name", name}, {"initial", initial},
                                                       {"from", QString::fromLatin1(g[0])},
                                                       {"to", QString::fromLatin1(g[1])}});
                            }
                        }
                        if (out != m_people) {
                            m_people = out;
                            emit peopleChanged();
                        }
                    });
}

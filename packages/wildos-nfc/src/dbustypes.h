// a{sa{sv}}: an ObjectManager object's interfaces, and NetworkManager's
// connection settings.
#pragma once

#include <QDBusObjectPath>
#include <QMap>
#include <QMetaType>
#include <QVariantMap>

using InterfaceMap = QMap<QString, QVariantMap>;
using ObjectMap = QMap<QDBusObjectPath, InterfaceMap>;
Q_DECLARE_METATYPE(InterfaceMap)
Q_DECLARE_METATYPE(ObjectMap)

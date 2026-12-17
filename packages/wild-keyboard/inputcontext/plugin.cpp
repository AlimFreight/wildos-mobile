// Loaded by Qt apps when QT_IM_MODULES names "wildos" (the Wild OS session
// sets it): see wildinputcontext.h for why Wild OS has its own.

#include "wildinputcontext.h"

#include <QGuiApplication>
#include <qpa/qplatforminputcontextplugin_p.h>

class WildInputContextPlugin : public QPlatformInputContextPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QPlatformInputContextFactoryInterface_iid FILE "wildos.json")

public:
    QPlatformInputContext *create(const QString &key, const QStringList &) override
    {
        if (key.compare(QLatin1String("wildos"), Qt::CaseInsensitive) != 0
            || QGuiApplication::platformName() != QLatin1String("wayland")) {
            return nullptr;
        }
        return new WildInputContext;
    }
};

#include "plugin.moc"

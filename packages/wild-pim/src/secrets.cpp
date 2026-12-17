// GLib before Qt: its headers use "signals" as a name, which Qt defines.
#include <libsecret/secret.h>

#include "secrets.h"

namespace secrets
{

namespace
{
const SecretSchema *schema()
{
    static const SecretSchema s = {
        "org.wildos.Pim.Account",
        SECRET_SCHEMA_NONE,
        {
            {"application", SECRET_SCHEMA_ATTRIBUTE_STRING},
            {"account", SECRET_SCHEMA_ATTRIBUTE_STRING},
            {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING},
        },
        0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    };
    return &s;
}
}

bool store(const QString &account, const QString &label, const QString &password)
{
    GError *error = nullptr;
    const QByteArray a = account.toUtf8(), l = label.toUtf8(), p = password.toUtf8();
    const gboolean ok = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, l.constData(), p.constData(),
                                                   nullptr, &error, "application", "org.wildos.Pim",
                                                   "account", a.constData(), nullptr);
    if (error) {
        qWarning("wild-pim: keyring: %s", error->message);
        g_error_free(error);
    }
    return ok;
}

QString lookup(const QString &account)
{
    GError *error = nullptr;
    const QByteArray a = account.toUtf8();
    gchar *p = secret_password_lookup_sync(schema(), nullptr, &error, "application", "org.wildos.Pim",
                                           "account", a.constData(), nullptr);
    if (error) {
        qWarning("wild-pim: keyring: %s", error->message);
        g_error_free(error);
    }
    if (!p) {
        return {};
    }
    const QString out = QString::fromUtf8(p);
    secret_password_free(p);
    return out;
}

void remove(const QString &account)
{
    const QByteArray a = account.toUtf8();
    secret_password_clear_sync(schema(), nullptr, nullptr, "application", "org.wildos.Pim", "account", a.constData(),
                               nullptr);
}

}

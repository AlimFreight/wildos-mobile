#include "gsetting.h"

#undef signals
#include <gio/gio.h>
#define signals Q_SIGNALS

GSetting::GSetting(const char *schema, const char *key, QObject *parent)
    : QObject(parent)
    , m_key(key)
{
    // g_settings_new aborts on a schema that is not installed.
    GSettingsSchemaSource *source = g_settings_schema_source_get_default();
    GSettingsSchema *found = source ? g_settings_schema_source_lookup(source, schema, TRUE) : nullptr;
    if (!found) {
        return;
    }
    const bool hasKey = g_settings_schema_has_key(found, key);
    g_settings_schema_unref(found);
    if (!hasKey) {
        return;
    }
    m_settings = g_settings_new(schema);
    const QByteArray signal = "changed::" + m_key;
    m_handler = g_signal_connect(m_settings, signal.constData(), G_CALLBACK(&GSetting::onChanged), this);
    // GSettings only reports changes to keys that have been read once.
    value();
}

GSetting::~GSetting()
{
    if (m_settings) {
        g_signal_handler_disconnect(m_settings, m_handler);
        g_object_unref(m_settings);
    }
}

void GSetting::onChanged(GSettings *, const char *, void *self)
{
    emit static_cast<GSetting *>(self)->changed();
}

QVariant GSetting::value() const
{
    if (!m_settings) {
        return {};
    }
    GVariant *v = g_settings_get_value(m_settings, m_key.constData());
    QVariant out;
    if (g_variant_is_of_type(v, G_VARIANT_TYPE_STRING)) {
        out = QString::fromUtf8(g_variant_get_string(v, nullptr));
    } else if (g_variant_is_of_type(v, G_VARIANT_TYPE_BOOLEAN)) {
        out = bool(g_variant_get_boolean(v));
    } else if (g_variant_is_of_type(v, G_VARIANT_TYPE_UINT32)) {
        out = uint(g_variant_get_uint32(v));
    } else if (g_variant_is_of_type(v, G_VARIANT_TYPE_INT32)) {
        out = int(g_variant_get_int32(v));
    }
    g_variant_unref(v);
    return out;
}

void GSetting::set(const QVariant &value)
{
    if (!m_settings) {
        return;
    }
    GVariant *current = g_settings_get_value(m_settings, m_key.constData());
    const GVariantType *type = g_variant_get_type(current);
    GVariant *next = nullptr;
    if (g_variant_type_equal(type, G_VARIANT_TYPE_STRING)) {
        next = g_variant_new_string(value.toString().toUtf8().constData());
    } else if (g_variant_type_equal(type, G_VARIANT_TYPE_BOOLEAN)) {
        next = g_variant_new_boolean(value.toBool());
    } else if (g_variant_type_equal(type, G_VARIANT_TYPE_UINT32)) {
        next = g_variant_new_uint32(value.toUInt());
    } else if (g_variant_type_equal(type, G_VARIANT_TYPE_INT32)) {
        next = g_variant_new_int32(value.toInt());
    }
    g_variant_unref(current);
    if (next) {
        // dconf writes asynchronously through its writer service.
        g_settings_set_value(m_settings, m_key.constData(), next);
    }
}

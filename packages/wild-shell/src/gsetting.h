// One GSettings key, read and watched in process through GIO. Qt runs the
// GLib main loop on its own event loop, so a change arrives as a signal with
// no helper process and no polling. A schema that is not installed (a
// phone without feedbackd, say) gives an invalid value and never changes.
#pragma once

#include <QObject>
#include <QVariant>

typedef struct _GSettings GSettings;

class GSetting : public QObject
{
    Q_OBJECT
public:
    GSetting(const char *schema, const char *key, QObject *parent = nullptr);
    ~GSetting() override;

    bool valid() const { return m_settings != nullptr; }
    // Strings, booleans and integers; anything else is an invalid QVariant.
    QVariant value() const;
    void set(const QVariant &value);

signals:
    void changed();

private:
    static void onChanged(GSettings *, const char *, void *self);

    GSettings *m_settings = nullptr;
    QByteArray m_key;
    unsigned long m_handler = 0;
};

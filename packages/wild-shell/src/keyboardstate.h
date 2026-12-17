// Whether the on-screen keyboard (wild-keyboard, D56) is up and how tall
// its keys are, from org.wildos.Keyboard on the session bus, so the shell
// can keep its own text fields above it. Read asynchronously: the shell
// never waits on the keyboard.
#pragma once

#include <QDBusServiceWatcher>
#include <QObject>
#include <QVariantMap>

class KeyboardState : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool visible READ visible NOTIFY changed)
    // In logical pixels; 0 while hidden.
    Q_PROPERTY(int height READ height NOTIFY changed)
public:
    explicit KeyboardState(QObject *parent = nullptr);

    bool visible() const { return m_visible; }
    int height() const { return m_visible ? m_height : 0; }
    // Puts the keyboard away (sm.puri.OSK0 SetVisible false), as Android
    // does on the way home; the next text field brings it back.
    Q_INVOKABLE void hide();

signals:
    void changed();

private slots:
    void onPropertiesChanged(const QString &iface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void fetch();
    void merge(const QVariantMap &props);

    QDBusServiceWatcher m_watcher;
    bool m_visible = false;
    int m_height = 0;
};

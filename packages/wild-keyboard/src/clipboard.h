#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QtWaylandClient/QWaylandClientExtensionTemplate>

#include "qwayland-wlr-data-control-unstable-v1.h"

#include <memory>

class DataControlManager : public QWaylandClientExtensionTemplate<DataControlManager>,
                           public QtWayland::zwlr_data_control_manager_v1
{
public:
    DataControlManager() : QWaylandClientExtensionTemplate(1) { initialize(); }
};

class DataOffer : public QtWayland::zwlr_data_control_offer_v1
{
public:
    explicit DataOffer(struct ::zwlr_data_control_offer_v1 *object) : QtWayland::zwlr_data_control_offer_v1(object) {}
    ~DataOffer() override { destroy(); }
    QStringList types;

protected:
    void zwlr_data_control_offer_v1_offer(const QString &type) override { types << type; }
};

class Clipboard;

class DataDevice : public QtWayland::zwlr_data_control_device_v1
{
public:
    DataDevice(struct ::zwlr_data_control_device_v1 *object, Clipboard *clipboard);
    ~DataDevice() override;

protected:
    void zwlr_data_control_device_v1_data_offer(struct ::zwlr_data_control_offer_v1 *id) override;
    void zwlr_data_control_device_v1_selection(struct ::zwlr_data_control_offer_v1 *id) override;
    void zwlr_data_control_device_v1_finished() override;

private:
    Clipboard *m_clipboard;
    QHash<struct ::zwlr_data_control_offer_v1 *, DataOffer *> m_offers;
};

// What the user has copied lately, for the keyboard's clipboard panel. Kept
// in memory only (never written to disk), forgotten after keepMinutes, and
// never taken while a password or hidden field has the keyboard, nor when a
// password manager marks the copy as secret.
class Clipboard : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList clips READ clips NOTIFY clipsChanged)
    Q_PROPERTY(bool sensitiveField MEMBER m_sensitive)
    Q_PROPERTY(int keepMinutes READ keepMinutes WRITE setKeepMinutes NOTIFY clipsChanged)
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    explicit Clipboard(QObject *parent = nullptr);
    ~Clipboard() override;

    QStringList clips() const;
    int keepMinutes() const { return m_keepMinutes; }
    void setKeepMinutes(int minutes);
    bool available() const { return bool(m_manager); }

    Q_INVOKABLE void remove(int index);
    Q_INVOKABLE void clear();

    // From the data device.
    void offered(DataOffer *offer);

signals:
    void clipsChanged();

private:
    void bind();
    void add(const QString &text);
    void expire();

    struct Clip {
        QString text;
        QDateTime at;
    };
    std::unique_ptr<DataControlManager> m_manager;
    std::unique_ptr<DataDevice> m_device;
    QList<Clip> m_clips;
    bool m_sensitive = false;
    int m_keepMinutes = 60;
    QTimer m_expiry;
};

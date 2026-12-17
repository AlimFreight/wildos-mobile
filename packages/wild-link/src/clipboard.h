// The phone's clipboard through wlr-data-control, as the keyboard's
// clipboard panel reads it: what is copied, and setting it to what the
// computer copied. Text only.
#pragma once

#include <QHash>
#include <QObject>
#include <QTimer>
#include <QtWaylandClient/QWaylandClientExtensionTemplate>

#include "qwayland-wlr-data-control-unstable-v1.h"

#include <memory>

class LinkDataControl : public QWaylandClientExtensionTemplate<LinkDataControl>,
                        public QtWayland::zwlr_data_control_manager_v1
{
public:
    LinkDataControl() : QWaylandClientExtensionTemplate(1) { initialize(); }
};

class LinkOffer : public QtWayland::zwlr_data_control_offer_v1
{
public:
    explicit LinkOffer(struct ::zwlr_data_control_offer_v1 *object) : QtWayland::zwlr_data_control_offer_v1(object) {}
    ~LinkOffer() override { destroy(); }
    QStringList types;

protected:
    void zwlr_data_control_offer_v1_offer(const QString &type) override { types << type; }
};

class Clipboard;

class LinkDevice : public QtWayland::zwlr_data_control_device_v1
{
public:
    LinkDevice(struct ::zwlr_data_control_device_v1 *object, Clipboard *clipboard);
    ~LinkDevice() override;

protected:
    void zwlr_data_control_device_v1_data_offer(struct ::zwlr_data_control_offer_v1 *id) override;
    void zwlr_data_control_device_v1_selection(struct ::zwlr_data_control_offer_v1 *id) override;
    void zwlr_data_control_device_v1_finished() override;

private:
    Clipboard *m_clipboard;
    QHash<struct ::zwlr_data_control_offer_v1 *, LinkOffer *> m_offers;
};

class LinkSource : public QtWayland::zwlr_data_control_source_v1
{
public:
    LinkSource(struct ::zwlr_data_control_source_v1 *object, const QByteArray &text, Clipboard *clipboard);
    ~LinkSource() override { destroy(); }

protected:
    void zwlr_data_control_source_v1_send(const QString &mime, int32_t fd) override;
    void zwlr_data_control_source_v1_cancelled() override;

private:
    QByteArray m_text;
    Clipboard *m_clipboard;
};

class Clipboard : public QObject
{
    Q_OBJECT
public:
    explicit Clipboard(QObject *parent = nullptr);
    ~Clipboard() override;

    QString text() const { return m_text; }
    bool sensitive() const { return m_sensitive; }
    // Puts text on the phone's clipboard. A sensitive one is cleared again
    // after 30 seconds unless something else was copied meanwhile.
    void set(const QString &text, bool sensitive);

    void offered(LinkOffer *offer);
    void sourceCancelled(LinkSource *source);

signals:
    // Something new was copied on the phone: secret if a password manager
    // said so, code if it looks like a one-time code.
    void copied(const QString &text, bool secret, bool code);

private:
    void bind();
    void clearIfStill(const QString &text);

    std::unique_ptr<LinkDataControl> m_manager;
    std::unique_ptr<LinkDevice> m_device;
    std::unique_ptr<LinkSource> m_source;
    QString m_text;
    bool m_sensitive = false;
    // What this agent put there, so it is not sent straight back.
    QString m_ours;
};

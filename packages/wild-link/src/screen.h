#pragma once

#include "agent.h"

// The picture of the phone in the computer's Phone widget: the home
// screen, which the shell keeps as a small JPEG while it sits on screen
// (wildos/home-preview.jpg in the runtime folder), never an app or the lock
// screen. Sent as wildos.screen {width, height} with the JPEG each time the
// computer connects, and again on wildos.screen.request; {unavailable:
// true} until the shell has one. Its own switch is the feature "screen".
class Screen : public Module
{
    Q_OBJECT
public:
    explicit Screen(Agent *agent);
    QString feature() const override { return QStringLiteral("screen"); }
    QStringList types() const override { return {QStringLiteral("wildos.screen.request")}; }
    void received(qint64, const QString &, const QJsonObject &) override { send(); }
    void connected() override { send(); }

private:
    void send();
};

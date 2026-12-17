// One Settings window at a time. The first wild-settings owns
// org.wildos.Settings on the session bus; a later launch hands its
// arguments (and its activation token, so the compositor lets the window
// come forward) to the first and exits.
#pragma once

#include <QObject>
#include <QStringList>

class Instance : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Settings")
public:
    explicit Instance(QObject *parent = nullptr);

    // True if this process is now the one instance; false if another one
    // took the arguments.
    bool claim(const QStringList &args);

public slots:
    Q_SCRIPTABLE void Open(const QStringList &args, const QString &activationToken);

signals:
    void openRequested(const QStringList &args);
};

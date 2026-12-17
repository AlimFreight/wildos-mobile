// Screenshots (power and volume down): the whole screen through the
// compositor's screencopy, saved as a PNG in ~/Pictures/Screenshots. A PNG
// the shell writes carries no location or any other metadata. Also what the
// thumbnail's Share, Edit and Delete do with it.
#pragma once

#include <QImage>
#include <QObject>
#include <QVariantList>
#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-wlr-screencopy-unstable-v1.h"

class ScreencopyManager
    : public QWaylandClientExtensionTemplate<ScreencopyManager>,
      public QtWayland::zwlr_screencopy_manager_v1
{
    Q_OBJECT
public:
    ScreencopyManager();
};

class Screenshot : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // Share sheet targets: recent Messages conversations [{name, number}]
    // and apps [{key, name, id}], as Photos offers them.
    Q_PROPERTY(QVariantList people READ people NOTIFY targetsChanged)
    Q_PROPERTY(QVariantList apps READ apps NOTIFY targetsChanged)
public:
    explicit Screenshot(QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    QVariantList people() const { return m_people; }
    QVariantList apps() const { return m_apps; }

    // Captures the screen now; taken() or failed() follows.
    Q_INVOKABLE void take();
    // A small JPEG of the screen, width wide, kept in the runtime folder as
    // wildos/home-preview.jpg for the phone link to send the computer; not
    // a screenshot of the person's, so nothing in Photos, no flash.
    Q_INVOKABLE void preview(int width);
    // To the trash, where Photos' deletions go too.
    Q_INVOKABLE bool remove(const QString &path);
    // Opens it in Photos.
    Q_INVOKABLE void edit(const QString &path);

    Q_INVOKABLE void refreshTargets();
    Q_INVOKABLE void sendTo(const QString &number, const QString &path);
    Q_INVOKABLE void openIn(const QString &appId, const QString &path);
    Q_INVOKABLE void copy(const QString &path);
    Q_INVOKABLE void saveToFiles(const QString &path);
    Q_INVOKABLE void print(const QString &path);

signals:
    void busyChanged();
    void targetsChanged();
    // Captured: the flash can run. The file follows with taken().
    void captured(int ms);
    void taken(const QString &path);
    void failed(const QString &reason);
    // After a share action: a line to show, and whether the sheet closes.
    void finished(const QString &message, bool ok);

private:
    void setBusy(bool busy);
    void save(const QImage &image);

    ScreencopyManager *m_manager = nullptr;
    bool m_busy = false;
    QVariantList m_people;
    QVariantList m_apps;
};

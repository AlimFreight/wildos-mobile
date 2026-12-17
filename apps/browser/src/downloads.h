// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Angelfish's DownloadManager and DownloadsModel (lib/downloadmanager.h,
// src/downloadsmodel.h) in one class. Files go to the Downloads folder, the
// one folder the app's files:downloads permission opens to it.

#include <QAbstractListModel>
#include <QWebEngineDownloadRequest>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

class Downloads : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int active READ active NOTIFY activeChanged)
public:
    enum Role { FileNameRole = Qt::UserRole + 1, PathRole, StateRole, ReceivedRole, TotalRole, UrlRole };

    static Downloads *instance();
    static Downloads *create(QQmlEngine *, QJSEngine *) { return instance(); }

    // Accepts a download the profile was asked for, into ~/Downloads under
    // a name that does not replace a file already there.
    void add(QWebEngineDownloadRequest *download);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int active() const;

    Q_INVOKABLE void cancel(int row);
    Q_INVOKABLE void remove(int row);
    Q_INVOKABLE void clearFinished();
    Q_INVOKABLE QString folder() const;

signals:
    void activeChanged();
    void finished(const QString &fileName, bool ok);

private:
    explicit Downloads(QObject *parent = nullptr);
    QList<QWebEngineDownloadRequest *> m_items;
};

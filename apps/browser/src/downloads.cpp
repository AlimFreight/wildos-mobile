// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "downloads.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

Downloads::Downloads(QObject *parent)
    : QAbstractListModel(parent)
{
}

Downloads *Downloads::instance()
{
    static Downloads *s = new Downloads;
    return s;
}

QString Downloads::folder() const
{
    return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
}

void Downloads::add(QWebEngineDownloadRequest *download)
{
    const QString dir = folder();
    QDir().mkpath(dir);
    QString name = QFileInfo(download->downloadFileName()).fileName();
    if (name.isEmpty()) {
        name = QStringLiteral("download");
    }
    const QFileInfo fi(name);
    QString candidate = name;
    for (int n = 2; QFileInfo::exists(dir + u'/' + candidate); ++n) {
        candidate = fi.suffix().isEmpty() ? QStringLiteral("%1 (%2)").arg(fi.completeBaseName()).arg(n)
                                          : QStringLiteral("%1 (%2).%3").arg(fi.completeBaseName()).arg(n).arg(fi.suffix());
    }
    download->setDownloadDirectory(dir);
    download->setDownloadFileName(candidate);

    beginInsertRows({}, 0, 0);
    m_items.prepend(download);
    endInsertRows();
    auto refresh = [this, download] {
        const int row = m_items.indexOf(download);
        if (row >= 0) {
            emit dataChanged(index(row), index(row));
        }
    };
    connect(download, &QWebEngineDownloadRequest::receivedBytesChanged, this, refresh);
    connect(download, &QWebEngineDownloadRequest::stateChanged, this, [this, download, refresh](auto state) {
        refresh();
        emit activeChanged();
        if (state == QWebEngineDownloadRequest::DownloadCompleted) {
            emit finished(download->downloadFileName(), true);
        } else if (state == QWebEngineDownloadRequest::DownloadInterrupted) {
            emit finished(download->downloadFileName(), false);
        }
    });
    download->accept();
    emit activeChanged();
}

int Downloads::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant Downloads::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) {
        return {};
    }
    const QWebEngineDownloadRequest *d = m_items.at(index.row());
    switch (role) {
    case FileNameRole: return d->downloadFileName();
    case PathRole: return QString(d->downloadDirectory() + u'/' + d->downloadFileName());
    case StateRole: return int(d->state());
    case ReceivedRole: return d->receivedBytes();
    case TotalRole: return d->totalBytes();
    case UrlRole: return d->url();
    }
    return {};
}

QHash<int, QByteArray> Downloads::roleNames() const
{
    return {{FileNameRole, "fileName"}, {PathRole, "path"}, {StateRole, "downloadState"},
            {ReceivedRole, "received"}, {TotalRole, "total"}, {UrlRole, "url"}};
}

int Downloads::active() const
{
    int n = 0;
    for (const auto *d : m_items) {
        n += d->state() == QWebEngineDownloadRequest::DownloadInProgress;
    }
    return n;
}

void Downloads::cancel(int row)
{
    if (row >= 0 && row < m_items.size()) {
        m_items.at(row)->cancel();
    }
}

void Downloads::remove(int row)
{
    if (row < 0 || row >= m_items.size()) {
        return;
    }
    QWebEngineDownloadRequest *d = m_items.at(row);
    d->cancel();
    beginRemoveRows({}, row, row);
    m_items.removeAt(row);
    endRemoveRows();
    emit activeChanged();
}

void Downloads::clearFinished()
{
    for (int row = int(m_items.size()) - 1; row >= 0; --row) {
        if (m_items.at(row)->isFinished()) {
            beginRemoveRows({}, row, row);
            m_items.removeAt(row);
            endRemoveRows();
        }
    }
}

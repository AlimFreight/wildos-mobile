// WebDAV multistatus answers (RFC 4918), as CardDAV and CalDAV servers send
// them, read into plain values. Properties are keyed by local name; the
// namespaces these servers use never clash on the names read here.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace dav
{

struct Response {
    QString href;
    int status = 0;                       // of the response itself, if given
    QHash<QString, QString> props;        // text of each property found (200)
    QHash<QString, QStringList> hrefs;    // href children, such as a home set
    QStringList types;                    // resourcetype children
    QStringList components;               // supported-calendar-component-set
    QStringList privileges;               // current-user-privilege-set
    QStringList missing;                  // properties answered 404
};

QList<Response> parseMultistatus(const QByteArray &xml, QString *syncToken = nullptr);

}

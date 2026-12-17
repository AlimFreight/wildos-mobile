#include "xml.h"

#include <QUrl>
#include <QXmlStreamReader>

namespace dav
{

namespace
{
int statusCode(const QString &line)
{
    // "HTTP/1.1 200 OK"
    const QStringList parts = line.split(u' ', Qt::SkipEmptyParts);
    return parts.size() >= 2 ? parts.at(1).toInt() : 0;
}
}

QList<Response> parseMultistatus(const QByteArray &xml, QString *syncToken)
{
    QList<Response> out;
    QXmlStreamReader r(xml);
    Response cur;
    bool inResponse = false;
    bool inPropstat = false;
    bool inProp = false;
    int propstatStatus = 0;
    Response pending; // properties of the current propstat until its status is known
    QStringList stack;
    QString currentProp;

    auto flushPropstat = [&] {
        if (propstatStatus == 200 || propstatStatus == 0) {
            for (auto it = pending.props.cbegin(); it != pending.props.cend(); ++it) {
                cur.props.insert(it.key(), it.value());
            }
            for (auto it = pending.hrefs.cbegin(); it != pending.hrefs.cend(); ++it) {
                cur.hrefs.insert(it.key(), it.value());
            }
            cur.types << pending.types;
            cur.components << pending.components;
            cur.privileges << pending.privileges;
        } else if (propstatStatus == 404) {
            cur.missing << pending.props.keys();
        }
        pending = Response();
    };

    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const QString name = r.name().toString();
            stack << name;
            if (name == u"response") {
                cur = Response();
                inResponse = true;
            } else if (inResponse && name == u"propstat") {
                inPropstat = true;
                propstatStatus = 0;
                pending = Response();
            } else if (inPropstat && name == u"prop") {
                inProp = true;
            } else if (inProp && currentProp.isEmpty()) {
                currentProp = name;
                pending.props.insert(name, QString());
            } else if (inProp && currentProp == u"resourcetype") {
                pending.types << name;
            } else if (inProp && currentProp == u"supported-calendar-component-set" && name == u"comp") {
                pending.components << r.attributes().value("name").toString().toUpper();
            } else if (inProp && currentProp == u"current-user-privilege-set" && stack.size() >= 2
                       && stack.at(stack.size() - 2) == u"privilege") {
                pending.privileges << name;
            } else if (inProp && name == u"href") {
                const QString h = QUrl::fromPercentEncoding(r.readElementText().trimmed().toUtf8());
                pending.hrefs[currentProp] << h;
                stack.removeLast();
            } else if (!inResponse && name == u"sync-token" && syncToken) {
                *syncToken = r.readElementText().trimmed();
                stack.removeLast();
            } else if (inResponse && !inPropstat && name == u"href") {
                cur.href = QUrl::fromPercentEncoding(r.readElementText().trimmed().toUtf8());
                stack.removeLast();
            } else if (inResponse && name == u"status") {
                const int code = statusCode(r.readElementText());
                stack.removeLast();
                if (inPropstat) {
                    propstatStatus = code;
                } else {
                    cur.status = code;
                }
            }
        } else if (r.isCharacters() && inProp && !currentProp.isEmpty() && !r.isWhitespace()) {
            pending.props[currentProp] += r.text().toString();
        } else if (r.isCharacters() && inProp && !currentProp.isEmpty()
                   && (currentProp == u"address-data" || currentProp == u"calendar-data")) {
            pending.props[currentProp] += r.text().toString();
        } else if (r.isEndElement()) {
            const QString name = r.name().toString();
            if (!stack.isEmpty()) {
                stack.removeLast();
            }
            if (inProp && name == currentProp && (stack.isEmpty() || stack.last() == u"prop")) {
                currentProp.clear();
            } else if (name == u"prop" && inPropstat) {
                inProp = false;
            } else if (name == u"propstat") {
                flushPropstat();
                inPropstat = false;
            } else if (name == u"response") {
                out << cur;
                inResponse = false;
            }
        }
    }
    for (Response &resp : out) {
        for (auto it = resp.props.begin(); it != resp.props.end(); ++it) {
            if (it.key() != u"address-data" && it.key() != u"calendar-data") {
                it.value() = it.value().trimmed();
            }
        }
    }
    return out;
}

}

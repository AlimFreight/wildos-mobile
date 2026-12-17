#include "numbers.h"

namespace numbers
{

QString digits(const QString &number)
{
    QString out;
    for (const QChar c : number) {
        if (c.isDigit()) {
            out += c;
        } else if (c == u'+' && out.isEmpty()) {
            out += c;
        }
    }
    return out == u"+" ? QString() : out;
}

QString key(const QString &number)
{
    QString d = digits(number);
    if (d.startsWith(u'+')) {
        d.remove(0, 1);
    }
    return d.size() > 9 ? d.right(9) : d;
}

}

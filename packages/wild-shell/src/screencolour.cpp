#include "screencolour.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

void ScreenColour::set(const QVariantList &matrix)
{
    static const double identity[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    if (matrix.size() != 12) {
        return;
    }
    QString text;
    bool plain = true;
    for (int i = 0; i < 12; i++) {
        const double v = matrix.at(i).toDouble();
        plain = plain && qAbs(v - identity[i]) < 0.0005;
        text += QString::number(v, 'f', 4) + ((i % 4 == 3) ? QStringLiteral("\n") : QStringLiteral(" "));
    }
    if (text == m_last) {
        return;
    }
    m_last = text;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wildos";
    const QString path = dir + "/colour-matrix";
    if (plain) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(dir);
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(text.toUtf8());
        f.commit();
    }
}

void ScreenColour::setZoom(double level, bool followTyping)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/wildos";
    const QString path = dir + "/zoom";
    if (level <= 1.001) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(dir);
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QString::number(level, 'f', 2).toUtf8() + (followTyping ? " follow\n" : " still\n"));
        f.commit();
    }
}

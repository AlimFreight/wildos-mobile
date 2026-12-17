#include "emojiglyph.h"

#include <QFont>
#include <QPainter>

EmojiGlyph::EmojiGlyph(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
}

void EmojiGlyph::setText(const QString &text)
{
    if (text != m_text) {
        m_text = text;
        emit textChanged();
        update();
    }
}

void EmojiGlyph::setPixelSize(qreal size)
{
    if (!qFuzzyCompare(size, m_pixelSize)) {
        m_pixelSize = size;
        emit textChanged();
        update();
    }
}

void EmojiGlyph::paint(QPainter *painter)
{
    QFont font(QStringLiteral("Noto Color Emoji"));
    font.setPixelSize(qMax(1, qRound(m_pixelSize)));
    painter->setFont(font);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawText(boundingRect(), Qt::AlignCenter, m_text);
}

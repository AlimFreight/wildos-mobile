#pragma once

#include <QQuickPaintedItem>

// One emoji drawn with QPainter. Qt Quick's own text draws colour bitmap
// fonts (Noto Color Emoji) as one-colour shapes; the raster painter keeps
// their colours.
class EmojiGlyph : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(qreal pixelSize READ pixelSize WRITE setPixelSize NOTIFY textChanged)

public:
    explicit EmojiGlyph(QQuickItem *parent = nullptr);
    QString text() const { return m_text; }
    void setText(const QString &text);
    qreal pixelSize() const { return m_pixelSize; }
    void setPixelSize(qreal size);
    void paint(QPainter *painter) override;

signals:
    void textChanged();

private:
    QString m_text;
    qreal m_pixelSize = 26;
};

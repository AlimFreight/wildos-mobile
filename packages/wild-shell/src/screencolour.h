#pragma once

#include <QObject>
#include <QVariantList>

// The colour matrix the compositor draws the screen through (wild-colour.c
// in wild-compositor): three rows of red, green, blue and an offset, written
// to $XDG_RUNTIME_DIR/wildos/colour-matrix. Main.qml works it out from Night
// Light, Extra dim and colour inversion.
class ScreenColour : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // Twelve numbers, row by row; the identity removes the file, so the
    // compositor skips the pass.
    Q_INVOKABLE void set(const QVariantList &matrix);
    // Magnification (wild-zoom.c): the level, 1 for none, and whether it
    // follows the text cursor while typing.
    Q_INVOKABLE void setZoom(double level, bool followTyping);

private:
    QString m_last;
};

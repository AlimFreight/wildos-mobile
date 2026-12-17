// SPDX-License-Identifier: GPL-3.0-or-later
// Draws a session's screen and scrollback, and turns touch into scrolling,
// selection and pinch. Typing comes from the app's own keyboard (QML) and
// from a hardware keyboard.
#pragma once

#include "termengine.h"

#include <QColor>
#include <QElapsedTimer>
#include <QFont>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>

class Session;

class TerminalView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Session *session READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(qreal pixelSize READ pixelSize WRITE setPixelSize NOTIFY fontChanged)
    Q_PROPERTY(QStringList families READ families WRITE setFamilies NOTIFY fontChanged)
    Q_PROPERTY(qreal lineSpacing READ lineSpacing WRITE setLineSpacing NOTIFY fontChanged)
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(QColor background READ background NOTIFY themeChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor WRITE setSelectionColor NOTIFY themeChanged)
    Q_PROPERTY(QString cursorShape READ cursorShape WRITE setCursorShape NOTIFY cursorChanged)
    Q_PROPERTY(bool cursorBlink READ cursorBlink WRITE setCursorBlink NOTIFY cursorChanged)
    Q_PROPERTY(bool ctrl READ ctrl WRITE setCtrl NOTIFY modifiersChanged)
    Q_PROPERTY(bool alt READ alt WRITE setAlt NOTIFY modifiersChanged)
    Q_PROPERTY(bool volumeCtrl READ volumeCtrl WRITE setVolumeCtrl NOTIFY modifiersChanged)
    Q_PROPERTY(QString ghost READ ghost WRITE setGhost NOTIFY ghostChanged)
    Q_PROPERTY(int rows READ rows NOTIFY gridChanged)
    Q_PROPERTY(int cols READ cols NOTIFY gridChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(QRectF selectionRect READ selectionRect NOTIFY selectionChanged)
    Q_PROPERTY(bool scrolledBack READ scrolledBack NOTIFY scrolledChanged)

public:
    explicit TerminalView(QQuickItem *parent = nullptr);

    void paint(QPainter *painter) override;

    Session *session() const { return m_session; }
    void setSession(Session *s);
    qreal pixelSize() const { return m_pixelSize; }
    void setPixelSize(qreal px);
    QStringList families() const { return m_families; }
    void setFamilies(const QStringList &f);
    qreal lineSpacing() const { return m_lineSpacing; }
    void setLineSpacing(qreal s);
    QString theme() const { return m_theme; }
    void setTheme(const QString &t);
    QColor background() const { return QColor(m_bg); }
    QColor selectionColor() const { return m_selColor; }
    void setSelectionColor(const QColor &c);
    QString cursorShape() const { return m_cursorShape; }
    void setCursorShape(const QString &s);
    bool cursorBlink() const { return m_cursorBlink; }
    void setCursorBlink(bool b);
    bool ctrl() const { return m_ctrl; }
    void setCtrl(bool on);
    bool alt() const { return m_alt; }
    void setAlt(bool on);
    bool volumeCtrl() const { return m_volumeCtrl; }
    void setVolumeCtrl(bool on);
    QString ghost() const { return m_ghost; }
    void setGhost(const QString &g);
    int rows() const { return m_rows; }
    int cols() const { return m_cols; }
    bool hasSelection() const { return m_hasSel; }
    QRectF selectionRect() const;
    bool scrolledBack() const { return m_scroll > 0; }

    // From the app's keyboard: a character, or a key by name (Enter, Tab,
    // Up...). Ctrl and Alt are spent by the next one, as on Termux.
    Q_INVOKABLE void typeText(const QString &text);
    Q_INVOKABLE void pressKey(const QString &key);
    Q_INVOKABLE QString selectedText() const;
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void scrollToBottom();

signals:
    void sessionChanged();
    void fontChanged();
    void themeChanged();
    void cursorChanged();
    void modifiersChanged();
    void ghostChanged();
    void gridChanged();
    void selectionChanged();
    void scrolledChanged();
    void tapped();
    // A long press on blank space: there is nothing to copy, only to paste.
    void heldEmpty(qreal x, qreal y);
    void selectionFinished();
    void pinchStarted();
    void pinchUpdated(qreal scale);
    void pinchFinished();
    void keyTyped();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    bool event(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void touchEvent(QTouchEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseUngrabEvent() override;
    void touchUngrabEvent() override;

private:
    void relayout();
    void sessionUpdated();
    QRgb colour(const VTermColor &c, bool foreground) const;
    QPoint cellAt(QPointF p) const;
    bool selected(int line, int col) const;
    void spendModifiers();
    void down(QPointF p);
    void move(QPointF p);
    void up(QPointF p);
    void cancelGesture();
    void holdFired();
    void scrollBy(qreal pixels);
    void flingStep();
    void wake();
    qreal top() const;

    QPointer<Session> m_session;
    QMetaObject::Connection m_updated;
    QFont m_font;
    qreal m_pixelSize = 16;
    QStringList m_families{QStringLiteral("JetBrains Mono NL"), QStringLiteral("DejaVu Sans Mono"),
                           QStringLiteral("monospace")};
    qreal m_lineSpacing = 1.52;
    qreal m_cw = 8;
    qreal m_lh = 19;
    qreal m_ascent = 12;
    int m_rows = 0;
    int m_cols = 0;

    QString m_theme = QStringLiteral("wild");
    QRgb m_bg = 0;
    QRgb m_fg = 0;
    QRgb m_palette[16] = {};
    QColor m_selColor{143, 180, 255, 90};

    QString m_cursorShape = QStringLiteral("block");
    bool m_cursorBlink = true;
    bool m_blinkOn = true;
    QTimer m_blink;

    bool m_ctrl = false;
    bool m_alt = false;
    bool m_volumeCtrl = false;
    bool m_volumeHeld = false;
    QString m_ghost;

    int m_scroll = 0;
    qreal m_scrollRest = 0;
    quint64 m_pushed = 0;

    bool m_hasSel = false;
    QPoint m_selA; // (col, line)
    QPoint m_selB;
    QPoint m_anchorFirst;
    QPoint m_anchorLast;

    enum class Gesture { None, Pending, Scroll, Select, Pinch };
    Gesture m_gesture = Gesture::None;
    QPointF m_start;
    QPointF m_last;
    QTimer m_hold;
    QElapsedTimer m_moved;
    qreal m_velocity = 0;
    QTimer m_fling;
    qreal m_pinchStart = 0;
};

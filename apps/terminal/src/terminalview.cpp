// SPDX-License-Identifier: GPL-3.0-or-later
#include "terminalview.h"

#include "session.h"

#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QPainter>
#include <QStyleHints>
#include <QTouchEvent>

#include <cmath>

namespace {

// Wild dark: the Session board's colours (#0d0f15 under #d7deef, the
// prompt's #5fd39a, folders in the accent's #8fb4ff, errors in #f0a9a8).
const QRgb kWild[18] = {
    0xff1f2228, 0xfff0a9a8, 0xff5fd39a, 0xfff2d17c, 0xff8fb4ff, 0xffc6a8ff, 0xff7fd4e0, 0xffd7deef,
    0xff757a85, 0xffffc2c1, 0xff8be6b5, 0xffffe3a3, 0xffb7cdff, 0xffddc8ff, 0xffa8e7ef, 0xffffffff,
    0xff0d0f15, 0xffd7deef,
};
// Wild light: the same hues darkened to read on a pale screen. White and
// bright white are inks here, so text a program prints "in white" for
// emphasis still shows.
const QRgb kWildLight[18] = {
    0xff1f2228, 0xffc4352b, 0xff1e8a5a, 0xff94690a, 0xff3a62c8, 0xff8a4fc8, 0xff1a7f91, 0xff5f6570,
    0xff8a8f99, 0xffd9473c, 0xff23a067, 0xffad7c0c, 0xff4f78dc, 0xffa065dc, 0xff2296aa, 0xff1f232b,
    0xfff6f7f9, 0xff1f232b,
};
// xterm's own, for people who expect them.
const QRgb kClassic[18] = {
    0xff000000, 0xffcd0000, 0xff00cd00, 0xffcdcd00, 0xff0000ee, 0xffcd00cd, 0xff00cdcd, 0xffe5e5e5,
    0xff7f7f7f, 0xffff0000, 0xff00ff00, 0xffffff00, 0xff5c5cff, 0xffff00ff, 0xff00ffff, 0xffffffff,
    0xff000000, 0xffe5e5e5,
};

QRgb cube(int idx)
{
    if (idx >= 232) {
        const int v = 8 + 10 * (idx - 232);
        return qRgb(v, v, v);
    }
    idx -= 16;
    static const int level[6] = {0, 95, 135, 175, 215, 255};
    return qRgb(level[(idx / 36) % 6], level[(idx / 6) % 6], level[idx % 6]);
}

QRgb blend(QRgb under, const QColor &over)
{
    const qreal a = over.alphaF();
    return qRgb(int(qRed(under) * (1 - a) + over.red() * a), int(qGreen(under) * (1 - a) + over.green() * a),
                int(qBlue(under) * (1 - a) + over.blue() * a));
}

} // namespace

TerminalView::TerminalView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setFlag(ItemIsFocusScope, false);
    setActiveFocusOnTab(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptTouchEvents(true);
    setOpaquePainting(true);
    setAntialiasing(true);
    setTheme(m_theme);
    m_blink.setInterval(530);
    connect(&m_blink, &QTimer::timeout, this, [this] {
        m_blinkOn = !m_blinkOn;
        update();
    });
    m_hold.setSingleShot(true);
    m_hold.setInterval(QGuiApplication::styleHints()->mousePressAndHoldInterval());
    connect(&m_hold, &QTimer::timeout, this, &TerminalView::holdFired);
    m_fling.setInterval(16);
    connect(&m_fling, &QTimer::timeout, this, &TerminalView::flingStep);
    relayout();
}

void TerminalView::setSession(Session *s)
{
    if (s == m_session) {
        return;
    }
    disconnect(m_updated);
    m_session = s;
    m_scroll = 0;
    m_scrollRest = 0;
    m_hasSel = false;
    if (s) {
        m_pushed = s->engine().pushed();
        m_updated = connect(s, &Session::updated, this, &TerminalView::sessionUpdated);
        if (m_rows > 0 && m_cols > 0) {
            s->setSize(m_rows, m_cols);
        }
    }
    emit sessionChanged();
    emit selectionChanged();
    emit scrolledChanged();
    wake();
}

void TerminalView::setPixelSize(qreal px)
{
    if (px > 0 && !qFuzzyCompare(px, m_pixelSize)) {
        m_pixelSize = px;
        relayout();
        emit fontChanged();
    }
}

void TerminalView::setFamilies(const QStringList &f)
{
    if (f != m_families && !f.isEmpty()) {
        m_families = f;
        relayout();
        emit fontChanged();
    }
}

void TerminalView::setLineSpacing(qreal s)
{
    if (s > 0.8 && !qFuzzyCompare(s, m_lineSpacing)) {
        m_lineSpacing = s;
        relayout();
        emit fontChanged();
    }
}

void TerminalView::setTheme(const QString &t)
{
    m_theme = t;
    const QRgb *p = t == u"classic" ? kClassic : t == u"wildlight" ? kWildLight : kWild;
    for (int i = 0; i < 16; ++i) {
        m_palette[i] = p[i];
    }
    m_bg = p[16];
    m_fg = p[17];
    setFillColor(QColor(m_bg));
    update();
    emit themeChanged();
}

void TerminalView::setSelectionColor(const QColor &c)
{
    m_selColor = c;
    update();
    emit themeChanged();
}

void TerminalView::setCursorShape(const QString &s)
{
    if (s != m_cursorShape) {
        m_cursorShape = s;
        update();
        emit cursorChanged();
    }
}

void TerminalView::setCursorBlink(bool b)
{
    if (b != m_cursorBlink) {
        m_cursorBlink = b;
        wake();
        emit cursorChanged();
    }
}

void TerminalView::setCtrl(bool on)
{
    if (on != m_ctrl) {
        m_ctrl = on;
        emit modifiersChanged();
    }
}

void TerminalView::setAlt(bool on)
{
    if (on != m_alt) {
        m_alt = on;
        emit modifiersChanged();
    }
}

void TerminalView::setVolumeCtrl(bool on)
{
    if (on != m_volumeCtrl) {
        m_volumeCtrl = on;
        m_volumeHeld = false;
        emit modifiersChanged();
    }
}

void TerminalView::setGhost(const QString &g)
{
    if (g != m_ghost) {
        m_ghost = g;
        update();
        emit ghostChanged();
    }
}

void TerminalView::relayout()
{
    m_font = QFont();
    m_font.setFamilies(m_families);
    m_font.setStyleHint(QFont::TypeWriter);
    m_font.setFixedPitch(true);
    m_font.setKerning(false);
    m_font.setPixelSize(std::max(6, int(std::lround(m_pixelSize))));
    m_font.setHintingPreference(QFont::PreferFullHinting);
    const QFontMetricsF fm(m_font);
    m_cw = std::max<qreal>(1, fm.horizontalAdvance(QLatin1Char('M')));
    m_lh = std::max<qreal>(fm.height(), std::round(m_font.pixelSize() * m_lineSpacing));
    m_ascent = std::round((m_lh - fm.height()) / 2 + fm.ascent());
    const int cols = std::max(2, int(width() / m_cw));
    const int rows = std::max(2, int(height() / m_lh));
    if (cols != m_cols || rows != m_rows) {
        m_cols = cols;
        m_rows = rows;
        emit gridChanged();
    }
    if (m_session && width() > 0 && height() > 0) {
        m_session->setSize(m_rows, m_cols);
    }
    update();
}

void TerminalView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        relayout();
    }
}

qreal TerminalView::top() const
{
    // The grid sits on the bottom edge, as on the board, so the prompt
    // stays by the keys whatever the height left over.
    return std::max<qreal>(0, height() - m_rows * m_lh);
}

void TerminalView::sessionUpdated()
{
    if (!m_session) {
        return;
    }
    const quint64 pushed = m_session->engine().pushed();
    const int delta = int(pushed - m_pushed);
    m_pushed = pushed;
    if (delta > 0) {
        // Reading back while output scrolls: the lines stay put under the finger.
        if (m_scroll > 0) {
            m_scroll = std::min(m_scroll + delta, m_session->engine().scrollback());
        }
        if (m_hasSel) {
            m_selA.ry() -= delta;
            m_selB.ry() -= delta;
            m_anchorFirst.ry() -= delta;
            m_anchorLast.ry() -= delta;
            emit selectionChanged();
        }
    }
    m_scroll = std::min(m_scroll, m_session->engine().scrollback());
    wake();
}

void TerminalView::wake()
{
    m_blinkOn = true;
    if (m_cursorBlink && m_session && m_session->running()) {
        m_blink.start();
    } else {
        m_blink.stop();
    }
    update();
}

QRgb TerminalView::colour(const VTermColor &c, bool foreground) const
{
    if (foreground && VTERM_COLOR_IS_DEFAULT_FG(&c)) {
        return m_fg;
    }
    if (!foreground && VTERM_COLOR_IS_DEFAULT_BG(&c)) {
        return m_bg;
    }
    if (VTERM_COLOR_IS_INDEXED(&c)) {
        return c.indexed.idx < 16 ? m_palette[c.indexed.idx] : cube(c.indexed.idx);
    }
    return qRgb(c.rgb.red, c.rgb.green, c.rgb.blue);
}

bool TerminalView::selected(int line, int col) const
{
    if (!m_hasSel) {
        return false;
    }
    QPoint a = m_selA;
    QPoint b = m_selB;
    if (b.y() < a.y() || (b.y() == a.y() && b.x() < a.x())) {
        std::swap(a, b);
    }
    if (line < a.y() || line > b.y()) {
        return false;
    }
    if (line == a.y() && col < a.x()) {
        return false;
    }
    if (line == b.y() && col > b.x()) {
        return false;
    }
    return true;
}

void TerminalView::paint(QPainter *p)
{
    p->fillRect(QRectF(0, 0, width(), height()), QColor(m_bg));
    if (!m_session) {
        return;
    }
    TermEngine &e = m_session->engine();
    const int rows = std::min(m_rows, e.rows());
    const int cols = std::min(m_cols, e.cols());
    const qreal y0 = top();
    QFont bold = m_font;
    bold.setWeight(QFont::Bold);
    QFont italic = m_font;
    italic.setItalic(true);
    QFont boldItalic = bold;
    boldItalic.setItalic(true);

    const VTermPos cur = e.cursor();
    const bool cursorHere = m_scroll == 0 && e.cursorVisible() && m_session->running();

    struct Run {
        int col = -1;
        QString text;
        QRgb fg = 0;
        int style = 0;
    } run;
    auto flush = [&](qreal y) {
        if (run.col < 0 || run.text.isEmpty()) {
            run.col = -1;
            run.text.clear();
            return;
        }
        p->setFont((run.style & 3) == 3 ? boldItalic : (run.style & 1) ? bold : (run.style & 2) ? italic : m_font);
        p->setPen(QColor(run.fg));
        p->drawText(QPointF(run.col * m_cw, y + m_ascent), run.text);
        run.col = -1;
        run.text.clear();
    };

    VTermScreenCell cell;
    for (int r = 0; r < rows; ++r) {
        const int line = r - m_scroll;
        const qreal y = y0 + r * m_lh;
        for (int c = 0; c < cols; ++c) {
            if (!e.cell(line, c, &cell)) {
                break;
            }
            if (cell.chars[0] == uint32_t(-1)) {
                continue;
            }
            const int w = std::max(1, int(cell.width));
            QRgb fg = colour(cell.fg, true);
            QRgb bg = colour(cell.bg, false);
            if (cell.attrs.reverse) {
                std::swap(fg, bg);
            }
            if (selected(line, c)) {
                bg = blend(bg, m_selColor);
            }
            const QRectF box(c * m_cw, y, w * m_cw, m_lh);
            if (bg != m_bg) {
                p->fillRect(box, QColor(bg));
            }
            const int style = (cell.attrs.bold ? 1 : 0) | (cell.attrs.italic ? 2 : 0);
            if (cell.attrs.underline || cell.attrs.strike) {
                p->setPen(QPen(QColor(fg), std::max<qreal>(1, m_pixelSize / 14)));
                if (cell.attrs.underline) {
                    const qreal uy = y + m_ascent + std::max<qreal>(1.5, m_pixelSize / 8);
                    p->drawLine(QPointF(box.left(), uy), QPointF(box.right(), uy));
                }
                if (cell.attrs.strike) {
                    const qreal sy = y + m_ascent - m_pixelSize * 0.3;
                    p->drawLine(QPointF(box.left(), sy), QPointF(box.right(), sy));
                }
            }
            if (cell.chars[0] == 0 || cell.attrs.conceal) {
                continue;
            }
            QString glyph;
            for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && cell.chars[i]; ++i) {
                const char32_t ch = cell.chars[i];
                glyph += QString::fromUcs4(&ch, 1);
            }
            // Plain characters draw as one string; anything else on its own
            // cell, so a fallback font's wider glyph cannot push the grid.
            const bool plain = w == 1 && cell.chars[1] == 0 && cell.chars[0] < 0x2500;
            if (plain && run.col >= 0 && run.fg == fg && run.style == style && run.col + run.text.size() == c) {
                run.text += glyph;
                continue;
            }
            flush(y);
            run.col = c;
            run.text = glyph;
            run.fg = fg;
            run.style = style;
            if (!plain) {
                flush(y);
            }
        }
        flush(y);
    }

    if (cursorHere && cur.row < rows && cur.col < cols) {
        const qreal x = cur.col * m_cw;
        const qreal y = y0 + cur.row * m_lh;
        if (!m_ghost.isEmpty()) {
            QColor g(m_fg);
            g.setAlphaF(0.32);
            p->setFont(m_font);
            p->setPen(g);
            p->drawText(QPointF(x, y + m_ascent), m_ghost.left(cols - cur.col));
        }
        if (m_blinkOn || !m_cursorBlink) {
            const QColor cc(m_fg);
            if (m_cursorShape == u"bar") {
                p->fillRect(QRectF(x, y + 1, std::max<qreal>(2, m_pixelSize / 7), m_lh - 2), cc);
            } else if (m_cursorShape == u"underline") {
                const qreal h = std::max<qreal>(2, m_pixelSize / 7);
                p->fillRect(QRectF(x, y + m_lh - h - 1, m_cw, h), cc);
            } else {
                const qreal inset = std::round((m_lh - m_pixelSize * 1.2) / 2);
                const QRectF block(x, y + inset, m_cw, m_lh - 2 * inset);
                p->fillRect(block, cc);
                if (e.cell(cur.row, cur.col, &cell) && cell.chars[0] != 0 && cell.chars[0] != uint32_t(-1)) {
                    const char32_t ch = cell.chars[0];
                    p->setFont(cell.attrs.bold ? bold : m_font);
                    p->setPen(QColor(m_bg));
                    p->drawText(QPointF(x, y + m_ascent), QString::fromUcs4(&ch, 1));
                }
            }
        }
    }
}

QPoint TerminalView::cellAt(QPointF pt) const
{
    const int col = std::clamp(int(pt.x() / m_cw), 0, std::max(0, m_cols - 1));
    const int row = std::clamp(int(std::floor((pt.y() - top()) / m_lh)), 0, std::max(0, m_rows - 1));
    return QPoint(col, row - m_scroll);
}

QRectF TerminalView::selectionRect() const
{
    if (!m_hasSel) {
        return {};
    }
    const int ya = std::min(m_selA.y(), m_selB.y()) + m_scroll;
    const int yb = std::max(m_selA.y(), m_selB.y()) + m_scroll;
    const qreal x0 = ya == yb ? std::min(m_selA.x(), m_selB.x()) * m_cw : 0;
    const qreal x1 = ya == yb ? (std::max(m_selA.x(), m_selB.x()) + 1) * m_cw : m_cols * m_cw;
    return QRectF(x0, top() + ya * m_lh, x1 - x0, (yb - ya + 1) * m_lh);
}

QString TerminalView::selectedText() const
{
    if (!m_session || !m_hasSel) {
        return {};
    }
    return m_session->engine().text(m_selA.y(), m_selA.x(), m_selB.y(), m_selB.x());
}

void TerminalView::clearSelection()
{
    if (m_hasSel) {
        m_hasSel = false;
        update();
        emit selectionChanged();
    }
}

void TerminalView::scrollToBottom()
{
    if (m_scroll != 0) {
        m_scroll = 0;
        m_scrollRest = 0;
        m_fling.stop();
        update();
        emit scrolledChanged();
    }
}

void TerminalView::spendModifiers()
{
    setCtrl(false);
    setAlt(false);
}

void TerminalView::typeText(const QString &text)
{
    if (!m_session) {
        return;
    }
    clearSelection();
    scrollToBottom();
    m_session->type(text, m_ctrl || m_volumeHeld, m_alt);
    spendModifiers();
    wake();
    emit keyTyped();
}

void TerminalView::pressKey(const QString &key)
{
    if (!m_session) {
        return;
    }
    clearSelection();
    scrollToBottom();
    m_session->press(key, m_ctrl || m_volumeHeld, m_alt);
    spendModifiers();
    wake();
    emit keyTyped();
}

bool TerminalView::event(QEvent *e)
{
    // Esc and Tab belong to the program in the terminal, not to the window's
    // shortcuts (the app's Esc means Back) or focus chain.
    if (e->type() == QEvent::ShortcutOverride) {
        auto *k = static_cast<QKeyEvent *>(e);
        if (k->key() == Qt::Key_Escape || k->key() == Qt::Key_Tab || (k->modifiers() & Qt::ControlModifier)) {
            e->accept();
            return true;
        }
    }
    return QQuickPaintedItem::event(e);
}

void TerminalView::keyPressEvent(QKeyEvent *e)
{
    if (!m_session) {
        e->ignore();
        return;
    }
    if (e->key() == Qt::Key_VolumeDown && m_volumeCtrl) {
        m_volumeHeld = true;
        e->accept();
        return;
    }
    static const QHash<int, QString> names = {
        {Qt::Key_Return, "Enter"},     {Qt::Key_Enter, "Enter"},   {Qt::Key_Backspace, "Backspace"},
        {Qt::Key_Tab, "Tab"},          {Qt::Key_Escape, "Esc"},    {Qt::Key_Up, "Up"},
        {Qt::Key_Down, "Down"},        {Qt::Key_Left, "Left"},     {Qt::Key_Right, "Right"},
        {Qt::Key_Home, "Home"},        {Qt::Key_End, "End"},       {Qt::Key_PageUp, "PgUp"},
        {Qt::Key_PageDown, "PgDn"},    {Qt::Key_Delete, "Delete"}, {Qt::Key_Insert, "Insert"},
        {Qt::Key_Backtab, "Tab"},
    };
    const bool ctrl = (e->modifiers() & Qt::ControlModifier) || m_ctrl || m_volumeHeld;
    const bool alt = (e->modifiers() & Qt::AltModifier) || m_alt;
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    QString name = names.value(e->key());
    if (name.isEmpty() && e->key() >= Qt::Key_F1 && e->key() <= Qt::Key_F12) {
        name = QStringLiteral("F%1").arg(e->key() - Qt::Key_F1 + 1);
    }
    clearSelection();
    scrollToBottom();
    if (!name.isEmpty()) {
        m_session->press(name, ctrl, alt, shift || e->key() == Qt::Key_Backtab);
    } else if (ctrl && e->key() >= Qt::Key_A && e->key() <= Qt::Key_Z) {
        m_session->type(QString(QChar(char16_t(u'a' + (e->key() - Qt::Key_A)))), true, alt);
    } else if (!e->text().isEmpty() && e->text().at(0).isPrint()) {
        m_session->type(e->text(), ctrl, alt);
    } else {
        e->ignore();
        return;
    }
    spendModifiers();
    wake();
    e->accept();
}

void TerminalView::keyReleaseEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_VolumeDown && m_volumeCtrl) {
        m_volumeHeld = false;
        e->accept();
        return;
    }
    e->ignore();
}

void TerminalView::down(QPointF pt)
{
    m_fling.stop();
    m_velocity = 0;
    m_gesture = Gesture::Pending;
    m_start = pt;
    m_last = pt;
    m_moved.start();
    m_hold.start();
}

void TerminalView::move(QPointF pt)
{
    if (m_gesture == Gesture::None || m_gesture == Gesture::Pinch) {
        return;
    }
    if (m_gesture == Gesture::Select) {
        const QPoint c = cellAt(pt);
        // Dragging grows the selection a word at a time from the first one.
        QPoint a = m_anchorFirst;
        QPoint b = c;
        if (c.y() < m_anchorFirst.y() || (c.y() == m_anchorFirst.y() && c.x() < m_anchorFirst.x())) {
            a = m_anchorLast;
        }
        if (a != m_selA || b != m_selB) {
            m_selA = a;
            m_selB = b;
            update();
            emit selectionChanged();
        }
        return;
    }
    const QPointF d = pt - m_start;
    const qreal slop = QGuiApplication::styleHints()->startDragDistance();
    if (m_gesture == Gesture::Pending && std::hypot(d.x(), d.y()) > slop) {
        m_hold.stop();
        m_gesture = Gesture::Scroll;
        m_last = m_start;
    }
    if (m_gesture == Gesture::Scroll) {
        const qreal dy = pt.y() - m_last.y();
        const qreal ms = std::max<qreal>(1, m_moved.restart());
        m_velocity = 0.6 * m_velocity + 0.4 * (dy / ms);
        m_last = pt;
        scrollBy(dy);
    }
}

void TerminalView::up(QPointF pt)
{
    m_hold.stop();
    const Gesture g = m_gesture;
    m_gesture = Gesture::None;
    if (g == Gesture::Pending) {
        if (m_hasSel) {
            clearSelection();
        }
        emit tapped();
    } else if (g == Gesture::Scroll) {
        move(pt);
        if (m_moved.elapsed() < 80 && std::abs(m_velocity) > 0.3) {
            m_fling.start();
        }
    } else if (g == Gesture::Select) {
        emit selectionFinished();
    }
}

void TerminalView::cancelGesture()
{
    m_hold.stop();
    if (m_gesture == Gesture::Select) {
        emit selectionFinished();
    }
    if (m_gesture == Gesture::Pinch) {
        emit pinchFinished();
    }
    m_gesture = Gesture::None;
}

void TerminalView::holdFired()
{
    if (m_gesture != Gesture::Pending || !m_session) {
        return;
    }
    const QPoint c = cellAt(m_start);
    int first = 0;
    int last = 0;
    if (!m_session->engine().wordAt(c.y(), c.x(), &first, &last)) {
        m_gesture = Gesture::None;
        clearSelection();
        emit heldEmpty(m_start.x(), m_start.y());
        return;
    }
    m_gesture = Gesture::Select;
    m_anchorFirst = QPoint(first, c.y());
    m_anchorLast = QPoint(last, c.y());
    m_selA = m_anchorFirst;
    m_selB = m_anchorLast;
    m_hasSel = true;
    update();
    emit selectionChanged();
}

void TerminalView::scrollBy(qreal pixels)
{
    if (!m_session) {
        return;
    }
    TermEngine &e = m_session->engine();
    m_scrollRest += pixels;
    const int lines = int(m_scrollRest / m_lh);
    if (lines == 0) {
        return;
    }
    m_scrollRest -= lines * m_lh;
    if (e.altScreen()) {
        // Full screen programs have no scrollback of ours: they get the
        // wheel if they asked for the mouse, arrow keys if not (less, man).
        const VTermPos c = e.cursor();
        for (int i = 0; i < std::abs(lines); ++i) {
            if (e.mouseReporting()) {
                e.wheel(lines > 0, c.row, c.col);
            } else {
                m_session->press(lines > 0 ? QStringLiteral("Up") : QStringLiteral("Down"));
            }
        }
        return;
    }
    const int was = m_scroll;
    m_scroll = std::clamp(m_scroll + lines, 0, e.scrollback());
    if (m_scroll != was) {
        update();
        if ((was == 0) != (m_scroll == 0)) {
            emit scrolledChanged();
        }
        emit selectionChanged();
    } else {
        m_fling.stop();
    }
}

void TerminalView::flingStep()
{
    m_velocity *= 0.95;
    if (std::abs(m_velocity) < 0.02) {
        m_fling.stop();
        return;
    }
    scrollBy(m_velocity * 16);
}

void TerminalView::touchEvent(QTouchEvent *e)
{
    const auto &points = e->points();
    if (e->type() == QEvent::TouchCancel) {
        cancelGesture();
        e->accept();
        return;
    }
    if (points.size() >= 2) {
        const qreal d = QLineF(points[0].position(), points[1].position()).length();
        if (m_gesture != Gesture::Pinch) {
            if (m_gesture == Gesture::Select) {
                emit selectionFinished();
            }
            m_hold.stop();
            m_fling.stop();
            m_gesture = Gesture::Pinch;
            m_pinchStart = std::max<qreal>(1, d);
            emit pinchStarted();
        } else {
            emit pinchUpdated(d / m_pinchStart);
        }
        if (e->type() == QEvent::TouchEnd) {
            m_gesture = Gesture::None;
            emit pinchFinished();
        }
        e->accept();
        return;
    }
    if (points.isEmpty()) {
        e->accept();
        return;
    }
    const QPointF pt = points.first().position();
    if (m_gesture == Gesture::Pinch) {
        // One finger left after a pinch: the pinch is over, nothing else starts.
        if (e->type() == QEvent::TouchEnd || points.first().state() == QEventPoint::Released) {
            m_gesture = Gesture::None;
            emit pinchFinished();
        }
        e->accept();
        return;
    }
    switch (e->type()) {
    case QEvent::TouchBegin:
        forceActiveFocus(Qt::MouseFocusReason);
        down(pt);
        break;
    case QEvent::TouchUpdate:
        move(pt);
        break;
    case QEvent::TouchEnd:
        up(pt);
        break;
    default:
        break;
    }
    e->accept();
}

void TerminalView::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(Qt::MouseFocusReason);
    down(e->position());
    e->accept();
}

void TerminalView::mouseMoveEvent(QMouseEvent *e)
{
    move(e->position());
    e->accept();
}

void TerminalView::mouseReleaseEvent(QMouseEvent *e)
{
    up(e->position());
    e->accept();
}

void TerminalView::mouseUngrabEvent()
{
    cancelGesture();
}

void TerminalView::touchUngrabEvent()
{
    cancelGesture();
}

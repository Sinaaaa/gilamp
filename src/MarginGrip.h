#pragma once
#include <QColor>
#include <QEnterEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWidget>
#include <algorithm>
#include <cmath>

// The small solid rectangle shown on the gutter's drag line while it is hovered or dragged.
// A separate child widget (not part of the 4px-wide grip), so it can be wider than the hit area;
// it never takes mouse events.
class GripBadge : public QWidget {
public:
    explicit GripBadge(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        hide();
    }
    void setColor(const QColor &c) { if (c != m_color) { m_color = c; update(); } }
protected:
    void paintEvent(QPaintEvent *) override { QPainter p(this); p.fillRect(rect(), m_color); }
private:
    QColor m_color = Qt::gray;
};

class MarginGrip : public QWidget {
    Q_OBJECT
public:
    static constexpr int kHit = 4;
    static constexpr int kBadgeW = 10, kBadgeH = 40;   // the hover/drag rectangle (try 20 for a shorter one)
    explicit MarginGrip(QWidget *parent) : QWidget(parent)
    {
        setMouseTracking(true);                       // follow the mouse while merely hovering
        m_badge = new GripBadge(parent);
        m_badge->setFixedSize(kBadgeW, kBadgeH);
        setToolTip(tr("Drag at the very top or bottom to resize gutter; click anywhere on the edge to put the cursor at the start of that line"));
    }
    // normal = scrollbar handle colour, active = the handle's hover/pressed colour (while dragging)
    void setBadgeColors(const QColor &normal, const QColor &active)
    {
        m_colNormal = normal; m_colActive = active;
        if (m_badge->isVisible()) updateBadge(m_lastY);
    }
    void setEdge(int edge, int y, int height)
    {
        if (m_drag) return;
        m_y = y; m_height = height;
        const int x = std::max(0, edge - kHit / 2);
        if (x == geometry().x() && y == geometry().y() && kHit == geometry().width()
                && height == geometry().height() && isVisible()) { m_edgeLocal = edge - x; return; }
        m_edgeLocal = edge - x;
        setGeometry(x, y, kHit, height);
        update(); raise(); show();
        if (m_badge->isVisible()) updateBadge(m_lastY);
    }
signals:
    void dragged(int edgeX);
    void dragStarted();
    void dragFinished();
    void doubleClicked();
    void clicked(int y);             // press + release without dragging; y in the grip's (= viewport's) coordinates
protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!m_hover && !m_drag) return;
        QPainter p(this);
        p.setOpacity(m_drag ? 0.35 : 0.15);
        p.fillRect(rect(), palette().color(QPalette::Highlight));
    }
    void enterEvent(QEnterEvent *e) override
    {
        updateZone(int(e->position().y()));
    }
    void leaveEvent(QEvent *) override
    {
        if (!m_drag) {
            m_hover = false;
            update();
            m_badge->hide();
            unsetCursor();                              // let the editor restore its I-beam
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        const int ly = int(e->position().y());
        m_pressPos = e->position().toPoint();
        m_pressY = ly;
        m_dragMoved = false;
        m_sawDoubleClick = false;

        if (isHotZone(ly)) {
            // Start a resize drag
            m_drag = true;
            m_dx = m_edgeLocal - int(e->position().x());
            grabMouse();
            emit dragStarted();
            update();
            updateBadge(ly);
            setCursor(Qt::BlankCursor);
        } else {
            // Middle zone: prepare for a possible click-to-caret; do not grab
            m_pendingClick = true;
        }
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        const int ly = int(e->position().y());

        if (m_drag && (e->buttons() & Qt::LeftButton)) {
            if (std::abs(e->position().x() - m_pressPos.x()) > 3 ||
                std::abs(e->position().y() - m_pressPos.y()) > 3)
                m_dragMoved = true;
            const int edge = mapToParent(e->position().toPoint()).x() + m_dx;
            const int x = std::max(0, edge - kHit / 2);
            if (x != geometry().x()) {
                m_edgeLocal = edge - x;
                setGeometry(x, m_y, kHit, m_height);
                update();
            }
            emit dragged(edge);
            updateBadge(ly);                            // badge follows freely while dragging
            return;
        }

        // Not dragging
        if (m_pendingClick && (e->buttons() & Qt::LeftButton)) {
            // User moved while pressed in middle → cancel the click
            if (std::abs(e->position().x() - m_pressPos.x()) > 3 ||
                std::abs(e->position().y() - m_pressPos.y()) > 3)
                m_pendingClick = false;
        }

        updateZone(ly);
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;

        if (m_drag) {
            m_drag = false;
            releaseMouse();
            m_hover = false;
            update();
            m_badge->hide();
            unsetCursor();
            if (m_sawDoubleClick && !m_dragMoved) {
                m_sawDoubleClick = false;
                emit doubleClicked();
            } else {
                emit dragFinished();
                if (!m_dragMoved)
                    emit clicked(int(e->position().y()));
            }
        } else if (m_pendingClick) {
            // Pure click in the middle 90% → put caret at start of line
            m_pendingClick = false;
            emit clicked(m_pressY);
        }
        e->accept();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton)
            m_sawDoubleClick = true;
        e->accept();
    }
private:
    // Top 5% or bottom 5% of the grip height. Middle 90% is for click-to-caret only.
    bool isHotZone(int localY) const
    {
        if (m_height <= 0) return false;
        const int zone = std::max(8, m_height / 20);   // at least 8 px so small windows stay usable
        return localY < zone || localY >= m_height - zone;
    }

    // Update hover state, badge visibility and cursor according to the current zone.
    void updateZone(int localY)
    {
        if (isHotZone(localY)) {
            if (!m_hover) {
                m_hover = true;
                update();
            }
            updateBadge(localY);
            setCursor(Qt::BlankCursor);
        } else {
            if (m_hover) {
                m_hover = false;
                update();
                m_badge->hide();
            }
            setCursor(Qt::IBeamCursor);                 // normal text cursor in the middle
        }
    }

    // Centre the rectangle on the drag line, level with the mouse, kept inside the grip's height.
    void updateBadge(int localY)
    {
        m_lastY = localY;
        const QRect g = geometry();
        const int lo = g.y(), hi = std::max(lo, lo + g.height() - kBadgeH);
        const int y = std::clamp(g.y() + localY - kBadgeH / 2, lo, hi);
        m_badge->setColor(m_drag ? m_colActive : m_colNormal);
        m_badge->move(g.x() + kHit / 2 - kBadgeW / 2, y);
        m_badge->raise();
        m_badge->show();
    }

    GripBadge *m_badge = nullptr;
    QColor m_colNormal = Qt::gray, m_colActive = Qt::lightGray;
    int  m_lastY = 0;
    int  m_edgeLocal = kHit / 2, m_dx = 0, m_y = 0, m_height = 0;
    QPoint m_pressPos;
    int  m_pressY = 0;
    bool m_hover = false, m_drag = false, m_dragMoved = false;
    bool m_sawDoubleClick = false;
    bool m_pendingClick = false;                        // press started in middle zone
};

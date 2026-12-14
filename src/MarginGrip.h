#pragma once
#include <QEnterEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWidget>
#include <algorithm>
#include <cmath>

// Invisible 4px drag strip centred on the right edge of the gutter.
// SESSION-ONLY width/hidden: never written to disk, resets to automatic on launch.
// It MUST be a child of m_ed, NOT of m_ed->viewport() (viewport scrolls, m_ed does not).
// Drag-the-bar, snap-on-release: the bar follows the pointer, the gutter snaps on release.
// Fold strip is cropped like butter: dragging below the baseline fold width shrinks it.
// Double-click is deferred to mouseRelease (Qt fires it mid-drag on a quick re-grab).
class MarginGrip : public QWidget {
    Q_OBJECT
public:
    static constexpr int kHit = 4;
    explicit MarginGrip(QWidget *parent) : QWidget(parent)
    {
        setCursor(Qt::SplitHCursor);
        setToolTip(tr("Drag to resize gutter, drag all the way left to hide, double-click to restore"));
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
    }
signals:
    void dragged(int edgeX);
    void dragStarted();
    void dragFinished();
    void doubleClicked();
protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!m_hover && !m_drag) return;
        QPainter p(this);
        p.setOpacity(m_drag ? 0.35 : 0.15);
        p.fillRect(rect(), palette().color(QPalette::Highlight));
    }
    void enterEvent(QEnterEvent *) override { m_hover = true;  update(); }
    void leaveEvent(QEvent *) override      { if (!m_drag) { m_hover = false; update(); } }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        m_drag = true; m_dragMoved = false; m_sawDoubleClick = false;
        m_pressPos = e->position().toPoint();
        m_dx = m_edgeLocal - int(e->position().x());
        grabMouse();
        emit dragStarted();
        update();
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (m_drag && (e->buttons() & Qt::LeftButton)) {
            if (std::abs(e->position().x() - m_pressPos.x()) > 3
                    || std::abs(e->position().y() - m_pressPos.y()) > 3)
                m_dragMoved = true;
            const int edge = mapToParent(e->position().toPoint()).x() + m_dx;
            const int x = std::max(0, edge - kHit / 2);
            if (x != geometry().x()) { m_edgeLocal = edge - x; setGeometry(x, m_y, kHit, m_height); update(); }
            emit dragged(edge);
        }
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (!m_drag) return;
        m_drag = false;
        releaseMouse();
        m_hover = false;
        update();
        if (m_sawDoubleClick && !m_dragMoved) { m_sawDoubleClick = false; emit doubleClicked(); }
        else emit dragFinished();
        e->accept();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton) m_sawDoubleClick = true;
        e->accept();
    }
private:
    int  m_edgeLocal = kHit / 2, m_dx = 0, m_y = 0, m_height = 0;
    QPoint m_pressPos;
    bool m_hover = false, m_drag = false, m_dragMoved = false, m_sawDoubleClick = false;
};

#pragma once
#include <QEnterEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWidget>
#include <algorithm>
#include <cmath>

// Invisible 4px drag strip centred on the right edge of the gutter
// (line numbers + fold strip), spanning the full height of the editor.
// SESSION-ONLY: the gutter width / hidden state lives in MainWindow
// members, is never written to disk, and resets to automatic on launch.
//
// It MUST be a child of the editor widget itself (m_ed), NOT of
// m_ed->viewport(): the viewport is the scrolling surface, so anything
// parented to it scrolls up with the document and disappears.
// Parented to m_ed it is pinned: x = viewport()->x() + edge,
// y = viewport()->y(), height = viewport()->height().
//
// Behaviour: drag-the-bar, snap-on-release. While dragging, the GRIP
// itself follows the pointer and the gutter does NOT move at all.
// MainWindow only stores the pending edge during the drag and applies
// it (one updateLineMargin) on dragFinished.
//
// The fold strip is NOT protected: it is cropped like butter.
// Dragging the total gutter width below 16px shrinks the fold strip
// itself (half-clipped [+]/[-] boxes and all) instead of stopping at 16.
//
// Re-grab fixes: double-click is DEFERRED to mouseRelease (Qt fires
// mouseDoubleClickEvent mid-drag on a quick re-grab, which used to yank
// the gutter under the cursor), and setEdge()/mouseMove are no-ops when
// the geometry did not change, so clicking the bar and putting it back
// in the same spot costs nothing.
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
                && height == geometry().height() && isVisible()) {
            m_edgeLocal = edge - x;
            return;
        }
        m_edgeLocal = edge - x;
        setGeometry(x, y, kHit, height);
        update();
        raise();
        show();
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
            if (x != geometry().x()) {
                m_edgeLocal = edge - x;
                setGeometry(x, m_y, kHit, m_height);
                update();
            }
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
        if (m_sawDoubleClick && !m_dragMoved) {
            m_sawDoubleClick = false;
            emit doubleClicked();
        } else {
            emit dragFinished();
        }
        e->accept();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton) m_sawDoubleClick = true;  // decided at release, never mid-drag
        e->accept();
    }
private:
    int  m_edgeLocal = kHit / 2, m_dx = 0, m_y = 0, m_height = 0;
    QPoint m_pressPos;
    bool m_hover = false, m_drag = false, m_dragMoved = false, m_sawDoubleClick = false;
};

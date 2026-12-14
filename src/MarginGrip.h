#pragma once
#include <QMouseEvent>
#include <QWidget>

// Invisible drag handle laid over the right edge of the line-number margin.
// Being a real child widget of the editor viewport it has its own cursor and gets
// mouse events first, so Scintilla never sees the drag.
class MarginGrip : public QWidget {
    Q_OBJECT
public:
    explicit MarginGrip(QWidget *parent) : QWidget(parent)
    {
        setCursor(Qt::SplitHCursor);
        setToolTip(tr("Drag to resize"));
    }
signals:
    void dragged(int edgeX);   // wanted margin width, in viewport coordinates
protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        m_dx = width() / 2 - int(e->position().x());   // keep the edge under the pointer
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (e->buttons() & Qt::LeftButton)
            emit dragged(mapToParent(e->position().toPoint()).x() + m_dx);
    }
private:
    int m_dx = 0;
};

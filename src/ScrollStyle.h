#pragma once
// Flat, themed scrollbars for the two editor bars (vertical + horizontal), drawn by a style instead of a
// stylesheet. Same look as the old scrollbarCss() rules (slim track, rounded handle, no arrows), but the handle LENGTH
// is under our control, which Qt Style Sheets cannot do (they ignore max-width on a handle):
//   horizontal bar: handle is never longer than  screen width  / max-length divisor px (Preferences, default 48;
//                   a short text range => the tab is small and has to travel the whole track, i.e. slow horizontal
//                   scrolling). The old 28 px minimum stays (very long lines), but never above that maximum.
//   vertical bar:   handle is never shorter than screen height / min-length divisor px (Preferences, default 27;
//                   huge files => still a grabbable tab)
//   thickness:      painted handle is round(screen width / vertical divisor) px and round(screen height /
//                   horizontal divisor) px, divisors from Preferences (defaults 240 / 270, so 1920x1080 keeps
//                   the old 8 px / 4 px tab). The track is 2 px thicker than
//                   the tab, leaving the old inner gap; the tab stays flush with the outer edge.
// Limits and thickness are read from the bar's current screen on every call, so moving the window to another monitor just works.
// Lengths below are the PAINTED handle; the slider rect is 2 px longer (1 px margin at each end), as with the old CSS.
#include <QAbstractScrollArea>
#include <QColor>
#include <QCursor>
#include <QEvent>
#include <QGuiApplication>
#include <QList>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QProxyStyle>
#include <QScreen>
#include <QScrollBar>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStyleOptionSlider>
#include <QTimer>
#include <QWidget>
#include <QWindow>

class EditorScrollStyle : public QProxyStyle {
public:
    static constexpr int kEndMargins = 2, kSideGap = 2;
    static constexpr int kHMaxLengthDivisor = 48, kVMinLengthDivisor = 27, kHMin = 28;   // default length divisors
    static constexpr int kVThickDivisor = 240, kHThickDivisor = 270;   // default divisors: 1920/240 = 8 px, 1080/270 = 4 px

    explicit EditorScrollStyle(QStyle *base = nullptr) : QProxyStyle(base) {}

    void setColors(const QColor &track, const QColor &handle, const QColor &hot) { m_track = track; m_handle = handle; m_hot = hot; }
    void setHInset(int px) { m_inset = qMax(0, px); }   // the horizontal bar starts right of the gutter
    void setThicknessDivisors(int v, int h) { m_vThickDivisor = qBound(60, v, 1080); m_hThickDivisor = qBound(60, h, 1080); }
    void setLengthDivisors(int hMax, int vMin) { m_hMaxLengthDivisor = qBound(4, hMax, 192); m_vMinLengthDivisor = qBound(4, vMin, 192); }
    void setVerticalDivisors(int thick, int minLen) { m_vThickDivisor = qBound(60, thick, 1080); m_vMinLengthDivisor = qBound(4, minLen, 192); }

    int pixelMetric(PixelMetric m, const QStyleOption *opt, const QWidget *w) const override
    {
        if (m == PM_ScrollBarExtent) return thickness(w, isHorizontal(opt, w));
        if (m == PM_ScrollBarSliderMin) return 1;
        return QProxyStyle::pixelMetric(m, opt, w);
    }

    QRect subControlRect(ComplexControl cc, const QStyleOptionComplex *opt, SubControl sc, const QWidget *w) const override
    {
        const auto *o = cc == CC_ScrollBar ? qstyleoption_cast<const QStyleOptionSlider *>(opt) : nullptr;
        if (!o) return QProxyStyle::subControlRect(cc, opt, sc, w);
        const bool horiz = o->orientation == Qt::Horizontal;
        QRect groove = o->rect;
        if (horiz) groove.adjust(m_inset, 0, 0, 0);
        const int glen = qMax(1, horiz ? groove.width() : groove.height());

        const int range = o->maximum - o->minimum;
        int len = glen;                                                  // nothing to scroll: handle fills the track
        int pos = 0;
        if (range > 0) {
            if (o->pageStep > 0) len = int(qint64(glen) * o->pageStep / (qint64(range) + o->pageStep));
            int painted = qMax(1, len - kEndMargins);
            const int lim = limit(w, horiz);
            painted = horiz ? qBound(qMin(kHMin, lim), painted, lim) : qMax(painted, lim);
            len = qBound(1, painted + kEndMargins, glen);
            pos = sliderPositionFromValue(o->minimum, o->maximum, o->sliderPosition, glen - len, o->upsideDown);
        }
        const QRect slider = horiz ? QRect(groove.x() + pos, groove.y(), len, groove.height())
                                   : QRect(groove.x(), groove.y() + pos, groove.width(), len);
        switch (sc) {
        case SC_ScrollBarGroove: return groove;
        case SC_ScrollBarSlider: return slider;
        case SC_ScrollBarSubPage:
            return horiz ? QRect(groove.x(), groove.y(), pos, groove.height()) : QRect(groove.x(), groove.y(), groove.width(), pos);
        case SC_ScrollBarAddPage:
            return horiz ? QRect(slider.right() + 1, groove.y(), groove.right() - slider.right(), groove.height())
                         : QRect(groove.x(), slider.bottom() + 1, groove.width(), groove.bottom() - slider.bottom());
        default: return QRect();                                         // no arrow buttons
        }
    }

    void drawComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, QPainter *p, const QWidget *w) const override
    {
        const auto *o = cc == CC_ScrollBar ? qstyleoption_cast<const QStyleOptionSlider *>(opt) : nullptr;
        if (!o) { QProxyStyle::drawComplexControl(cc, opt, p, w); return; }
        const bool horiz = o->orientation == Qt::Horizontal;
        p->fillRect(o->rect, m_track);                    // whole bar, as the old CSS background did (also under the gutter inset)
        const QRect s = subControlRect(cc, opt, SC_ScrollBarSlider, w);
        const int pt = paintedThickness(w, horiz);
        const QRect h = horiz ? QRect(s.x() + 1, s.bottom() - pt + 1, qMax(1, s.width() - kEndMargins), pt)
                              : QRect(s.right() - pt + 1, s.y() + 1, pt, qMax(1, s.height() - kEndMargins));
        // "hot" = pointer over the handle (geometry-driven edgeHover, see MainWindow::eventFilter) or a real hover/press
        const bool hot = (w && w->property("edgeHover").toBool())
                      || ((o->activeSubControls & SC_ScrollBarSlider) && (o->state & (State_Sunken | State_MouseOver)));
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(hot ? m_hot : m_handle);
        const qreal r = (horiz ? h.height() : h.width()) / 2.0;   // pill ends: radius is half the painted thickness
        p->drawRoundedRect(QRectF(h), r, r);
        p->restore();
    }

private:
    static bool isHorizontal(const QStyleOption *opt, const QWidget *w)
    {
        if (const auto *so = qstyleoption_cast<const QStyleOptionSlider *>(opt)) return so->orientation == Qt::Horizontal;
        const auto *sb = qobject_cast<const QScrollBar *>(w);
        return sb && sb->orientation() == Qt::Horizontal;
    }
    static const QScreen *screenFor(const QWidget *w)
    {
        const QScreen *s = w ? w->screen() : nullptr;
        return s ? s : QGuiApplication::primaryScreen();
    }
    int paintedThickness(const QWidget *w, bool horiz) const
    {
        const QScreen *s = screenFor(w);
        if (!s) return horiz ? 4 : 8;   // the 1920x1080 tab, if there is no screen to ask
        const int dim = horiz ? s->geometry().height() : s->geometry().width();
        return qMax(2, qRound(qreal(dim) / (horiz ? m_hThickDivisor : m_vThickDivisor)));
    }
    int thickness(const QWidget *w, bool horiz) const { return paintedThickness(w, horiz) + kSideGap; }
    int limit(const QWidget *w, bool horiz) const
    {
        const QScreen *s = screenFor(w);
        if (!s) return 40;
        return horiz ? qMax(1, s->geometry().width() / m_hMaxLengthDivisor) : qMax(1, s->geometry().height() / m_vMinLengthDivisor);
    }
    QColor m_track = Qt::black, m_handle = Qt::gray, m_hot = Qt::lightGray;
    int m_inset = 0;
    int m_vThickDivisor = kVThickDivisor, m_hThickDivisor = kHThickDivisor;
    int m_hMaxLengthDivisor = kHMaxLengthDivisor, m_vMinLengthDivisor = kVMinLengthDivisor;
};

// Splitter handle painted like the editor's bottom scrollbar tab: same painted thickness and
// length from the horizontal divisors, centred in a slightly taller clickable strip on a
// track-coloured background. Colour is the caller's choice (the results panel uses the basic
// text colour, so it does not read as another scrollbar). Vertical splitter only: the pill
// is horizontal. No Q_OBJECT needed: only paintEvent / createHandle are overridden.
class PillSplitterHandle : public QSplitterHandle {
public:
    PillSplitterHandle(Qt::Orientation o, QSplitter *parent) : QSplitterHandle(o, parent)
    {
        setMouseTracking(true);
    }
    void setPillStyle(const QColor &track, const QColor &pill, int hThickDivisor, int hMaxLengthDivisor)
    {
        m_track = track; m_pill = pill;
        m_hThickDivisor = qBound(60, hThickDivisor, 1080);
        m_hMaxLengthDivisor = qBound(4, hMaxLengthDivisor, 192);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), m_track);
        const QScreen *s = screen() ? screen() : QGuiApplication::primaryScreen();
        const int thick = s ? qMax(2, qRound(qreal(s->geometry().height()) / m_hThickDivisor)) : 4;
        const int len = s ? qMax(1, s->geometry().width() / m_hMaxLengthDivisor) : 40;
        const int t = qMin(thick, height()), l = qMin(len, width());
        const QRect pill((width() - l) / 2, (height() - t) / 2, l, t);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(m_pill);
        p.drawRoundedRect(QRectF(pill), t / 2.0, t / 2.0);   // pill ends, as the scrollbar tab
    }

private:
    QColor m_track = Qt::black, m_pill = Qt::white;
    int m_hThickDivisor = EditorScrollStyle::kHThickDivisor;
    int m_hMaxLengthDivisor = EditorScrollStyle::kHMaxLengthDivisor;
};

class PillSplitter : public QSplitter {
public:
    explicit PillSplitter(Qt::Orientation o, QWidget *parent = nullptr) : QSplitter(o, parent) {}
    void setHandleStyle(const QColor &track, const QColor &pill, int hThickDivisor, int hMaxLengthDivisor)
    {
        m_track = track; m_pill = pill;
        m_hThickDivisor = qBound(60, hThickDivisor, 1080);
        m_hMaxLengthDivisor = qBound(4, hMaxLengthDivisor, 192);
        const QScreen *s = screen() ? screen() : QGuiApplication::primaryScreen();
        const int thick = s ? qMax(2, qRound(qreal(s->geometry().height()) / m_hThickDivisor)) : 4;
        setHandleWidth(thick + 4);   // clickable strip a little taller than the pill itself
        for (int i = 1; i < count(); ++i)
            if (auto *h = dynamic_cast<PillSplitterHandle *>(handle(i)))
                h->setPillStyle(m_track, m_pill, m_hThickDivisor, m_hMaxLengthDivisor);
    }

protected:
    QSplitterHandle *createHandle() override
    {
        auto *h = new PillSplitterHandle(orientation(), this);
        h->setPillStyle(m_track, m_pill, m_hThickDivisor, m_hMaxLengthDivisor);
        return h;
    }

private:
    QColor m_track = Qt::black, m_pill = Qt::white;
    int m_hThickDivisor = EditorScrollStyle::kHThickDivisor;
    int m_hMaxLengthDivisor = EditorScrollStyle::kHMaxLengthDivisor;
};

// The square where the vertical and horizontal bars meet. With no corner widget set, nothing
// paints it: the window background shows through against the track colour, and the unowned
// region can go stale while a splitter drag moves it. Give it a plain widget in the track
// colour; it then moves and repaints with the scroll area layout. A corner widget created
// elsewhere is left alone.
inline void applyScrollCorner(QAbstractScrollArea *area, const QColor &track)
{
    if (!area) return;
    QWidget *corner = area->cornerWidget();
    if (corner && !corner->property("gilampScrollCorner").toBool()) return;
    if (!corner) {
        corner = new QWidget(area);
        corner->setProperty("gilampScrollCorner", true);
        area->setCornerWidget(corner);
    }
    QPalette pal = corner->palette();
    pal.setColor(QPalette::Window, track);
    pal.setColor(QPalette::Base, track);
    corner->setPalette(pal);
    corner->setAutoFillBackground(true);
    corner->update();
}

// Give a dialog's vertical scrollbar the editor tab's look and settings: same style, theme colours,
// and the two vertical Preferences divisors (thickness + minimum length). The style is created once
// per dialog and lives as its child; later calls only refresh colours/divisors and repaint. The
// stylesheet must go: it would override the style's extent and handle rect (the dead outer columns).
inline void applyVerticalScrollStyle(QWidget *owner, QScrollBar *bar, const QColor &track,
                                     const QColor &handle, const QColor &hot,
                                     int thicknessDivisor, int minLengthDivisor)
{
    if (!owner || !bar) return;
    EditorScrollStyle *st = nullptr;   // no Q_OBJECT in EditorScrollStyle, so dynamic_cast, not findChild<T>()
    for (QObject *child : owner->children())
        if ((st = dynamic_cast<EditorScrollStyle *>(child))) break;
    const bool fresh = !st;
    if (fresh) st = new EditorScrollStyle(nullptr);
    st->setColors(track, handle, hot);
    st->setVerticalDivisors(thicknessDivisor, minLengthDivisor);
    if (fresh) st->setParent(owner);
    bar->setStyleSheet(QString());
    if (bar->style() != st) bar->setStyle(st);
    bar->setMouseTracking(true);
    bar->setCursor(Qt::ArrowCursor);
    bar->updateGeometry();
    bar->update();
    if (auto *area = qobject_cast<QAbstractScrollArea *>(bar->parentWidget())) {
        applyScrollCorner(area, track);
        area->updateGeometry();   // thickness may have changed: let the scroll area re-lay-out the bar
    }
}

// The editor's edge grab, vertical only, for dialog bars (see MainWindow::eventFilter for the full
// story): the stylesheet handle hit-rect misses the rightmost columns, and at a flush window edge
// the pointer can be reported just outside the surface, so presses are judged by GEOMETRY on the
// raw QWindow event instead of by which widget Qt delivered to. A left press anywhere on the bar
// (whole width, plus 2 px beyond the outer edge when the bar is flush with the dialog edge) starts
// a thumb drag we drive ourselves; hover is geometry-driven through the edgeHover property the
// style paints from. Overshoot past either end pins the thumb there and resumes when the cursor
// returns to the thumb's end, not where it stopped. One grab object per dialog, however many bars.
class VerticalScrollEdgeGrab : public QObject {
public:
    explicit VerticalScrollEdgeGrab(QWidget *dialog) : QObject(dialog), m_dialog(dialog)
    {
        dialog->installEventFilter(this);   // Show/WinIdChange: windowHandle() exists by then
    }
    void setBars(const QList<QScrollBar *> &bars)
    {
        m_bars.clear();
        for (QScrollBar *bar : bars) {
            if (!bar) continue;
            m_bars.append(bar);
            bar->setMouseTracking(true);
            bar->setCursor(Qt::ArrowCursor);
        }
        installOnWindow();
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == m_dialog) {
            if (e->type() == QEvent::Show || e->type() == QEvent::WinIdChange) installOnWindow();
            // A resize/retile under a stationary pointer may deliver no move: re-check hover after it.
            if (e->type() == QEvent::Resize || e->type() == QEvent::WindowActivate)
                QTimer::singleShot(0, this, [this] { if (m_dialog->isActiveWindow()) updateHover(QCursor::pos()); });
            return false;
        }
        if (o != m_window.data()) return false;   // pointer work: the raw window event only
        switch (e->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick: {
            const auto *me = static_cast<QMouseEvent *>(e);
            if (me->button() != Qt::LeftButton) break;
            updateHover(me->globalPosition());
            for (const QPointer<QScrollBar> &bar : m_bars) {
                if (!bar || !bar->isVisible()) continue;
                const QPoint p = inBar(bar.data(), me->globalPosition());
                if (overBar(bar.data(), p)) { startDrag(bar.data(), p.y()); return true; }
            }
            break;
        }
        case QEvent::MouseMove: {
            const auto *me = static_cast<QMouseEvent *>(e);
            updateHover(me->globalPosition());
            if (!m_dragBar) break;
            if (!(me->buttons() & Qt::LeftButton)) { endDrag(); break; }   // release missed outside
            // Event position, not QCursor::pos(): the latter is clamped/stale at the surface boundary.
            drive(m_dragBar.data(), inBar(m_dragBar.data(), me->globalPosition()).y());
            return true;
        }
        case QEvent::MouseButtonRelease: {
            if (!m_dragBar) break;
            endDrag();
            updateHover(static_cast<QMouseEvent *>(e)->globalPosition());
            return true;
        }
        case QEvent::Enter:
            updateHover(static_cast<QEnterEvent *>(e)->globalPosition());
            break;
        case QEvent::Leave:
        case QEvent::WindowDeactivate:
            for (const QPointer<QScrollBar> &bar : m_bars) setEdgeHover(bar.data(), false);
            break;
        default: break;
        }
        return false;
    }

private:
    void installOnWindow()
    {
        QWindow *w = m_dialog ? m_dialog->windowHandle() : nullptr;
        if (!w || w == m_window) return;
        if (m_window) m_window->removeEventFilter(this);
        m_window = w;
        m_window->installEventFilter(this);
    }
    static void setEdgeHover(QScrollBar *bar, bool on)
    {
        if (!bar || bar->property("edgeHover").toBool() == on) return;
        bar->setProperty("edgeHover", on);   // read by EditorScrollStyle when painting
        bar->update();
    }
    static void geom(QScrollBar *bar, QRect &handle, QRect &groove)
    {
        QStyleOptionSlider opt;
        opt.initFrom(bar);
        opt.orientation = Qt::Vertical;
        opt.minimum = bar->minimum();
        opt.maximum = bar->maximum();
        opt.sliderPosition = bar->sliderPosition();
        opt.sliderValue = bar->value();
        opt.singleStep = bar->singleStep();
        opt.pageStep = bar->pageStep();
        opt.upsideDown = bar->invertedAppearance();
        opt.rect = bar->rect();
        handle = bar->style()->subControlRect(QStyle::CC_ScrollBar, &opt, QStyle::SC_ScrollBarSlider, bar);
        groove = bar->style()->subControlRect(QStyle::CC_ScrollBar, &opt, QStyle::SC_ScrollBarGroove, bar);
        if (groove.isEmpty()) groove = bar->rect();
    }
    static QPoint inBar(QScrollBar *bar, const QPointF &gp)   // global -> bar-local
    {
        const QPoint org = bar->mapToGlobal(QPoint(0, 0));
        return QPoint(int(gp.x() - org.x()), int(gp.y() - org.y()));
    }
    bool overBar(QScrollBar *bar, const QPoint &p) const
    {
        // 2 px beyond the outer edge only when that edge is the dialog's edge (pointer reported just
        // outside the surface there); an internal bar (places list, next to the splitter) gets none,
        // so it cannot steal the splitter's clicks.
        const int rightInDialog = bar->mapTo(m_dialog, QPoint(bar->width(), 0)).x();
        const int beyond = (m_dialog->width() - rightInDialog <= 2) ? 2 : 0;
        return p.x() >= 0 && p.x() < bar->width() + beyond && p.y() >= 0 && p.y() < bar->height();
    }
    void updateHover(const QPointF &gp)
    {
        for (const QPointer<QScrollBar> &bar : m_bars) {
            if (!bar) continue;
            bool hover = bar == m_dragBar;
            if (!hover && bar->isVisible()) {
                const QPoint p = inBar(bar.data(), gp);
                if (overBar(bar.data(), p)) {
                    QRect h, g; geom(bar.data(), h, g);
                    hover = p.y() >= h.top() && p.y() < h.top() + h.height();
                }
            }
            setEdgeHover(bar.data(), hover);
        }
    }
    void startDrag(QScrollBar *bar, int pos)
    {
        QRect h, g; geom(bar, h, g);
        const bool onHandle = pos >= h.top() && pos < h.top() + h.height();
        m_dragOffset = onHandle ? pos - h.top() : h.height() / 2;   // on the thumb: no jump; elsewhere: centre it
        m_dragBar = bar;
        setEdgeHover(bar, true);
        bar->setSliderDown(true);
        drive(bar, pos);
    }
    void drive(QScrollBar *bar, int pos)
    {
        QRect h, g; geom(bar, h, g);
        const int span = qMax(1, g.height() - h.height());
        const int v = pos - m_dragOffset - g.top();
        const int clamped = pos < g.top() ? 0
                          : pos > g.bottom() ? span
                          : qBound(0, v, span);
        m_dragOffset += v - clamped;   // pin past the thumb's end; resume when the cursor returns to it
        bar->setValue(QStyle::sliderValueFromPosition(bar->minimum(), bar->maximum(),
                                                      clamped, span, bar->invertedAppearance()));
    }
    void endDrag()
    {
        if (m_dragBar) m_dragBar->setSliderDown(false);
        m_dragBar = nullptr;
    }
    QWidget *m_dialog;
    QPointer<QWindow> m_window;
    QList<QPointer<QScrollBar>> m_bars;
    QPointer<QScrollBar> m_dragBar;
    int m_dragOffset = 0;   // mouse y minus handle top at press
};

// One VerticalScrollEdgeGrab per dialog, created on first use, bars refreshed on later calls.
inline void installVerticalScrollEdgeGrab(QWidget *owner, const QList<QScrollBar *> &bars)
{
    if (!owner) return;
    VerticalScrollEdgeGrab *grab = nullptr;
    for (QObject *child : owner->children())
        if ((grab = dynamic_cast<VerticalScrollEdgeGrab *>(child))) break;
    if (!grab) grab = new VerticalScrollEdgeGrab(owner);
    grab->setBars(bars);
}

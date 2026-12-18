#pragma once
// Flat, themed scrollbars for the two editor bars (vertical + horizontal), drawn by a style instead of a
// stylesheet. Same look as the old scrollbarCss() rules (slim track, rounded handle, no arrows), but the handle LENGTH
// is under our control, which Qt Style Sheets cannot do (they ignore max-width on a handle):
//   horizontal bar: handle is never longer than  screen width  / 48 px   (a short text range => the tab is small and
//                   has to travel the whole track, i.e. slow horizontal scrolling). The old 28 px minimum stays
//                   (very long lines), but never above that maximum.
//   vertical bar:   handle is never shorter than screen height / 27 px   (huge files => still a grabbable tab)
// Limits are read from the bar's current screen on every call, so moving the window to another monitor just works.
// Lengths below are the PAINTED handle; the slider rect is 2 px longer (1 px margin at each end), as with the old CSS.
#include <QColor>
#include <QGuiApplication>
#include <QPainter>
#include <QProxyStyle>
#include <QScreen>
#include <QScrollBar>
#include <QStyleOptionSlider>
#include <QWidget>

class EditorScrollStyle : public QProxyStyle {
public:
    static constexpr int kVWidth = 10, kHHeight = 6, kEndMargins = 2;
    static constexpr int kHDivisor = 48, kVDivisor = 27, kHMin = 28;

    explicit EditorScrollStyle(QStyle *base = nullptr) : QProxyStyle(base) {}

    void setColors(const QColor &track, const QColor &handle, const QColor &hot) { m_track = track; m_handle = handle; m_hot = hot; }
    void setHInset(int px) { m_inset = qMax(0, px); }   // the horizontal bar starts right of the gutter

    int pixelMetric(PixelMetric m, const QStyleOption *opt, const QWidget *w) const override
    {
        if (m == PM_ScrollBarExtent) return isHorizontal(opt, w) ? kHHeight : kVWidth;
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
        const QRect h = horiz ? s.adjusted(1, 2, -1, 0) : s.adjusted(2, 1, 0, -1);    // margins of the old CSS handle
        // "hot" = pointer over the handle (geometry-driven edgeHover, see MainWindow::eventFilter) or a real hover/press
        const bool hot = (w && w->property("edgeHover").toBool())
                      || ((o->activeSubControls & SC_ScrollBarSlider) && (o->state & (State_Sunken | State_MouseOver)));
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(hot ? m_hot : m_handle);
        const qreal r = horiz ? 2 : 4;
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
    static int limit(const QWidget *w, bool horiz)
    {
        const QScreen *s = w ? w->screen() : nullptr;
        if (!s) s = QGuiApplication::primaryScreen();
        if (!s) return horiz ? 40 : 40;
        return horiz ? qMax(1, s->geometry().width() / kHDivisor) : qMax(1, s->geometry().height() / kVDivisor);
    }
    QColor m_track = Qt::black, m_handle = Qt::gray, m_hot = Qt::lightGray;
    int m_inset = 0;
};

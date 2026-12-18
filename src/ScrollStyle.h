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
    static constexpr int kEndMargins = 2, kSideGap = 2;
    static constexpr int kHMaxLengthDivisor = 48, kVMinLengthDivisor = 27, kHMin = 28;   // default length divisors
    static constexpr int kVThickDivisor = 240, kHThickDivisor = 270;   // default divisors: 1920/240 = 8 px, 1080/270 = 4 px

    explicit EditorScrollStyle(QStyle *base = nullptr) : QProxyStyle(base) {}

    void setColors(const QColor &track, const QColor &handle, const QColor &hot) { m_track = track; m_handle = handle; m_hot = hot; }
    void setHInset(int px) { m_inset = qMax(0, px); }   // the horizontal bar starts right of the gutter
    void setThicknessDivisors(int v, int h) { m_vThickDivisor = qBound(60, v, 1080); m_hThickDivisor = qBound(60, h, 1080); }
    void setLengthDivisors(int hMax, int vMin) { m_hMaxLengthDivisor = qBound(4, hMax, 192); m_vMinLengthDivisor = qBound(4, vMin, 192); }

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

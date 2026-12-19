#pragma once
// Flat, minimalist look for the standard widgets (combo boxes, spin boxes, push buttons, list headers),
// drawn by a style on top of Fusion instead of a stylesheet, like EditorScrollStyle. Colours come from the
// application palette, so every theme works without any extra plumbing.
//   * combo box / spin box / line edit: one filled rounded field, NO outline (a thin accent ring on focus)
//   * arrows: small thin chevrons, never a filled triangle, never a grey button around them
//   * spin box: the two chevrons sit stacked at the right edge of the field; they brighten on hover
//   * push button: filled rounded pill-ish rectangle, no outline; lighter on hover, accent ring on focus
//   * list header (file picker): no bevel, no separators, thin chevron as the sort indicator
// Install once, before any widget exists:  QApplication::setStyle(new ModernStyle);
#include <QApplication>
#include <QComboBox>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QProxyStyle>
#include <QStyleOption>
#include <QStyleOptionComboBox>
#include <QStyleOptionHeader>
#include <QStyleOptionSpinBox>

class ModernStyle : public QProxyStyle {
public:
    ModernStyle() : QProxyStyle(QStringLiteral("Fusion")) {}

    static constexpr qreal kRadius = 5.0;

    int pixelMetric(PixelMetric m, const QStyleOption *opt, const QWidget *w) const override
    {
        switch (m) {
        case PM_ButtonMargin: return 8;
        case PM_DefaultFrameWidth: return 1;
        default: return QProxyStyle::pixelMetric(m, opt, w);
        }
    }

    QSize sizeFromContents(ContentsType t, const QStyleOption *opt, const QSize &sz, const QWidget *w) const override
    {
        QSize s = QProxyStyle::sizeFromContents(t, opt, sz, w);
        if (t == CT_PushButton) s += QSize(12, 4);   // roomier flat buttons
        return s;
    }

    void drawPrimitive(PrimitiveElement pe, const QStyleOption *opt, QPainter *p, const QWidget *w) const override
    {
        switch (pe) {
        case PE_IndicatorHeaderArrow: {                // sort arrow in list headers: thin chevron
            const auto *ho = qstyleoption_cast<const QStyleOptionHeader *>(opt);
            if (!ho || ho->sortIndicator == QStyleOptionHeader::None) return;
            const bool up = ho->sortIndicator == QStyleOptionHeader::SortUp;
            chevron(p, opt->rect, up ? Up : Down, opt->palette.color(QPalette::PlaceholderText), 1.3);
            return;
        }
        case PE_IndicatorArrowDown:
        case PE_IndicatorArrowUp:
            chevron(p, opt->rect, pe == PE_IndicatorArrowUp ? Up : Down, fg(opt, QPalette::Text), 1.3);
            return;
        case PE_PanelButtonCommand: {
            p->save();
            p->setRenderHint(QPainter::Antialiasing);
            const QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5);
            const bool down = opt->state & (State_Sunken | State_On), hot = opt->state & State_MouseOver;
            QColor c = fieldColor(opt->palette);
            if (down) c = mix(c, opt->palette.color(QPalette::Highlight), 0.35);
            else if (hot) c = mix(c, opt->palette.color(QPalette::Text), 0.07);
            if (!(opt->state & State_Enabled)) c.setAlphaF(0.5);
            p->setPen(Qt::NoPen); p->setBrush(c);
            p->drawRoundedRect(r, kRadius, kRadius);
            if (opt->state & State_HasFocus) ring(p, r, opt->palette);
            p->restore();
            return;
        }
        case PE_FrameLineEdit: return;                 // the panel draws field and focus ring
        case PE_PanelLineEdit: {
            if (isInsideSpinOrCombo(w)) return;
            p->save(); p->setRenderHint(QPainter::Antialiasing);
            p->setPen(Qt::NoPen); p->setBrush(fieldColor(opt->palette));
            const QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5);
            p->drawRoundedRect(r, kRadius, kRadius);
            if (opt->state & State_HasFocus) ring(p, r, opt->palette);
            p->restore();
            return;
        }
        default: break;
        }
        QProxyStyle::drawPrimitive(pe, opt, p, w);
    }

    void drawControl(ControlElement ce, const QStyleOption *opt, QPainter *p, const QWidget *w) const override
    {
        if (ce == CE_PushButtonBevel) { drawPrimitive(PE_PanelButtonCommand, opt, p, w); return; }   // no extra Fusion bevel
        if (ce == CE_HeaderSection) {                  // flat header: just a faint line under it
            p->save();
            p->fillRect(opt->rect, opt->palette.color(QPalette::Window));
            p->setPen(mix(opt->palette.color(QPalette::Window), opt->palette.color(QPalette::Text), 0.12));
            p->drawLine(opt->rect.bottomLeft(), opt->rect.bottomRight());
            p->restore();
            return;
        }
        QProxyStyle::drawControl(ce, opt, p, w);
    }

    void drawComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, QPainter *p, const QWidget *w) const override
    {
        if (cc == CC_ComboBox) {
            if (const auto *co = qstyleoption_cast<const QStyleOptionComboBox *>(opt)) {
                p->save(); p->setRenderHint(QPainter::Antialiasing);
                const QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5);
                QColor c = fieldColor(opt->palette);
                if (opt->state & State_MouseOver) c = mix(c, opt->palette.color(QPalette::Text), 0.06);
                p->setPen(Qt::NoPen); p->setBrush(c);
                p->drawRoundedRect(r, kRadius, kRadius);
                if (opt->state & (State_HasFocus | State_On)) ring(p, r, opt->palette);
                const QRect ar = subControlRect(CC_ComboBox, co, SC_ComboBoxArrow, w);
                chevron(p, QRect(ar.center().x() - 5, ar.center().y() - 3, 10, 6), Down,
                        (opt->state & State_MouseOver) ? opt->palette.color(QPalette::Text)
                                                       : opt->palette.color(QPalette::PlaceholderText), 1.4);
                p->restore();
                return;
            }
        }
        if (cc == CC_SpinBox) {
            if (const auto *so = qstyleoption_cast<const QStyleOptionSpinBox *>(opt)) {
                p->save(); p->setRenderHint(QPainter::Antialiasing);
                const QRectF r = QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5);
                p->setPen(Qt::NoPen); p->setBrush(fieldColor(opt->palette));
                p->drawRoundedRect(r, kRadius, kRadius);
                if (opt->state & State_HasFocus) ring(p, r, opt->palette);
                if (so->buttonSymbols != QAbstractSpinBox::NoButtons) {
                    const struct { SubControl sc; Direction d; QAbstractSpinBox::StepEnabled flag; } b[] = {
                        { SC_SpinBoxUp, Up, QAbstractSpinBox::StepUpEnabled },
                        { SC_SpinBoxDown, Down, QAbstractSpinBox::StepDownEnabled } };
                    for (const auto &x : b) {
                        const QRect br = subControlRect(CC_SpinBox, so, x.sc, w);
                        const bool on = (so->stepEnabled & x.flag) && (opt->state & State_Enabled);
                        const bool hot = on && (so->activeSubControls & x.sc) && (opt->state & State_MouseOver);
                        const bool dn = hot && (opt->state & State_Sunken);
                        QColor col = opt->palette.color(QPalette::PlaceholderText);
                        if (hot) col = opt->palette.color(QPalette::Text);
                        if (dn) col = opt->palette.color(QPalette::Highlight);
                        if (!on) col.setAlphaF(0.35);
                        chevron(p, QRect(br.center().x() - 4, br.center().y() - 2, 8, 5), x.d, col, 1.3);
                    }
                }
                p->restore();
                return;
            }
        }
        QProxyStyle::drawComplexControl(cc, opt, p, w);
    }

    QRect subControlRect(ComplexControl cc, const QStyleOptionComplex *opt, SubControl sc, const QWidget *w) const override
    {
        if (cc == CC_SpinBox) {
            const QRect r = opt->rect;
            const int bw = 20, half = r.height() / 2;                     // slim two-chevron column at the right
            switch (sc) {
            case SC_SpinBoxUp:   return QRect(r.right() - bw + 1, r.top(), bw, half);
            case SC_SpinBoxDown: return QRect(r.right() - bw + 1, r.top() + half, bw, r.height() - half);
            case SC_SpinBoxEditField: return QRect(r.left() + 6, r.top() + 1, r.width() - bw - 8, r.height() - 2);
            case SC_SpinBoxFrame: return r;
            default: break;
            }
        }
        if (cc == CC_ComboBox) {
            const QRect r = opt->rect;
            switch (sc) {
            case SC_ComboBoxArrow: return QRect(r.right() - 24 + 1, r.top(), 24, r.height());
            case SC_ComboBoxEditField: return QRect(r.left() + 6, r.top() + 1, r.width() - 32, r.height() - 2);
            case SC_ComboBoxFrame: return r;
            default: break;
            }
        }
        return QProxyStyle::subControlRect(cc, opt, sc, w);
    }

private:
    enum Direction { Up, Down };

    static QColor mix(const QColor &a, const QColor &b, qreal k)
    {
        return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * k, a.greenF() + (b.greenF() - a.greenF()) * k,
                                a.blueF() + (b.blueF() - a.blueF()) * k);
    }
    // field fill: the window colour with a whisper of the text colour mixed in: a soft inset in dark and light themes alike
    static QColor fieldColor(const QPalette &pal) { return mix(pal.color(QPalette::Window), pal.color(QPalette::Text), 0.075); }
    static QColor fg(const QStyleOption *o, QPalette::ColorRole r) { return o->palette.color(r); }
    static void ring(QPainter *p, const QRectF &r, const QPalette &pal)
    {
        QColor c = pal.color(QPalette::Highlight); c.setAlphaF(0.75);
        p->setPen(QPen(c, 1.0)); p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(r, kRadius, kRadius);
    }
    static bool isInsideSpinOrCombo(const QWidget *w)
    {
        const QWidget *pw = w ? w->parentWidget() : nullptr;
        return pw && (qobject_cast<const QAbstractSpinBox *>(pw) || qobject_cast<const QComboBox *>(pw));
    }
    // A thin open chevron (V or inverted V) centred in r, round caps.
    static void chevron(QPainter *p, const QRect &r, Direction d, const QColor &c, qreal width)
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QPointF m = QRectF(r).center();
        const qreal hw = qMin<qreal>(r.width() / 2.0, 4.5), hh = hw * 0.55;
        const qreal s = d == Down ? 1 : -1;
        QPainterPath path;
        path.moveTo(m.x() - hw, m.y() - s * hh);
        path.lineTo(m.x(), m.y() + s * hh);
        path.lineTo(m.x() + hw, m.y() - s * hh);
        QPen pen(c, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p->setPen(pen); p->setBrush(Qt::NoBrush);
        p->drawPath(path);
        p->restore();
    }
};

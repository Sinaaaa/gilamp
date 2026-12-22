#include "PreferencesDialog.h"
#include "ScrollStyle.h"
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCoreApplication>
#include <QLayout>
#include <QScreen>
#include <QTimer>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QWheelEvent>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QVBoxLayout>
namespace {
// Theme drop-down: never shows more than kThemeRows rows at once, in any widget style. Qt's own
// setMaxVisibleItems() is ignored by popup-style combos (Fusion), which would open a 34-row
// list, so after Qt opens the popup this trims it and re-anchors it under the box. The rest is
// reached with the up/down arrows at the list ends, the wheel, or the keyboard.
constexpr int kThemeRows = 12;

// Qt's internal up/down arrow strips of a popup-style combo list (direct children of the popup).
QList<QWidget *> arrowStrips(QWidget *pop)
{
    QList<QWidget *> out;
    for (QWidget *w : pop->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
        if (QLatin1String(w->metaObject()->className()) == QLatin1String("QComboBoxPrivateScroller")) out.append(w);
    return out;
}

class ThemeComboBox : public QComboBox {
public:
    using QComboBox::QComboBox;

    // The popup list gets the same scroll tab as the dialog's own vertical bar: EditorScrollStyle
    // look, the two vertical Preferences divisors (thickness, min length) and the WLR edge-click
    // fix (VerticalScrollEdgeGrab). Called from PreferencesDialog::setScrollStyle, i.e. on open and
    // on every Apply/OK, so the divisors always match what the dialog bar uses.
    void setPopupScrollStyle(const QColor &handle, const QColor &hot, int thickDivisor, int minLenDivisor)
    {
        m_handle = handle; m_hot = hot; m_thick = thickDivisor; m_minLen = minLenDivisor;
        m_styled = true;
    }

    void showPopup() override
    {
        QComboBox::showPopup();
        applyPopupScroll();
        if (count() <= kThemeRows) return;
        QAbstractItemView *v = view();
        QWidget *pop = v->window();                       // the popup container
        const int rowH = v->sizeHintForRow(0);
        if (rowH <= 0) return;
        // Fusion-style popups reserve a strip for up/down scroll arrows; leave room for both so a
        // full kThemeRows rows are always visible. Frame = whatever is neither list nor arrows.
        // applyPopupScroll() makes the strips keep their space while hidden, so count a strip
        // whenever it is visible OR retained (activate() first so the measurement is current).
        if (pop->layout()) pop->layout()->activate();
        int arrowH = 0, reservedH = 0;
        for (QWidget *w : arrowStrips(pop)) {
            arrowH = qMax(arrowH, w->sizeHint().height());
            if (w->isVisible() || w->sizePolicy().retainSizeWhenHidden()) reservedH += w->sizeHint().height();
        }
        const int frame = pop->height() - v->viewport()->height() - reservedH;
        const int h = kThemeRows * rowH + frame + 2 * arrowH;
        if (pop->height() <= h) return;                   // already short enough (list-style combos)
        const QRect avail = (screen() ? screen() : QGuiApplication::primaryScreen())->availableGeometry();
        QPoint tl = mapToGlobal(QPoint(0, height()));     // just below the box ...
        if (tl.y() + h > avail.bottom()) tl = mapToGlobal(QPoint(0, 0)) - QPoint(0, h);   // ... or above it
        tl.setY(qBound(avail.top(), tl.y(), qMax(avail.top(), avail.bottom() - h)));
        pop->setGeometry(QRect(tl, QSize(pop->width(), h)));
        v->scrollTo(model()->index(currentIndex(), modelColumn()), QAbstractItemView::PositionAtCenter);
    }

private:
    void applyPopupScroll()
    {
        if (!m_styled) return;
        QAbstractItemView *v = view();
        QWidget *pop = v->window();                       // popup container = its own top-level window
        QScrollBar *bar = v->verticalScrollBar();
        // Popup-style combos (Fusion) hide the bar and use arrow strips; show the tab as well.
        v->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        v->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        // The track must equal what is painted behind the rows, or it shows as a stripe. List-style
        // combos paint rows with Base. Popup-style ones (Fusion) fill each row in Qt's
        // QComboMenuDelegate with option.palette.resolve(QApplication::palette("QMenu")).window(),
        // which is NOT Base, so use that same expression.
        QStyleOptionComboBox opt; initStyleOption(&opt);
        const bool panelStyle = style()->styleHint(QStyle::SH_ComboBox_Popup, &opt, this);
        const QColor track = panelStyle ? v->palette().resolve(QApplication::palette("QMenu")).color(QPalette::Window)
                                        : v->palette().color(QPalette::Base);
        applyVerticalScrollStyle(pop, bar, track, m_handle, m_hot, m_thick, m_minLen);
        // New divisors change the bar's width. StyleChange is the event that makes QAbstractScrollArea
        // re-lay-out its bar (LayoutRequest does not), but only once the popup is fully shown, so defer it.
        QTimer::singleShot(0, v, [v] { QEvent relayout(QEvent::StyleChange); QCoreApplication::sendEvent(v, &relayout); });
        installVerticalScrollEdgeGrab(pop, { bar });      // WLR: press the outermost pixel columns too
        // The arrow strips show/hide as the list scrolls. Left alone, every toggle resizes the list and
        // moves the bar by the strip's height, so a tab dragged to either end flips between two values
        // on every pixel of mouse movement ("kicks" you one item away from the first/last row). Hidden
        // strips keep their space instead, so the bar never moves.
        for (QWidget *w : arrowStrips(pop)) {
            QSizePolicy sp = w->sizePolicy();
            sp.setRetainSizeWhenHidden(true);
            w->setSizePolicy(sp);
        }
    }
    QColor m_handle, m_hot;
    int m_thick = EditorScrollStyle::kVThickDivisor, m_minLen = EditorScrollStyle::kVMinLengthDivisor;
    bool m_styled = false;
};
} // namespace

PreferencesDialog::PreferencesDialog(const Config &cfg, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Preferences"));
    m_font = new QFontComboBox(this); m_font->setCurrentFont(QFont(cfg.fontFamily));
    m_size = new QSpinBox(this); m_size->setRange(4, 96); m_size->setValue(cfg.fontSize);
    m_gutterFont = new QFontComboBox(this); m_gutterFont->setCurrentFont(QFont(cfg.gutterFontFamily));
    m_gutterSize = new QSpinBox(this); m_gutterSize->setRange(4, 96); m_gutterSize->setValue(cfg.gutterFontSize);
    m_menuFont = new QFontComboBox(this); m_menuFont->setCurrentFont(QFont(cfg.menuFontFamily));
    m_menuSize = new QSpinBox(this); m_menuSize->setRange(4, 96); m_menuSize->setValue(cfg.menuFontSize);
    m_menuMarginH = new QSpinBox(this); m_menuMarginH->setRange(0, 40); m_menuMarginH->setSuffix(tr(" px")); m_menuMarginH->setValue(cfg.menuMarginH);
    m_menuMarginV = new QSpinBox(this); m_menuMarginV->setRange(0, 40); m_menuMarginV->setSuffix(tr(" px")); m_menuMarginV->setValue(cfg.menuMarginV);
    m_searchFont = new QFontComboBox(this); m_searchFont->setCurrentFont(QFont(cfg.searchFontFamily));
    m_searchSize = new QSpinBox(this); m_searchSize->setRange(4, 96); m_searchSize->setValue(cfg.searchFontSize);
    m_searchHeight = new QSpinBox(this); m_searchHeight->setRange(5, 80); m_searchHeight->setSuffix(tr(" %"));
    m_searchHeight->setValue(cfg.searchHeightPct);
    m_hotSwap = new QCheckBox(tr("Code colours: swap green to orange, purple to pink"), this);
    m_hotSwap->setChecked(cfg.hotSwap);
    m_rbSpeed = new QSpinBox(this); m_rbSpeed->setRange(1, 500); m_rbSpeed->setSuffix(tr(" lines/s"));
    m_rbSpeed->setValue(cfg.rubberSpeed);
    m_rbGear2 = new QDoubleSpinBox(this); m_rbGear2->setRange(1.0, 20.0); m_rbGear2->setSingleStep(0.5);
    m_rbGear2->setDecimals(1); m_rbGear2->setSuffix(tr("x")); m_rbGear2->setValue(cfg.rubberGear2);
    m_rbGear2->setToolTip(tr("Applied after the view has been auto-scrolling for 3 seconds. Default 2x"));
    m_rbGear3 = new QDoubleSpinBox(this); m_rbGear3->setRange(1.0, 20.0); m_rbGear3->setSingleStep(0.5);
    m_rbGear3->setDecimals(1); m_rbGear3->setSuffix(tr("x")); m_rbGear3->setValue(cfg.rubberGear3);
    m_rbGear3->setToolTip(tr("Applied 5 seconds after gear 2 (8 seconds of auto-scrolling). Default 5x"));
    m_rbHorizontalSpeed = new QSpinBox(this); m_rbHorizontalSpeed->setRange(1, 2000); m_rbHorizontalSpeed->setSingleStep(5);
    m_rbHorizontalSpeed->setSuffix(tr(" px/s")); m_rbHorizontalSpeed->setValue(cfg.rubberHorizontalSpeed);
    m_rbHorizontalSpeed->setToolTip(tr("Pixels per second while drag-selecting beyond the left or right edge. No gears. Default 50"));
    m_rbFps = new QSpinBox(this); m_rbFps->setRange(24, 240); m_rbFps->setSuffix(tr(" fps"));
    m_rbFps->setValue(cfg.rubberFps);
    m_rbFps->setToolTip(tr("How often the view is redrawn while rubberband scrolling. Higher is smoother and costs more CPU. Default 120"));
    m_vThickDivisor = new QSpinBox(this); m_vThickDivisor->setRange(60, 1080); m_vThickDivisor->setSingleStep(5);
    m_vThickDivisor->setValue(cfg.vScrollThicknessDivisor);
    m_vThickDivisor->setToolTip(tr("Vertical tab thickness is round(screen width / divisor). Lower is thicker. Default 240"));
    m_hThickDivisor = new QSpinBox(this); m_hThickDivisor->setRange(60, 1080); m_hThickDivisor->setSingleStep(5);
    m_hThickDivisor->setValue(cfg.hScrollThicknessDivisor);
    m_hThickDivisor->setToolTip(tr("Horizontal tab thickness is round(screen height / divisor). Lower is thicker. Default 270"));
    m_hMaxLengthDivisor = new QSpinBox(this); m_hMaxLengthDivisor->setRange(4, 192);
    m_hMaxLengthDivisor->setValue(cfg.hScrollMaxLengthDivisor);
    m_hMaxLengthDivisor->setToolTip(tr("Bottom tab painted length is never more than screen width / divisor. Lower allows a longer tab. Default 48"));
    m_vMinLengthDivisor = new QSpinBox(this); m_vMinLengthDivisor->setRange(4, 192);
    m_vMinLengthDivisor->setValue(cfg.vScrollMinLengthDivisor);
    m_vMinLengthDivisor->setToolTip(tr("Right tab painted length is never less than screen height / divisor. Lower forces a longer tab. Default 27"));
    m_theme = new ThemeComboBox(this);
    m_theme->addItems(Theme::names());
    m_theme->setMaxVisibleItems(kThemeRows);   // list-style combos; popup-style ones are trimmed in ThemeComboBox
    m_theme->setCurrentText(cfg.theme);
    auto *textForm = new QFormLayout; textForm->addRow(tr("Font:"), m_font); textForm->addRow(tr("Size:"), m_size);
    auto *gutterForm = new QFormLayout; gutterForm->addRow(tr("Font:"), m_gutterFont);
    gutterForm->addRow(tr("Size:"), m_gutterSize);
    auto *menuForm = new QFormLayout; menuForm->addRow(tr("Font:"), m_menuFont); menuForm->addRow(tr("Size:"), m_menuSize);
    menuForm->addRow(tr("Horizontal margin:"), m_menuMarginH); menuForm->addRow(tr("Vertical margin:"), m_menuMarginV);
    auto *searchForm = new QFormLayout; searchForm->addRow(tr("Font:"), m_searchFont); searchForm->addRow(tr("Size:"), m_searchSize);
    searchForm->addRow(tr("Height after search:"), m_searchHeight);
    auto *scrollForm = new QFormLayout;
    scrollForm->addRow(tr("Rubberband scrolling speed:"), m_rbSpeed);
    scrollForm->addRow(tr("Rubberband scrolling gear 2:"), m_rbGear2);
    scrollForm->addRow(tr("Rubberband scrolling gear 3:"), m_rbGear3);
    scrollForm->addRow(tr("Horizontal Rubberband Scroll Speed:"), m_rbHorizontalSpeed);
    scrollForm->addRow(tr("Rubberband frame rate:"), m_rbFps);
    scrollForm->addRow(tr("Vertical tab thickness divisor:"), m_vThickDivisor);
    scrollForm->addRow(tr("Horizontal tab thickness divisor:"), m_hThickDivisor);
    scrollForm->addRow(tr("Horizontal tab max length divisor:"), m_hMaxLengthDivisor);
    scrollForm->addRow(tr("Vertical tab min length divisor:"), m_vMinLengthDivisor);
    auto *themeForm = new QFormLayout;
    // No separate Theme category heading: the row label itself takes
    // the heading colour (via m_headings / setHeadingColor), so
    // "Theme:" is not said twice.
    auto *themeLabel = new QLabel(tr("Theme:"));
    themeLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_headings.append(themeLabel);
    themeForm->addRow(themeLabel, m_theme);
    // Hand-made buttons: setting standard buttons pulls the style's green-arrow / red-cross icons.
    auto *buttons = new QDialogButtonBox(this);
    buttons->addButton(tr("OK"), QDialogButtonBox::AcceptRole);
    auto *applyButton = buttons->addButton(tr("Apply"), QDialogButtonBox::ApplyRole);
    buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    connect(applyButton, &QPushButton::clicked, this, [this] { emit applyRequested(); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *content = new QWidget;
    auto *lay = new QVBoxLayout(content);
    const auto addHeading = [this, lay](const QString &text) {
        auto *heading = new QLabel(text);
        m_headings.append(heading);
        lay->addWidget(heading);
    };
    lay->addLayout(themeForm); lay->addWidget(m_hotSwap);
    addHeading(tr("Text (opened file):")); lay->addLayout(textForm);
    addHeading(tr("Gutter (line numbers, fold boxes):")); lay->addLayout(gutterForm);
    addHeading(tr("Menu (top bar):")); lay->addLayout(menuForm);
    addHeading(tr("Search bar (results):")); lay->addLayout(searchForm);
    addHeading(tr("Scrolling:")); lay->addLayout(scrollForm);
    // All the settings live in a scroll area capped to roughly the old dialog height, so more
    // sections can be added without growing the window; OK/Cancel stay pinned underneath.
    auto *scroll = new QScrollArea(this);
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMaximumHeight(440);                   // <- the height cap (pixels)
    m_contentWidth = content->sizeHint().width();
    setMinimumWidth(m_contentWidth + style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 12);
    auto *outer = new QVBoxLayout(this);
    outer->addWidget(scroll, 1);
    outer->addWidget(buttons);

    // Values change only via keyboard, the little arrows or the popup list: never by the wheel.
    // The one exception is the theme list while its popup is open (see eventFilter).
    for (auto *w : findChildren<QAbstractSpinBox *>()) w->installEventFilter(this);
    for (auto *w : findChildren<QComboBox *>()) w->installEventFilter(this);
}

bool PreferencesDialog::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Wheel && (qobject_cast<QAbstractSpinBox *>(o) || qobject_cast<QComboBox *>(o))) {
        // Closed spin/combo boxes never react to the wheel. An OPEN theme list is not affected:
        // Qt delivers its wheel events to the popup, not to this box, so it scrolls normally.
        e->ignore();      // not for this widget: it propagates up so the scroll area scrolls instead
        return true;
    }
    return QDialog::eventFilter(o, e);
}
void PreferencesDialog::apply(Config &cfg) const
{
    cfg.fontFamily = m_font->currentFont().family(); cfg.fontSize = m_size->value();
    cfg.gutterFontFamily = m_gutterFont->currentFont().family(); cfg.gutterFontSize = m_gutterSize->value();
    cfg.menuFontFamily = m_menuFont->currentFont().family(); cfg.menuFontSize = m_menuSize->value();
    cfg.menuMarginH = m_menuMarginH->value(); cfg.menuMarginV = m_menuMarginV->value();
    cfg.searchFontFamily = m_searchFont->currentFont().family(); cfg.searchFontSize = m_searchSize->value();
    cfg.searchHeightPct = m_searchHeight->value();
    cfg.theme = m_theme->currentText(); cfg.hotSwap = m_hotSwap->isChecked();
    cfg.rubberSpeed = m_rbSpeed->value(); cfg.rubberGear2 = m_rbGear2->value(); cfg.rubberGear3 = m_rbGear3->value(); cfg.rubberHorizontalSpeed = m_rbHorizontalSpeed->value(); cfg.rubberFps = m_rbFps->value();
    cfg.vScrollThicknessDivisor = m_vThickDivisor->value(); cfg.hScrollThicknessDivisor = m_hThickDivisor->value();
    cfg.hScrollMaxLengthDivisor = m_hMaxLengthDivisor->value(); cfg.vScrollMinLengthDivisor = m_vMinLengthDivisor->value();
}

void PreferencesDialog::setHeadingColor(const QColor &color)
{
    for (QLabel *heading : m_headings) {
        QPalette pal = heading->palette();
        pal.setColor(QPalette::WindowText, color);
        pal.setColor(QPalette::Text, color);
        heading->setPalette(pal);
    }
}

void PreferencesDialog::setScrollStyle(const QColor &track, const QColor &handle, const QColor &hot,
                                       int vThicknessDivisor, int vMinLengthDivisor)
{
    auto *s = findChild<QScrollArea *>();
    if (!s) return;
    QScrollBar *bar = s->verticalScrollBar();   // horizontal bar is always off
    applyVerticalScrollStyle(this, bar, track, handle, hot, vThicknessDivisor, vMinLengthDivisor);
    installVerticalScrollEdgeGrab(this, { bar });
    // The theme list's popup scroll tab follows the same colours and vertical divisors.
    if (auto *tc = dynamic_cast<ThemeComboBox *>(m_theme)) tc->setPopupScrollStyle(handle, hot, vThicknessDivisor, vMinLengthDivisor);
    // Reserve the bar's real thickness, not the default style extent used at construction.
    setMinimumWidth(m_contentWidth + bar->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, bar) + 12);
}

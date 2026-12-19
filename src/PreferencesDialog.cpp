#include "PreferencesDialog.h"
#include "ScrollStyle.h"
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QScreen>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QWheelEvent>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QVBoxLayout>
namespace {
// Theme drop-down: never shows more than kThemeRows rows at once, in any widget style. Qt's own
// setMaxVisibleItems() is ignored by popup-style combos (Fusion), which would open a 34-row
// list, so after Qt opens the popup this trims it and re-anchors it under the box. The rest is
// reached with the up/down arrows at the list ends, the wheel, or the keyboard.
constexpr int kThemeRows = 12;

class ThemeComboBox : public QComboBox {
public:
    using QComboBox::QComboBox;
    void showPopup() override
    {
        QComboBox::showPopup();
        if (count() <= kThemeRows) return;
        QAbstractItemView *v = view();
        QWidget *pop = v->window();                       // the popup container
        const int rowH = v->sizeHintForRow(0);
        if (rowH <= 0) return;
        // Fusion-style popups reserve a strip for up/down scroll arrows; leave room for both so a
        // full kThemeRows rows are always visible. Frame = whatever is not list and not arrows.
        int arrowH = 0, shownArrowH = 0;
        for (QWidget *w : pop->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
            if (QLatin1String(w->metaObject()->className()) != QLatin1String("QComboBoxPrivateScroller")) continue;
            arrowH = qMax(arrowH, w->sizeHint().height());
            if (w->isVisible()) shownArrowH += w->height();
        }
        const int frame = pop->height() - v->viewport()->height() - shownArrowH;
        const int h = kThemeRows * rowH + frame + 2 * arrowH;
        if (pop->height() <= h) return;                   // already short enough (list-style combos)
        const QRect avail = (screen() ? screen() : QGuiApplication::primaryScreen())->availableGeometry();
        QPoint tl = mapToGlobal(QPoint(0, height()));     // just below the box ...
        if (tl.y() + h > avail.bottom()) tl = mapToGlobal(QPoint(0, 0)) - QPoint(0, h);   // ... or above it
        tl.setY(qBound(avail.top(), tl.y(), qMax(avail.top(), avail.bottom() - h)));
        pop->setGeometry(QRect(tl, QSize(pop->width(), h)));
        v->scrollTo(model()->index(currentIndex(), modelColumn()), QAbstractItemView::PositionAtCenter);
    }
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
    m_rbMult = new QDoubleSpinBox(this); m_rbMult->setRange(1.0, 20.0); m_rbMult->setSingleStep(0.5);
    m_rbMult->setDecimals(1); m_rbMult->setSuffix(tr("x")); m_rbMult->setValue(cfg.rubberMultiplier);
    m_rbMult->setToolTip(tr("Applied after the view has been auto-scrolling for 3 seconds"));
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
    scrollForm->addRow(tr("Rubberband S. speed multiplier:"), m_rbMult);
    scrollForm->addRow(tr("Vertical tab thickness divisor:"), m_vThickDivisor);
    scrollForm->addRow(tr("Horizontal tab thickness divisor:"), m_hThickDivisor);
    scrollForm->addRow(tr("Horizontal tab max length divisor:"), m_hMaxLengthDivisor);
    scrollForm->addRow(tr("Vertical tab min length divisor:"), m_vMinLengthDivisor);
    auto *themeForm = new QFormLayout; themeForm->addRow(tr("Theme:"), m_theme);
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
    lay->addWidget(new QLabel(tr("Theme:"))); lay->addLayout(themeForm); lay->addWidget(m_hotSwap);
    lay->addWidget(new QLabel(tr("Text (opened file):"))); lay->addLayout(textForm);
    lay->addWidget(new QLabel(tr("Gutter (line numbers, fold boxes):"))); lay->addLayout(gutterForm);
    lay->addWidget(new QLabel(tr("Menu (top bar):"))); lay->addLayout(menuForm);
    lay->addWidget(new QLabel(tr("Search bar (results):"))); lay->addLayout(searchForm);
    lay->addWidget(new QLabel(tr("Scrolling:"))); lay->addLayout(scrollForm);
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
    cfg.rubberSpeed = m_rbSpeed->value(); cfg.rubberMultiplier = m_rbMult->value();
    cfg.vScrollThicknessDivisor = m_vThickDivisor->value(); cfg.hScrollThicknessDivisor = m_hThickDivisor->value();
    cfg.hScrollMaxLengthDivisor = m_hMaxLengthDivisor->value(); cfg.vScrollMinLengthDivisor = m_vMinLengthDivisor->value();
}

void PreferencesDialog::setScrollStyle(const QColor &track, const QColor &handle, const QColor &hot,
                                       int vThicknessDivisor, int vMinLengthDivisor)
{
    auto *s = findChild<QScrollArea *>();
    if (!s) return;
    QScrollBar *bar = s->verticalScrollBar();   // horizontal bar is always off
    applyVerticalScrollStyle(this, bar, track, handle, hot, vThicknessDivisor, vMinLengthDivisor);
    installVerticalScrollEdgeGrab(this, { bar });
    // Reserve the bar's real thickness, not the default style extent used at construction.
    setMinimumWidth(m_contentWidth + bar->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, bar) + 12);
}

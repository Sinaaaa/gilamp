#include "PreferencesDialog.h"
#include <QAbstractSpinBox>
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
PreferencesDialog::PreferencesDialog(const Config &cfg, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Preferences"));
    m_font = new QFontComboBox(this); m_font->setCurrentFont(QFont(cfg.fontFamily));
    m_size = new QSpinBox(this); m_size->setRange(4, 96); m_size->setValue(cfg.fontSize);
    m_gutterFont = new QFontComboBox(this); m_gutterFont->setCurrentFont(QFont(cfg.gutterFontFamily));
    m_gutterSize = new QSpinBox(this); m_gutterSize->setRange(4, 96); m_gutterSize->setValue(cfg.gutterFontSize);
    m_gutterDefaultWidth = new QSpinBox(this); m_gutterDefaultWidth->setRange(-1, 416);
    m_gutterDefaultWidth->setSpecialValueText(tr("Automatic")); m_gutterDefaultWidth->setSuffix(tr(" px"));
    m_gutterDefaultWidth->setValue(cfg.gutterDefaultWidth);
    m_menuFont = new QFontComboBox(this); m_menuFont->setCurrentFont(QFont(cfg.menuFontFamily));
    m_menuSize = new QSpinBox(this); m_menuSize->setRange(4, 96); m_menuSize->setValue(cfg.menuFontSize);
    m_menuMarginH = new QSpinBox(this); m_menuMarginH->setRange(0, 40); m_menuMarginH->setSuffix(tr(" px")); m_menuMarginH->setValue(cfg.menuMarginH);
    m_menuMarginV = new QSpinBox(this); m_menuMarginV->setRange(0, 40); m_menuMarginV->setSuffix(tr(" px")); m_menuMarginV->setValue(cfg.menuMarginV);
    m_searchFont = new QFontComboBox(this); m_searchFont->setCurrentFont(QFont(cfg.searchFontFamily));
    m_searchSize = new QSpinBox(this); m_searchSize->setRange(4, 96); m_searchSize->setValue(cfg.searchFontSize);
    m_searchHeight = new QSpinBox(this); m_searchHeight->setRange(5, 80); m_searchHeight->setSuffix(tr(" %"));
    m_searchHeight->setValue(cfg.searchHeightPct);
    m_replaceHeight = new QSpinBox(this); m_replaceHeight->setRange(5, 80); m_replaceHeight->setSuffix(tr(" %"));
    m_replaceHeight->setValue(cfg.replaceHeightPct);
    m_hotSwap = new QCheckBox(tr("Code colours: swap green to orange, purple to pink"), this);
    m_hotSwap->setChecked(cfg.hotSwap);
    m_rbSpeed = new QSpinBox(this); m_rbSpeed->setRange(1, 500); m_rbSpeed->setSuffix(tr(" lines/s"));
    m_rbSpeed->setValue(cfg.rubberSpeed);
    m_rbMult = new QDoubleSpinBox(this); m_rbMult->setRange(1.0, 20.0); m_rbMult->setSingleStep(0.5);
    m_rbMult->setDecimals(1); m_rbMult->setSuffix(tr("x")); m_rbMult->setValue(cfg.rubberMultiplier);
    m_rbMult->setToolTip(tr("Applied after the view has been auto-scrolling for 3 seconds"));
    m_theme = new ThemeComboBox(this);
    m_theme->addItems(Theme::names());   // builtins until first open; see ThemeComboBox
    m_theme->setCurrentText(cfg.theme);
    auto *textForm = new QFormLayout; textForm->addRow(tr("Font:"), m_font); textForm->addRow(tr("Size:"), m_size);
    auto *gutterForm = new QFormLayout; gutterForm->addRow(tr("Font:"), m_gutterFont);
    gutterForm->addRow(tr("Size:"), m_gutterSize); gutterForm->addRow(tr("Default width:"), m_gutterDefaultWidth);
    auto *menuForm = new QFormLayout; menuForm->addRow(tr("Font:"), m_menuFont); menuForm->addRow(tr("Size:"), m_menuSize);
    menuForm->addRow(tr("Horizontal margin:"), m_menuMarginH); menuForm->addRow(tr("Vertical margin:"), m_menuMarginV);
    auto *searchForm = new QFormLayout; searchForm->addRow(tr("Font:"), m_searchFont); searchForm->addRow(tr("Size:"), m_searchSize);
    searchForm->addRow(tr("Height after search:"), m_searchHeight);
    searchForm->addRow(tr("Height after replace:"), m_replaceHeight);
    auto *scrollForm = new QFormLayout;
    scrollForm->addRow(tr("Rubberband scrolling speed:"), m_rbSpeed);
    scrollForm->addRow(tr("Rubberband S. speed multiplier:"), m_rbMult);
    auto *themeForm = new QFormLayout; themeForm->addRow(tr("Theme:"), m_theme);
    // Hand-made buttons: setting standard buttons pulls the style's green-arrow / red-cross icons.
    auto *buttons = new QDialogButtonBox(this);
    buttons->addButton(tr("OK"), QDialogButtonBox::AcceptRole);
    buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *content = new QWidget;
    auto *lay = new QVBoxLayout(content);
    lay->addWidget(new QLabel(tr("Theme:"))); lay->addLayout(themeForm); lay->addWidget(m_hotSwap);
    lay->addWidget(new QLabel(tr("Text (opened file):"))); lay->addLayout(textForm);
    lay->addWidget(new QLabel(tr("Gutter (line numbers, fold boxes):"))); lay->addLayout(gutterForm);
    lay->addWidget(new QLabel(tr("Menu (top bar):"))); lay->addLayout(menuForm);
    lay->addWidget(new QLabel(tr("Search bar (results):"))); lay->addLayout(searchForm);
    lay->addWidget(new QLabel(tr("Scrolling (drag-select beyond the edge):"))); lay->addLayout(scrollForm);
    // All the settings live in a scroll area capped to roughly the old dialog height, so more
    // sections can be added without growing the window; OK/Cancel stay pinned underneath.
    auto *scroll = new QScrollArea(this);
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMaximumHeight(440);                   // <- the height cap (pixels)
    setMinimumWidth(content->sizeHint().width() + style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 12);
    auto *outer = new QVBoxLayout(this);
    outer->addWidget(scroll, 1);
    outer->addWidget(buttons);

    // Values change only via keyboard, the little arrows or the popup list: never by the wheel.
    for (auto *w : findChildren<QAbstractSpinBox *>()) w->installEventFilter(this);
    for (auto *w : findChildren<QComboBox *>()) w->installEventFilter(this);
}

bool PreferencesDialog::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::Wheel && (qobject_cast<QAbstractSpinBox *>(o) || qobject_cast<QComboBox *>(o))) {
        e->ignore();      // not for this widget: it propagates up so the scroll area scrolls instead
        return true;
    }
    return QDialog::eventFilter(o, e);
}
void PreferencesDialog::apply(Config &cfg) const
{
    cfg.fontFamily = m_font->currentFont().family(); cfg.fontSize = m_size->value();
    cfg.gutterFontFamily = m_gutterFont->currentFont().family(); cfg.gutterFontSize = m_gutterSize->value();
    cfg.gutterDefaultWidth = m_gutterDefaultWidth->value();
    cfg.menuFontFamily = m_menuFont->currentFont().family(); cfg.menuFontSize = m_menuSize->value();
    cfg.menuMarginH = m_menuMarginH->value(); cfg.menuMarginV = m_menuMarginV->value();
    cfg.searchFontFamily = m_searchFont->currentFont().family(); cfg.searchFontSize = m_searchSize->value();
    cfg.searchHeightPct = m_searchHeight->value(); cfg.replaceHeightPct = m_replaceHeight->value();
    cfg.theme = m_theme->currentText(); cfg.hotSwap = m_hotSwap->isChecked();
    cfg.rubberSpeed = m_rbSpeed->value(); cfg.rubberMultiplier = m_rbMult->value();
}

void PreferencesDialog::setScrollStyle(const QString &css)
{
    if (auto *s = findChild<QScrollArea *>()) s->verticalScrollBar()->setStyleSheet(css);   // horizontal bar is always off
}

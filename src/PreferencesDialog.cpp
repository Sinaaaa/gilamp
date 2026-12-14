#include "PreferencesDialog.h"
#include <QDialogButtonBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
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
    m_searchFont = new QFontComboBox(this); m_searchFont->setCurrentFont(QFont(cfg.searchFontFamily));
    m_searchSize = new QSpinBox(this); m_searchSize->setRange(4, 96); m_searchSize->setValue(cfg.searchFontSize);
    m_theme = new ThemeComboBox(this);
    m_theme->addItems(Theme::names());   // builtins until first open; see ThemeComboBox
    m_theme->setCurrentText(cfg.theme);
    auto *textForm = new QFormLayout; textForm->addRow(tr("Font:"), m_font); textForm->addRow(tr("Size:"), m_size);
    auto *gutterForm = new QFormLayout; gutterForm->addRow(tr("Font:"), m_gutterFont);
    gutterForm->addRow(tr("Size:"), m_gutterSize); gutterForm->addRow(tr("Default width:"), m_gutterDefaultWidth);
    auto *menuForm = new QFormLayout; menuForm->addRow(tr("Font:"), m_menuFont); menuForm->addRow(tr("Size:"), m_menuSize);
    auto *searchForm = new QFormLayout; searchForm->addRow(tr("Font:"), m_searchFont); searchForm->addRow(tr("Size:"), m_searchSize);
    auto *themeForm = new QFormLayout; themeForm->addRow(tr("Theme:"), m_theme);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *lay = new QVBoxLayout(this);
    lay->addWidget(new QLabel(tr("Theme:"))); lay->addLayout(themeForm);
    lay->addWidget(new QLabel(tr("Text (opened file):"))); lay->addLayout(textForm);
    lay->addWidget(new QLabel(tr("Gutter (line numbers, fold boxes):"))); lay->addLayout(gutterForm);
    lay->addWidget(new QLabel(tr("Menu (top bar):"))); lay->addLayout(menuForm);
    lay->addWidget(new QLabel(tr("Search bar (results):"))); lay->addLayout(searchForm);
    lay->addWidget(buttons);
}
void PreferencesDialog::apply(Config &cfg) const
{
    cfg.fontFamily = m_font->currentFont().family(); cfg.fontSize = m_size->value();
    cfg.gutterFontFamily = m_gutterFont->currentFont().family(); cfg.gutterFontSize = m_gutterSize->value();
    cfg.gutterDefaultWidth = m_gutterDefaultWidth->value();
    cfg.menuFontFamily = m_menuFont->currentFont().family(); cfg.menuFontSize = m_menuSize->value();
    cfg.searchFontFamily = m_searchFont->currentFont().family(); cfg.searchFontSize = m_searchSize->value();
    cfg.theme = m_theme->currentText();
}

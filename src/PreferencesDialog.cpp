#include "PreferencesDialog.h"
#include <QDialogButtonBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QVBoxLayout>

PreferencesDialog::PreferencesDialog(const Config &cfg, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Preferences"));

    m_font = new QFontComboBox(this);
    m_font->setCurrentFont(QFont(cfg.fontFamily));
    m_size = new QSpinBox(this);
    m_size->setRange(4, 96);
    m_size->setValue(cfg.fontSize);

    auto *form = new QFormLayout;
    form->addRow(tr("Font:"), m_font);
    form->addRow(tr("Size:"), m_size);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *lay = new QVBoxLayout(this);
    lay->addLayout(form);
    lay->addWidget(buttons);
}

void PreferencesDialog::apply(Config &cfg) const
{
    cfg.fontFamily = m_font->currentFont().family();
    cfg.fontSize   = m_size->value();
}

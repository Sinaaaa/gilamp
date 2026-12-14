#pragma once
#include <QDialog>
#include "Config.h"
class QFontComboBox;
class QSpinBox;
class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(const Config &cfg, QWidget *parent = nullptr);
    void apply(Config &cfg) const;
private:
    QFontComboBox *m_font; QSpinBox *m_size;
    QFontComboBox *m_gutterFont; QSpinBox *m_gutterSize; QSpinBox *m_gutterDefaultWidth;
    QFontComboBox *m_menuFont; QSpinBox *m_menuSize;
};

#pragma once
#include <QDialog>
#include "Config.h"

class QFontComboBox;
class QSpinBox;

class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(const Config &cfg, QWidget *parent = nullptr);
    void apply(Config &cfg) const;   // copy dialog values into cfg
private:
    QFontComboBox *m_font;        // text font (opened file)
    QSpinBox      *m_size;
    QFontComboBox *m_gutterFont;  // gutter font (line numbers + fold boxes)
    QSpinBox      *m_gutterSize;
};

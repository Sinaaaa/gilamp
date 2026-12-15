#pragma once
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include "Config.h"
#include "Theme.h"
class QFontComboBox;
class QSpinBox;
class QDoubleSpinBox;
// Theme combo that generates the sample themes the FIRST time it is opened:
// Theme::ensureSamples() only creates themes/ if it does not exist yet,
// so the folder appears on demand, never at startup, and never overwrites
// a user's edited themes.
class ThemeComboBox : public QComboBox {
    Q_OBJECT
public:
    using QComboBox::QComboBox;
protected:
    void showPopup() override
    {
        if (Theme::ensureSamples()) { /* folder just created: pick up the new files */ }
        const QString cur = currentText();
        clear();
        addItems(Theme::names());
        setCurrentText(cur);
        QComboBox::showPopup();
    }
};
class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(const Config &cfg, QWidget *parent = nullptr);
    void apply(Config &cfg) const;
protected:
    bool eventFilter(QObject *o, QEvent *e) override;   // swallows the mouse wheel on spin/combo boxes
private:
    QFontComboBox *m_font; QSpinBox *m_size;
    QFontComboBox *m_gutterFont; QSpinBox *m_gutterSize; QSpinBox *m_gutterDefaultWidth;
    QFontComboBox *m_menuFont; QSpinBox *m_menuSize;
    QFontComboBox *m_searchFont; QSpinBox *m_searchSize;
    QSpinBox *m_searchHeight; QSpinBox *m_replaceHeight;
    ThemeComboBox *m_theme;
    QCheckBox *m_hotSwap;
    QSpinBox *m_rbSpeed; QDoubleSpinBox *m_rbMult;
};

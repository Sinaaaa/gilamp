#pragma once
#include <QCheckBox>
#include <QColor>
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
    // Vertical bar: editor style, theme colours, vertical thickness/min-length divisors.
    void setScrollStyle(const QColor &track, const QColor &handle, const QColor &hot,
                        int vThicknessDivisor, int vMinLengthDivisor);
signals:
    void applyRequested();   // Apply button: same work as OK, dialog stays open
protected:
    bool eventFilter(QObject *o, QEvent *e) override;   // swallows the mouse wheel on spin/combo boxes
private:
    QFontComboBox *m_font; QSpinBox *m_size;
    QFontComboBox *m_gutterFont; QSpinBox *m_gutterSize;
    QFontComboBox *m_menuFont; QSpinBox *m_menuSize; QSpinBox *m_menuMarginH; QSpinBox *m_menuMarginV;
    QFontComboBox *m_searchFont; QSpinBox *m_searchSize;
    QSpinBox *m_searchHeight;
    ThemeComboBox *m_theme;
    QCheckBox *m_hotSwap;
    QSpinBox *m_rbSpeed; QDoubleSpinBox *m_rbMult;
    int m_contentWidth = 0;   // settings content width, for the minimum-width calculation
    QSpinBox *m_vThickDivisor; QSpinBox *m_hThickDivisor;
    QSpinBox *m_hMaxLengthDivisor; QSpinBox *m_vMinLengthDivisor;
};

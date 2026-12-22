#pragma once
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QList>
#include "Config.h"
#include "Theme.h"
class QFontComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QLabel;
class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(const Config &cfg, QWidget *parent = nullptr);
    void apply(Config &cfg) const;
    // Vertical bar: editor style, theme colours, vertical thickness/min-length divisors.
    void setScrollStyle(const QColor &track, const QColor &handle, const QColor &hot,
                        int vThicknessDivisor, int vMinLengthDivisor);
    // Section heading labels in the theme accent colour.
    void setHeadingColor(const QColor &color);
signals:
    void applyRequested();   // Apply button: same work as OK, dialog stays open
protected:
    bool eventFilter(QObject *o, QEvent *e) override;   // swallows the wheel on spin/combo boxes, except the open theme list
private:
    QFontComboBox *m_font; QSpinBox *m_size;
    QFontComboBox *m_gutterFont; QSpinBox *m_gutterSize;
    QFontComboBox *m_menuFont; QSpinBox *m_menuSize; QSpinBox *m_menuMarginH; QSpinBox *m_menuMarginV;
    QFontComboBox *m_searchFont; QSpinBox *m_searchSize;
    QSpinBox *m_searchHeight;
    QComboBox *m_theme;
    QCheckBox *m_hotSwap;
    QSpinBox *m_rbSpeed; QDoubleSpinBox *m_rbGear2; QDoubleSpinBox *m_rbGear3; QSpinBox *m_rbHorizontalSpeed; QSpinBox *m_rbFps;
    QList<QLabel *> m_headings;   // section headings, for setHeadingColor
    int m_contentWidth = 0;   // settings content width, for the minimum-width calculation
    QSpinBox *m_vThickDivisor; QSpinBox *m_hThickDivisor;
    QSpinBox *m_hMaxLengthDivisor; QSpinBox *m_vMinLengthDivisor;
};

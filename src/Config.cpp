#include "Config.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
QString Config::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/Gilamp/gilamp.conf");
}
void Config::load()
{
    const QString p = path();
    if (!QFile::exists(p)) { QDir().mkpath(QFileInfo(p).absolutePath()); save(); return; }
    QSettings s(p, QSettings::IniFormat);
    fontFamily = s.value(QStringLiteral("Font/family"), fontFamily).toString();
    fontSize   = qBound(4, s.value(QStringLiteral("Font/size"), fontSize).toInt(), 96);
    gutterFontFamily = s.value(QStringLiteral("Gutter/fontFamily"), gutterFontFamily).toString();
    gutterFontSize   = qBound(4, s.value(QStringLiteral("Gutter/fontSize"), gutterFontSize).toInt(), 96);
    menuFontFamily = s.value(QStringLiteral("Menu/fontFamily"), menuFontFamily).toString();
    theme = s.value(QStringLiteral("Theme/theme"), theme).toString();
    rubberSpeed = qBound(1, s.value(QStringLiteral("Scroll/rubberbandSpeed"), rubberSpeed).toInt(), 500);
    rubberGear2 = qBound(1.0, s.value(QStringLiteral("Scroll/rubberbandGear2"),
                                      s.value(QStringLiteral("Scroll/rubberbandMultiplier"), rubberGear2)).toDouble(), 20.0);
    rubberGear3 = qBound(1.0, s.value(QStringLiteral("Scroll/rubberbandGear3"), rubberGear3).toDouble(), 20.0);
    rubberHorizontalSpeed = qBound(1, s.value(QStringLiteral("Scroll/rubberbandHorizontalSpeed"), rubberHorizontalSpeed).toInt(), 2000);
    rubberFps = qBound(24, s.value(QStringLiteral("Scroll/rubberbandFrameRate"), rubberFps).toInt(), 240);
    vScrollThicknessDivisor = qBound(60, s.value(QStringLiteral("Scroll/verticalHandleThicknessDivisor"), vScrollThicknessDivisor).toInt(), 1080);
    hScrollThicknessDivisor = qBound(60, s.value(QStringLiteral("Scroll/horizontalHandleThicknessDivisor"), hScrollThicknessDivisor).toInt(), 1080);
    hScrollMaxLengthDivisor = qBound(4, s.value(QStringLiteral("Scroll/horizontalHandleMaxLengthDivisor"), hScrollMaxLengthDivisor).toInt(), 192);
    vScrollMinLengthDivisor = qBound(4, s.value(QStringLiteral("Scroll/verticalHandleMinLengthDivisor"), vScrollMinLengthDivisor).toInt(), 192);
    hotSwap = s.value(QStringLiteral("Theme/hotSwap"), hotSwap).toBool();
    menuFontSize = qBound(4, s.value(QStringLiteral("Menu/fontSize"), menuFontSize).toInt(), 96);
    menuMarginH = qBound(0, s.value(QStringLiteral("Menu/marginH"), menuMarginH).toInt(), 40);
    menuMarginV = qBound(0, s.value(QStringLiteral("Menu/marginV"), menuMarginV).toInt(), 40);
    searchFontFamily = s.value(QStringLiteral("SearchBar/fontFamily"), searchFontFamily).toString();
    searchFontSize   = qBound(4, s.value(QStringLiteral("SearchBar/fontSize"), searchFontSize).toInt(), 96);
    searchHeightPct  = qBound(5, s.value(QStringLiteral("SearchBar/searchHeightPercent"), searchHeightPct).toInt(), 80);
}
void Config::save() const
{
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QSettings s(path(), QSettings::IniFormat);
    s.setValue(QStringLiteral("Font/family"), fontFamily);
    s.setValue(QStringLiteral("Font/size"), fontSize);
    s.setValue(QStringLiteral("Gutter/fontFamily"), gutterFontFamily);
    s.setValue(QStringLiteral("Gutter/fontSize"), gutterFontSize);
    s.setValue(QStringLiteral("Menu/fontFamily"), menuFontFamily);
    s.setValue(QStringLiteral("Menu/fontSize"), menuFontSize);
    s.setValue(QStringLiteral("Menu/marginH"), menuMarginH);
    s.setValue(QStringLiteral("Menu/marginV"), menuMarginV);
    s.setValue(QStringLiteral("SearchBar/fontFamily"), searchFontFamily);
    s.setValue(QStringLiteral("SearchBar/fontSize"), searchFontSize);
    s.setValue(QStringLiteral("SearchBar/searchHeightPercent"), searchHeightPct);
    s.setValue(QStringLiteral("Theme/theme"), theme);
    s.setValue(QStringLiteral("Scroll/rubberbandSpeed"), rubberSpeed);
    s.setValue(QStringLiteral("Scroll/rubberbandGear2"), rubberGear2);
    s.setValue(QStringLiteral("Scroll/rubberbandGear3"), rubberGear3);
    s.remove(QStringLiteral("Scroll/rubberbandMultiplier"));   // migrated to rubberbandGear2
    s.setValue(QStringLiteral("Scroll/rubberbandHorizontalSpeed"), rubberHorizontalSpeed);
    s.setValue(QStringLiteral("Scroll/rubberbandFrameRate"), rubberFps);
    s.setValue(QStringLiteral("Scroll/verticalHandleThicknessDivisor"), vScrollThicknessDivisor);
    s.setValue(QStringLiteral("Scroll/horizontalHandleThicknessDivisor"), hScrollThicknessDivisor);
    s.setValue(QStringLiteral("Scroll/horizontalHandleMaxLengthDivisor"), hScrollMaxLengthDivisor);
    s.setValue(QStringLiteral("Scroll/verticalHandleMinLengthDivisor"), vScrollMinLengthDivisor);
    s.setValue(QStringLiteral("Theme/hotSwap"), hotSwap);
    s.sync();
}

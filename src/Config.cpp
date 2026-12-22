#include "Config.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <sys/stat.h>
#include <unistd.h>

namespace {

// QSettings writes INI files by replacing them, so a root run writing into a
// normal user's config folder would leave gilamp.conf (and a newly created
// Gilamp folder) root-owned. Later normal runs then cannot save preferences,
// and QSettings only reports that through status(). Remember what was there
// before the write so root can hand ownership back afterwards, like document
// saves do. If the file is already root-owned from before this fix, the
// nearest non-root ancestor (usually ~/.config or the home folder) says who
// it should belong to, so a root run also repairs it.
struct BeforeWrite {
    bool fileExists = false;
    bool dirExists = false;
    bool parentExists = false;
    struct stat file {};
    struct stat dir {};
    struct stat parent {};
};

bool statPath(const QString &path, struct stat &st)
{
    return ::stat(QFile::encodeName(path).constData(), &st) == 0;
}

BeforeWrite beforeWrite(const QString &file)
{
    const QString dir = QFileInfo(file).absolutePath();
    const QString parent = QFileInfo(dir).absolutePath();
    BeforeWrite before;
    before.fileExists = statPath(file, before.file);
    before.dirExists = statPath(dir, before.dir);
    before.parentExists = statPath(parent, before.parent);
    return before;
}

struct Owner {
    bool valid = false;
    uid_t uid = 0;
    gid_t gid = 0;
};

Owner nonRootOwner(bool exists, const struct stat &st)
{
    return { exists && st.st_uid != 0, st.st_uid, st.st_gid };
}

Owner ancestorOwner(QString dir)
{
    while (!dir.isEmpty()) {
        struct stat st {};
        if (statPath(dir, st) && st.st_uid != 0)
            return { true, st.st_uid, st.st_gid };
        const QString parent = QFileInfo(dir).absolutePath();
        if (parent == dir)
            break;
        dir = parent;
    }
    return {};
}

Owner firstOwner(Owner a, Owner b, Owner c)
{
    if (a.valid) return a;
    if (b.valid) return b;
    return c;
}

bool chownPath(const QString &path, Owner owner)
{
    return !owner.valid
        || ::chown(QFile::encodeName(path).constData(), owner.uid, owner.gid) == 0;
}

bool restoreOwnership(const QString &file, const BeforeWrite &before)
{
    if (::geteuid() != 0)
        return true;
    const QString dir = QFileInfo(file).absolutePath();
    const QString parent = QFileInfo(dir).absolutePath();
    const Owner ancestor = ancestorOwner(parent);
    const Owner fileOwner = firstOwner(nonRootOwner(before.fileExists, before.file),
                                       nonRootOwner(before.dirExists, before.dir), ancestor);
    const Owner dirOwner = firstOwner(nonRootOwner(before.dirExists, before.dir),
                                      nonRootOwner(before.fileExists, before.file), ancestor);
    bool ok = true;
    // chown before chmod: chown can clear setuid/setgid bits.
    if (!before.parentExists)
        ok = chownPath(parent, dirOwner) && ok;
    ok = chownPath(dir, dirOwner) && ok;
    if (before.dirExists)
        ok = (::chmod(QFile::encodeName(dir).constData(), before.dir.st_mode & 07777) == 0) && ok;
    ok = chownPath(file, fileOwner) && ok;
    if (before.fileExists)
        ok = (::chmod(QFile::encodeName(file).constData(), before.file.st_mode & 07777) == 0) && ok;
    return ok;
}

bool syncSettings(QSettings &settings, const QString &file, const BeforeWrite &before)
{
    settings.sync();
    const bool ok = settings.status() == QSettings::NoError;
    return restoreOwnership(file, before) && ok;
}

} // namespace
QString Config::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/Gilamp/gilamp.conf");
}
void Config::load()
{
    const QString p = path();
    if (!QFile::exists(p)) { save(); return; }   // save() creates the folder too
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
bool Config::save() const
{
    const QString p = path();
    const BeforeWrite before = beforeWrite(p);
    if (!QDir().mkpath(QFileInfo(p).absolutePath()))
        return false;
    QSettings s(p, QSettings::IniFormat);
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
    return syncSettings(s, p, before);
}
QString Config::italicCacheFamily(const QString &key)
{
    const QString p = path();
    if (!QFile::exists(p))
        return QString();
    QSettings s(p, QSettings::IniFormat);
    if (s.value(QStringLiteral("Cache/italicKey")).toString() != key)
        return QString();
    return s.value(QStringLiteral("Cache/italicFamily")).toString();
}
void Config::saveItalicCache(const QString &key, const QString &family)
{
    const QString p = path();
    const BeforeWrite before = beforeWrite(p);
    if (!QDir().mkpath(QFileInfo(p).absolutePath()))
        return;
    QSettings s(p, QSettings::IniFormat);
    s.setValue(QStringLiteral("Cache/italicKey"), key);
    s.setValue(QStringLiteral("Cache/italicFamily"), family);
    syncSettings(s, p, before);   // cache only: failure just means rescanning next launch
}

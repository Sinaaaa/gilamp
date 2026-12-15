#include "FileHistory.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>

namespace {

QStringList g_mem;   // used only when no tmpfs location is usable

// Create (if needed) and verify a private directory: ours, a real directory (not a symlink),
// mode 0700. /dev/shm is world-writable, so another user could pre-create the name.
bool ensureDir(const QString &dir)
{
    const QByteArray d = QFile::encodeName(dir);
    if (::mkdir(d.constData(), 0700) != 0 && errno != EEXIST) return false;
    struct stat st;
    if (::lstat(d.constData(), &st) != 0) return false;
    if (!S_ISDIR(st.st_mode) || st.st_uid != ::geteuid()) return false;
    if ((st.st_mode & 077) != 0 && ::chmod(d.constData(), 0700) != 0) return false;
    return true;
}

QString storeDir()
{
    static const QString dir = []() -> QString {
        if (QFileInfo(QStringLiteral("/dev/shm")).isDir()) {
            const QString d = QStringLiteral("/dev/shm/gilamp-%1").arg(::geteuid());
            if (ensureDir(d)) return d;
        }
        const QString rt = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        if (!rt.isEmpty()) {
            const QString d = rt + QStringLiteral("/gilamp");
            if (ensureDir(d)) return d;
        }
        return QString();
    }();
    return dir;
}

QStringList readList()
{
    const QString dir = storeDir();
    if (dir.isEmpty()) return g_mem;
    QFile f(dir + QStringLiteral("/files"));
    if (!f.open(QIODevice::ReadOnly)) return QStringList();
    QStringList out;
    for (const QByteArray &line : f.readAll().split('\n')) {
        const QString p = QString::fromUtf8(line);
        if (!p.isEmpty() && !out.contains(p)) out << p;
        if (out.size() >= FileHistory::kMax) break;
    }
    return out;
}

void writeList(const QStringList &list)
{
    const QString dir = storeDir();
    if (dir.isEmpty()) { g_mem = list; return; }
    QSaveFile f(dir + QStringLiteral("/files"));            // atomic replace: readers never see half a file
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(list.join(QLatin1Char('\n')).toUtf8());
    f.commit();
}

// Read-modify-write under a lock so two GiLamp processes cannot lose each other's update.
template <typename Fn> void modify(Fn fn)
{
    QScopedPointer<QLockFile> lock;
    if (!storeDir().isEmpty()) {
        lock.reset(new QLockFile(storeDir() + QStringLiteral("/files.lock")));
        lock->setStaleLockTime(5000);
        lock->tryLock(500);                                  // best effort: still proceed if it times out
    }
    QStringList l = readList();
    fn(l);
    while (l.size() > FileHistory::kMax) l.removeLast();
    writeList(l);
}

QString normalized(const QString &p) { return QDir::cleanPath(QFileInfo(p).absoluteFilePath()); }

} // namespace

QStringList FileHistory::load() { return readList(); }

void FileHistory::add(const QString &path)
{
    const QString p = normalized(path);
    if (p.isEmpty() || p.contains(QLatin1Char('\n'))) return;   // one path per line
    modify([&](QStringList &l){ l.removeAll(p); l.prepend(p); });
}

void FileHistory::remove(const QString &path)
{
    const QString p = normalized(path);
    modify([&](QStringList &l){ l.removeAll(p); l.removeAll(path); });
}

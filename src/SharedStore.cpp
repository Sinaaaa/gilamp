#include "SharedStore.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLockFile>
#include <QSaveFile>
#include <QScopedPointer>
#include <QStandardPaths>
#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>

namespace {

QHash<QString, QByteArray> g_mem;   // used only when no tmpfs location is usable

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

} // namespace

QByteArray SharedStore::read(const QString &name)
{
    const QString dir = storeDir();
    if (dir.isEmpty()) return g_mem.value(name);
    QFile f(dir + QLatin1Char('/') + name);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void SharedStore::update(const QString &name, const std::function<QByteArray(const QByteArray &)> &fn)
{
    const QString dir = storeDir();
    if (dir.isEmpty()) { g_mem[name] = fn(g_mem.value(name)); return; }

    QLockFile lock(dir + QStringLiteral("/store.lock"));
    lock.setStaleLockTime(5000);
    lock.tryLock(2000);                                   // best effort: still proceed if it times out

    QFile in(dir + QLatin1Char('/') + name);
    const QByteArray cur = in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
    in.close();
    const QByteArray next = fn(cur);

    QSaveFile out(dir + QLatin1Char('/') + name);         // atomic replace: readers never see half a file
    if (!out.open(QIODevice::WriteOnly)) return;
    out.write(next);
    out.commit();
}

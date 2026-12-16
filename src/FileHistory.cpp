#include "FileHistory.h"
#include "SharedStore.h"
#include <QDir>
#include <QFileInfo>

namespace {

const QString kName = QStringLiteral("files");   // one UTF-8 path per line

QStringList parse(const QByteArray &data)
{
    QStringList out;
    for (const QByteArray &line : data.split('\n')) {
        const QString p = QString::fromUtf8(line);
        if (!p.isEmpty() && !out.contains(p)) out << p;
        if (out.size() >= FileHistory::kMax) break;
    }
    return out;
}

template <typename Fn> void modify(Fn fn)
{
    SharedStore::update(kName, [&](const QByteArray &cur){
        QStringList l = parse(cur);
        fn(l);
        while (l.size() > FileHistory::kMax) l.removeLast();
        return l.join(QLatin1Char('\n')).toUtf8();
    });
}

QString normalized(const QString &p) { return QDir::cleanPath(QFileInfo(p).absoluteFilePath()); }

} // namespace

QStringList FileHistory::load() { return parse(SharedStore::read(kName)); }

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

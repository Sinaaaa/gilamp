#include "SearchHistory.h"
#include "SharedStore.h"
#include <QByteArray>
#include <QDataStream>

namespace {

const QString kName = QStringLiteral("searches");
constexpr quint32 kMagic = 0x47534833;           // "GSH3" (v3 added the match range in the display text; older data is ignored): bump when the layout changes

struct Raw {
    QString query, file;
    bool inSel = false, truncated = false;
    qint32 hitCount = 0;
    QByteArray blob;                             // packed hits, only decoded by fetch()
};

QByteArray pack(const QVector<SearchHit> &hits)
{
    QByteArray b;
    QDataStream s(&b, QIODevice::WriteOnly);
    s.setVersion(QDataStream::Qt_5_15);
    for (const SearchHit &h : hits) s << qint32(h.line) << qint32(h.col) << qint32(h.len) << h.text
                                      << qint32(h.textCol) << qint32(h.textLen);
    return b;
}

QVector<SearchHit> unpack(const QByteArray &b, int count)
{
    QVector<SearchHit> hits;
    hits.reserve(count);
    QDataStream s(b);
    s.setVersion(QDataStream::Qt_5_15);
    for (int i = 0; i < count; ++i) {
        qint32 line = 0, col = 0, len = 0, textCol = -1, textLen = 0;
        SearchHit h;
        s >> line >> col >> len >> h.text >> textCol >> textLen;
        if (s.status() != QDataStream::Ok) break;
        h.line = line; h.col = col; h.len = len; h.textCol = textCol; h.textLen = textLen;
        hits.append(h);
    }
    return hits;
}

QVector<Raw> parse(const QByteArray &data)
{
    QVector<Raw> out;
    if (data.isEmpty()) return out;
    QDataStream in(data);
    in.setVersion(QDataStream::Qt_5_15);
    quint32 magic = 0;
    qint32 n = 0;
    in >> magic >> n;
    if (in.status() != QDataStream::Ok || magic != kMagic || n < 0 || n > 1000) return out;
    for (int i = 0; i < n; ++i) {
        Raw r;
        in >> r.query >> r.file >> r.inSel >> r.truncated >> r.hitCount >> r.blob;
        if (in.status() != QDataStream::Ok) return QVector<Raw>();
        out.append(r);
    }
    return out;
}

QByteArray serialize(const QVector<Raw> &list)
{
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_5_15);
    out << kMagic << qint32(list.size());
    for (const Raw &r : list) out << r.query << r.file << r.inSel << r.truncated << r.hitCount << r.blob;
    return data;
}

} // namespace

QVector<SearchHistoryItem> SearchHistory::list(const QString &file)
{
    QVector<SearchHistoryItem> items;
    for (const Raw &r : parse(SharedStore::read(kName))) {
        if (r.file != file) continue;
        SearchHistoryItem it;
        it.query = r.query; it.inSelection = r.inSel; it.hitCount = r.hitCount;
        items.append(it);
    }
    return items;
}

bool SearchHistory::fetch(const QString &query, bool inSelection, const QString &file, SearchHistoryEntry &out)
{
    for (const Raw &r : parse(SharedStore::read(kName))) {
        if (r.query != query || r.inSel != inSelection || r.file != file) continue;
        out.query = r.query; out.file = r.file; out.inSelection = r.inSel; out.truncated = r.truncated;
        out.hits = unpack(r.blob, r.hitCount);
        return true;
    }
    return false;
}

void SearchHistory::add(const SearchHistoryEntry &e)
{
    SharedStore::update(kName, [&](const QByteArray &cur){
        QVector<Raw> l = parse(cur);
        for (int i = 0; i < l.size(); ++i)
            if (l.at(i).query == e.query && l.at(i).inSel == e.inSelection && l.at(i).file == e.file) { l.removeAt(i); break; }
        const bool cut = e.hits.size() > kMaxHits;
        const QVector<SearchHit> kept = cut ? e.hits.mid(0, kMaxHits) : e.hits;
        Raw r;
        r.query = e.query; r.file = e.file; r.inSel = e.inSelection; r.truncated = e.truncated || cut;
        r.hitCount = qint32(kept.size());
        r.blob = pack(kept);
        l.prepend(r);
        while (l.size() > kMax) l.removeLast();
        return serialize(l);
    });
}

#pragma once
#include "Search.h"      // SearchHit
#include <QString>
#include <QVector>

// A remembered "In Selection" / "In Document" search: the results exactly as they were shown.
struct SearchHistoryEntry {
    QString query;
    bool inSelection = false;
    QVector<SearchHit> hits;
    bool truncated = false;
};

// What the History menu needs: no hit data, so opening the menu stays cheap.
struct SearchHistoryItem {
    QString query;
    bool inSelection = false;
    int hitCount = 0;
};

// Search history shared between all running GiLamp processes (see SharedStore: tmpfs, survives
// closing GiLamp, gone after a reboot).
namespace SearchHistory {
constexpr int kMax = 15;
constexpr int kMaxHits = 500;   // stored results per search: longer lists are cut and marked "(list truncated)"
QVector<SearchHistoryItem> list();                                                   // newest first
bool fetch(const QString &query, bool inSelection, SearchHistoryEntry &out);         // full results
void add(const SearchHistoryEntry &e);    // same query+mode replaces the older entry; trims to kMax
}

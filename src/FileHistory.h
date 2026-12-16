#pragma once
#include <QString>
#include <QStringList>

// Recently opened/saved files, shared between all running GiLamp processes (see SharedStore:
// tmpfs, survives closing GiLamp, gone after a reboot). Re-read on every call.
namespace FileHistory {
constexpr int kMax = 15;
QStringList load();                    // most recent first
void add(const QString &path);         // moves to the front, trims to kMax
void remove(const QString &path);
}

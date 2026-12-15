#pragma once
#include <QString>
#include <QStringList>

// Recently opened/saved files, shared between all running GiLamp processes.
// Stored in tmpfs (/dev/shm/gilamp-<uid>/files, falling back to $XDG_RUNTIME_DIR/gilamp), so it
// survives closing GiLamp but is gone after a reboot. If neither location is usable the
// list lives in this process only. The file is re-read on every call, so other processes'
// changes are always seen; writes are atomic and guarded by a lock file.
namespace FileHistory {
constexpr int kMax = 10;
QStringList load();                    // most recent first
void add(const QString &path);         // moves to the front, trims to kMax
void remove(const QString &path);
}

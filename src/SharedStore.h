#pragma once
#include <QByteArray>
#include <QString>
#include <functional>

// Tiny named-blob store in tmpfs, shared by all running GiLamp processes of one user.
// Location: /dev/shm/gilamp-<uid>/ (fallback $XDG_RUNTIME_DIR/gilamp, then process-local RAM).
// tmpfs survives closing GiLamp and is wiped by a reboot. Writes are atomic (temp file + rename)
// and read-modify-write is guarded by a lock file, so two processes cannot lose each other's update.
namespace SharedStore {
QByteArray read(const QString &name);       // empty if missing
// fn gets the current content and returns the new content.
void update(const QString &name, const std::function<QByteArray(const QByteArray &)> &fn);
}

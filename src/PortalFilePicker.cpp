#include "PortalFilePicker.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusArgument>
#include <QGuiApplication>
#include <QRandomGenerator>
#include <QTimer>
#include <QUrl>
#include <QWidget>

static const QString kService   = QStringLiteral("org.freedesktop.portal.Desktop");
static const QString kPath      = QStringLiteral("/org/freedesktop/portal/desktop");
static const QString kFileChooser = QStringLiteral("org.freedesktop.portal.FileChooser");
static const QString kRequest   = QStringLiteral("org.freedesktop.portal.Request");

PortalFilePicker::PortalFilePicker(QWidget *parent) : QObject(parent), m_parent(parent) {}

PortalFilePicker::~PortalFilePicker()
{
    // Destroyed while the chooser is still showing (e.g. window closed): ask the portal to close it.
    if (!m_done && !m_handle.isEmpty()) {
        QDBusConnection::sessionBus().asyncCall(
            QDBusMessage::createMethodCall(kService, m_handle, kRequest, QStringLiteral("Close")));
    }
}

void PortalFilePicker::finish()
{
    m_done = true;
    QDBusConnection::sessionBus().disconnect(kService, m_handle, kRequest, QStringLiteral("Response"),
                                             this, SLOT(onResponse(uint,QVariantMap)));
    deleteLater();
}

void PortalFilePicker::openFile(const QString &title, const QString &startDir)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        m_done = true;
        QTimer::singleShot(0, this, [this]{ emit unavailable(); deleteLater(); });
        return;
    }

    // The Request object path is predictable, so subscribe BEFORE calling (avoids a race
    // where a fast Response arrives before we are listening).
    const QString token = QStringLiteral("gilamp_%1").arg(QRandomGenerator::global()->generate());
    QString sender = bus.baseService().mid(1);       // ":1.42" -> "1_42"
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    m_handle = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
    bus.connect(kService, m_handle, kRequest, QStringLiteral("Response"),
                this, SLOT(onResponse(uint,QVariantMap)));

    QString parentId;   // "x11:<hex xid>" works; Wayland would need xdg-foreign, so stay unparented there
    if (m_parent && QGuiApplication::platformName() == QLatin1String("xcb"))
        parentId = QStringLiteral("x11:%1").arg(quintptr(m_parent->winId()), 0, 16);

    QVariantMap opts;
    opts.insert(QStringLiteral("handle_token"), token);
    opts.insert(QStringLiteral("modal"), false);
    if (!startDir.isEmpty())
        opts.insert(QStringLiteral("current_folder"), QByteArray(startDir.toUtf8()).append('\0'));   // type "ay"

    QDBusMessage msg = QDBusMessage::createMethodCall(kService, kPath, kFileChooser, QStringLiteral("OpenFile"));
    msg << parentId << title << opts;

    auto *w = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w]{
        w->deleteLater();
        QDBusPendingReply<QDBusObjectPath> r = *w;
        if (r.isError()) {                       // no portal / no backend running
            finish();
            emit unavailable();
            return;
        }
        // Very old portals ignore handle_token; follow the path they actually returned.
        const QString actual = r.value().path();
        if (actual != m_handle) {
            QDBusConnection::sessionBus().disconnect(kService, m_handle, kRequest, QStringLiteral("Response"),
                                                     this, SLOT(onResponse(uint,QVariantMap)));
            m_handle = actual;
            QDBusConnection::sessionBus().connect(kService, m_handle, kRequest, QStringLiteral("Response"),
                                                  this, SLOT(onResponse(uint,QVariantMap)));
        }
    });
}

void PortalFilePicker::onResponse(uint code, const QVariantMap &results)
{
    if (m_done) return;
    QStringList uris;
    const QVariant v = results.value(QStringLiteral("uris"));
    if (v.canConvert<QDBusArgument>()) uris = qdbus_cast<QStringList>(v.value<QDBusArgument>());
    else                               uris = v.toStringList();

    finish();
    if (code == 0 && !uris.isEmpty()) {
        const QString p = QUrl(uris.first()).toLocalFile();
        if (!p.isEmpty()) { emit picked(p); return; }
    }
    emit cancelled();   // 1 = user cancelled, 2 = other; either way nothing to open
}

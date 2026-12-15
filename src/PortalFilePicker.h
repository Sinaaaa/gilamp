#pragma once
#include <QObject>
#include <QString>
#include <QVariantMap>

class QWidget;

// Opens the desktop's own file chooser through xdg-desktop-portal
// (org.freedesktop.portal.FileChooser.OpenFile) -- GTK/KDE/GNOME/Cosmic... whatever the
// host runs. Asynchronous and non-modal: nothing blocks, nothing is raised or focused by us.
//
// Exactly one of picked() / cancelled() / unavailable() is emitted, then the object
// deletes itself. unavailable() means "no portal on this system": fall back to a Qt dialog.
class PortalFilePicker : public QObject {
    Q_OBJECT
public:
    explicit PortalFilePicker(QWidget *parent);
    ~PortalFilePicker() override;
    void openFile(const QString &title, const QString &startDir);
signals:
    void picked(const QString &localPath);
    void cancelled();
    void unavailable();
private slots:
    void onResponse(uint code, const QVariantMap &results);
private:
    void finish();
    QWidget *m_parent;
    QString  m_handle;
    bool     m_done = false;
};

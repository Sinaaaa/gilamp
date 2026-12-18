#pragma once
#include <QColor>
#include <QDialog>
#include <QString>

class QFileSystemModel;
class QLabel;
class QLineEdit;
class QListWidget;
class QModelIndex;
class QPushButton;
class QToolButton;
class QTreeView;

// GiLamp's own file picker (Open and Save As). Deliberately light:
//  - no icons / MIME lookups (that is what makes QFileDialog's first open slow)
//  - hidden files always shown
//  - places are only: Home, .config / Downloads / Documents when they exist,
//    + mounted drives (/, /media, /run/media, /mnt)
//  - colours come from the application palette, i.e. the active theme
// Non-modal, heap-allocated, deletes itself on close. picked() fires once on success;
// cancelling just emits QDialog::rejected().
class FilePicker : public QDialog {
    Q_OBJECT
public:
    enum Mode { Open, Save };
    FilePicker(Mode mode, QWidget *parent);

    // dir: folder to show (falls back to home); fileName: pre-filled name (Save As)
    void setStart(const QString &dir, const QString &fileName = QString());
    // Vertical bars (list + places): editor style, theme colours, vertical thickness/min-length
    // divisors from Preferences. Horizontal bars keep the slim CSS.
    void setScrollStyle(const QString &css, const QColor &track, const QColor &handle,
                        const QColor &hot, int vThicknessDivisor, int vMinLengthDivisor);
    // ~/Downloads if it exists, otherwise the home folder
    static QString defaultStartDir();

signals:
    void picked(const QString &path);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void fillPlaces();
    bool goTo(const QString &dir);
    void goUp();
    void onOk();
    void submit(const QString &text, bool fromName);
    void activateIndex(const QModelIndex &idx);
    void finish(const QString &path);
    void setStatus(const QString &text);
    void resetConfirm();

    Mode m_mode;
    QString m_dir;
    QString m_confirmPath;          // Save: path whose overwrite the user has been warned about
    QToolButton *m_up = nullptr;
    QLineEdit *m_path = nullptr;
    QLineEdit *m_name = nullptr;
    QListWidget *m_places = nullptr;
    QTreeView *m_view = nullptr;
    QFileSystemModel *m_model = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_ok = nullptr;
};

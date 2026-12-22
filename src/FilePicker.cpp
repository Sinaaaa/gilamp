#include "FilePicker.h"
#include "ScrollStyle.h"
#include <QAbstractFileIconProvider>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QSplitter>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

namespace {

// No icons at all: skips the icon/MIME machinery that dominates QFileDialog's cold start.
class NoIcons : public QAbstractFileIconProvider {
public:
    QIcon icon(IconType) const override { return QIcon(); }
    QIcon icon(const QFileInfo &) const override { return QIcon(); }
};

// Folders get a trailing "/" and the theme's link colour instead of an icon.
class DirModel : public QFileSystemModel {
public:
    using QFileSystemModel::QFileSystemModel;
    QVariant data(const QModelIndex &i, int role) const override
    {
        if (i.isValid() && i.column() == 0 && isDir(i)) {
            if (role == Qt::DisplayRole)
                return QFileSystemModel::data(i, role).toString() + QLatin1Char('/');
            if (role == Qt::ForegroundRole)
                return QApplication::palette().color(QPalette::Link);
        }
        return QFileSystemModel::data(i, role);
    }
};

// /proc/self/mounts escapes space, tab, newline and backslash as \040 \011 \012 \134
QString unescapeMount(const QString &s)
{
    QString out;
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] == QLatin1Char('\\') && i + 3 < s.size() + 0 && s[i + 1].isDigit()) {
            out += QChar(s.mid(i + 1, 3).toInt(nullptr, 8));
            i += 3;
        } else {
            out += s[i];
        }
    }
    return out;
}

} // namespace

QString FilePicker::defaultStartDir()
{
    const QString dl = QDir::homePath() + QStringLiteral("/Downloads");
    return QFileInfo(dl).isDir() ? dl : QDir::homePath();
}

FilePicker::FilePicker(Mode mode, QWidget *parent) : QDialog(parent), m_mode(mode)
{
    setWindowTitle(mode == Open ? tr("Open") : tr("Save As"));
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowModality(Qt::NonModal);
    resize(780, 500);

    // --- location bar ---
    m_up = new QToolButton(this);
    m_up->setText(QStringLiteral("\u2191"));
    m_up->setAutoRaise(true);
    m_up->setToolTip(tr("Parent folder (Alt+Up)"));
    m_path = new QLineEdit(this);
    m_path->setToolTip(tr("Type a folder or file path and press Enter"));

    // --- places ---
    m_places = new QListWidget(this);
    m_places->setMinimumWidth(110);
    fillPlaces();

    // --- file list ---
    static NoIcons noIcons;
    m_model = new DirModel(this);
    m_model->setIconProvider(&noIcons);
    m_model->setOption(QFileSystemModel::DontWatchForChanges, true);   // listing is read when you enter a folder
    m_model->setOption(QFileSystemModel::DontResolveSymlinks, true);
    m_model->setReadOnly(true);
    m_model->setFilter(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);

    m_view = new QTreeView(this);
    m_view->setModel(m_model);
    m_view->setRootIsDecorated(false);
    m_view->setItemsExpandable(false);
    m_view->setUniformRowHeights(true);
    m_view->setAllColumnsShowFocus(true);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setSortingEnabled(true);
    m_view->sortByColumn(0, Qt::AscendingOrder);      // folders first, then files
    m_view->setColumnHidden(2, true);                 // "Type" column: needs MIME lookups, not worth it
    m_view->header()->setStretchLastSection(false);
    m_view->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_view->header()->resizeSection(1, 90);
    m_view->header()->resizeSection(3, 150);
    m_view->installEventFilter(this);

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->setChildrenCollapsible(false);
    split->addWidget(m_places);
    split->addWidget(m_view);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({150, 630});

    // --- bottom row ---
    m_status = new QLabel(this);
    m_status->setForegroundRole(QPalette::PlaceholderText);
    m_name = new QLineEdit(this);
    m_ok = new QPushButton(mode == Open ? tr("Open") : tr("Save"), this);
    auto *cancel = new QPushButton(tr("Cancel"), this);
    m_ok->setDefault(true);
    cancel->setAutoDefault(false);

    auto *top = new QHBoxLayout;
    top->setSpacing(4);
    top->addWidget(m_up);
    top->addWidget(m_path, 1);
    auto *bottom = new QHBoxLayout;
    bottom->setSpacing(6);
    bottom->addWidget(new QLabel(tr("Name:"), this));
    bottom->addWidget(m_name, 1);
    bottom->addWidget(m_ok);
    bottom->addWidget(cancel);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(8, 8, 8, 8);
    lay->setSpacing(6);
    lay->addLayout(top);
    lay->addWidget(split, 1);
    lay->addWidget(m_status);
    lay->addLayout(bottom);

    // m_status is only for errors / the overwrite warning. Left visible while
    // empty it still reserves a full text line above Name, plus spacing on both
    // sides. Start it hidden and take that height out of the window, rather
    // than giving it to the panes; setStatus() puts it back while showing.
    m_status->hide();
    resize(width(), height() - m_status->sizeHint().height() - lay->spacing());

    // --- wiring ---
    // Enter is handled ONLY by the default button (QLineEdit would otherwise fire returnPressed
    // AND the default button, as noted in Search.h), so no returnPressed connections here.
    connect(m_ok, &QPushButton::clicked, this, &FilePicker::onOk);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_up, &QToolButton::clicked, this, &FilePicker::goUp);
    new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Up), this, [this]{ goUp(); });
    connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem *it){
        goTo(it->data(Qt::UserRole).toString());
    });
    connect(m_view, &QTreeView::doubleClicked, this, &FilePicker::activateIndex);
    connect(m_view->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &cur){
        if (!cur.isValid()) return;
        if (m_model->isDir(cur)) { if (m_mode == Open) m_name->clear(); }   // Enter will then open the folder
        else m_name->setText(m_model->fileName(cur));
    });
    connect(m_name, &QLineEdit::textChanged, this, [this]{ resetConfirm(); });
}

void FilePicker::setScrollStyle(const QString &css, const QColor &track, const QColor &handle,
                                const QColor &hot, int vThicknessDivisor, int vMinLengthDivisor)
{
    m_view->horizontalScrollBar()->setStyleSheet(css);
    m_places->horizontalScrollBar()->setStyleSheet(css);
    applyVerticalScrollStyle(this, m_places->verticalScrollBar(), track, handle, hot,
                             vThicknessDivisor, vMinLengthDivisor);
    applyVerticalScrollStyle(this, m_view->verticalScrollBar(), track, handle, hot,
                             vThicknessDivisor, vMinLengthDivisor);
    installVerticalScrollEdgeGrab(this, { m_places->verticalScrollBar(), m_view->verticalScrollBar() });
}

void FilePicker::fillPlaces()
{
    const auto add = [this](const QString &label, const QString &path){
        auto *it = new QListWidgetItem(label, m_places);
        it->setData(Qt::UserRole, path);
        it->setToolTip(path);
    };
    add(tr("Home"), QDir::homePath());
    // The usual home subfolders, only the ones that are actually there.
    for (const char *name : { ".config", "Downloads", "Documents" }) {
        const QString path = QDir::homePath() + QLatin1Char('/') + QLatin1String(name);
        const QFileInfo fi(path);
        if (!fi.isDir()) continue;   // missing, or a plain file: no place for it
        const QString canon = fi.canonicalFilePath();
        add(QString::fromLatin1(name), canon.isEmpty() ? path : canon);
    }

    // Mounted drives straight from /proc/self/mounts: no statvfs, so a dead network mount
    // can never stall the dialog the way QStorageInfo::mountedVolumes() could.
    QFile f(QStringLiteral("/proc/self/mounts"));
    if (!f.open(QIODevice::ReadOnly)) return;
    QSet<QString> seen;
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray &line : lines) {
        const QList<QByteArray> parts = line.split(' ');
        if (parts.size() < 3) continue;
        const QString mp = unescapeMount(QString::fromUtf8(parts.at(1)));
        if (seen.contains(mp)) continue;
        if (mp == QLatin1String("/")) {
            seen.insert(mp);
            add(tr("File System"), mp);
        } else if (mp.startsWith(QLatin1String("/media/")) || mp.startsWith(QLatin1String("/run/media/"))
                   || mp.startsWith(QLatin1String("/mnt/"))) {
            seen.insert(mp);
            add(QFileInfo(mp).fileName(), mp);
        }
    }
}

void FilePicker::setStart(const QString &dir, const QString &fileName)
{
    if (!goTo(dir) && !goTo(QDir::homePath())) goTo(QStringLiteral("/"));
    setStatus(QString());
    m_name->setText(fileName);
    if (m_mode == Save) { m_name->setFocus(); m_name->selectAll(); }
    else m_view->setFocus();
}

bool FilePicker::goTo(const QString &dirIn)
{
    const QString dir = QFileInfo(dirIn).canonicalFilePath();
    const QFileInfo fi(dir);
    if (dir.isEmpty() || !fi.isDir() || !fi.isReadable()) {
        setStatus(tr("Cannot open folder: %1").arg(dirIn));
        return false;
    }
    m_dir = dir;
    m_model->setRootPath(dir);
    m_view->setRootIndex(m_model->index(dir));
    m_view->setCurrentIndex(QModelIndex());
    m_path->setText(dir);
    m_up->setEnabled(dir != QLatin1String("/"));
    if (m_mode == Open) m_name->clear();
    setStatus(QString());

    // highlight the matching place, if any
    QSignalBlocker b(m_places);
    m_places->clearSelection();
    for (int i = 0; i < m_places->count(); ++i)
        if (m_places->item(i)->data(Qt::UserRole).toString() == dir) { m_places->setCurrentRow(i); break; }
    return true;
}

void FilePicker::goUp()
{
    QDir d(m_dir);
    if (!d.cdUp()) return;
    const QString from = m_dir;
    if (goTo(d.absolutePath())) {
        const QModelIndex i = m_model->index(from);       // land on the folder we just left
        if (i.isValid()) { m_view->setCurrentIndex(i); m_view->scrollTo(i); }
    }
}

void FilePicker::activateIndex(const QModelIndex &idx)
{
    if (!idx.isValid()) return;
    const QString p = m_model->filePath(idx);
    if (m_model->isDir(idx)) { goTo(p); return; }
    m_name->setText(m_model->fileName(idx));
    submit(m_name->text(), true);
}

void FilePicker::onOk()
{
    if (focusWidget() == m_path) submit(m_path->text(), false);
    else                         submit(m_name->text(), true);
}

void FilePicker::submit(const QString &raw, bool fromName)
{
    QString t = raw.trimmed();
    if (t.isEmpty()) {
        if (fromName) {                                   // Enter on a selected folder opens it
            const QModelIndex i = m_view->currentIndex();
            if (i.isValid() && m_model->isDir(i)) goTo(m_model->filePath(i));
        } else {
            m_path->setText(m_dir);
        }
        return;
    }
    if (t == QLatin1String("~") || t.startsWith(QLatin1String("~/")))
        t = QDir::homePath() + t.mid(1);
    const QString abs = QDir::isAbsolutePath(t) ? QDir::cleanPath(t) : QDir::cleanPath(m_dir + QLatin1Char('/') + t);
    const QFileInfo fi(abs);

    if (fi.isDir()) { goTo(abs); return; }

    if (m_mode == Open) {
        if (!fi.exists()) { setStatus(tr("File not found: %1").arg(abs)); return; }
        finish(abs);
        return;
    }

    // Save As
    if (!QFileInfo(fi.absolutePath()).isDir()) { setStatus(tr("Folder does not exist: %1").arg(fi.absolutePath())); return; }
    if (fi.exists() && m_confirmPath != abs) {            // non-modal overwrite confirmation: press Save twice
        m_confirmPath = abs;
        m_ok->setText(tr("Overwrite"));
        setStatus(tr("\"%1\" already exists. Press Overwrite to replace it.").arg(fi.fileName()));
        return;
    }
    finish(abs);
}

void FilePicker::finish(const QString &path)
{
    accept();               // hides + schedules deletion (WA_DeleteOnClose)
    emit picked(path);
}

void FilePicker::setStatus(const QString &text)
{
    const bool show = !text.isEmpty();
    const bool shown = !m_status->isHidden();   // isVisible() is false until the dialog itself shows
    m_status->setText(text);
    if (show == shown) return;
    m_status->setVisible(show);
    // Grow/shrink the window by the status line and its spacing, so showing or
    // clearing a message does not change the pane height.
    const int delta = m_status->sizeHint().height() + layout()->spacing();
    resize(width(), height() + (show ? delta : -delta));
}

void FilePicker::resetConfirm()
{
    if (m_confirmPath.isEmpty()) return;
    m_confirmPath.clear();
    m_ok->setText(m_mode == Open ? tr("Open") : tr("Save"));
    setStatus(QString());
}

bool FilePicker::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_view && e->type() == QEvent::KeyPress
            && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Backspace) {
        goUp();
        return true;
    }
    return QDialog::eventFilter(o, e);
}

#include "MainWindow.h"
#include "PreferencesDialog.h"

#include <QAction>
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenuBar>
#include <QMessageBox>
#include <QSaveFile>
#include <QTimer>

#include "Scintilla.h"
#include "ScintillaEditBase.h"

MainWindow::MainWindow(const QString &initialFile)
    : m_initialFile(initialFile)
{
    resize(900, 650);

    // --- Menus (cheap; built before first show). Actions no-op until editor exists. ---
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New"),        QKeySequence::New,    this, &MainWindow::newFile);
    file->addAction(tr("&Open..."),    QKeySequence::Open,   this, &MainWindow::openFile);
    file->addAction(tr("&Save"),       QKeySequence::Save,   this, &MainWindow::save);
    file->addAction(tr("Save &As..."), QKeySequence::SaveAs, this, &MainWindow::saveAs);
    file->addSeparator();
    file->addAction(tr("&Quit"),       QKeySequence::Quit,   this, &QWidget::close);

    QMenu *edit = menuBar()->addMenu(tr("&Edit"));
    edit->addAction(tr("&Undo"),       QKeySequence::Undo,      this, [this]{ if (m_ed) sci(SCI_UNDO); });
    edit->addAction(tr("&Redo"),       QKeySequence::Redo,      this, [this]{ if (m_ed) sci(SCI_REDO); });
    edit->addSeparator();
    edit->addAction(tr("Cu&t"),        QKeySequence::Cut,       this, [this]{ if (m_ed) sci(SCI_CUT); });
    edit->addAction(tr("&Copy"),       QKeySequence::Copy,      this, [this]{ if (m_ed) sci(SCI_COPY); });
    edit->addAction(tr("&Paste"),      QKeySequence::Paste,     this, [this]{ if (m_ed) sci(SCI_PASTE); });
    edit->addSeparator();
    edit->addAction(tr("Select &All"), QKeySequence::SelectAll, this, [this]{ if (m_ed) sci(SCI_SELECTALL); });
    edit->addSeparator();
    edit->addAction(tr("&Preferences..."), QKeySequence::Preferences, this, &MainWindow::preferences);

    updateTitle();

    // Runs on the first event-loop iteration, i.e. after the window is mapped/painted.
    QTimer::singleShot(0, this, &MainWindow::initEditor);
}

void MainWindow::initEditor()
{
    m_cfg.load();                                   // creates gilamp.conf if missing

    m_ed = new ScintillaEditBase(this);
    setCentralWidget(m_ed);

    sci(SCI_SETCODEPAGE, SC_CP_UTF8);
    applyFont();
    connect(m_ed, &ScintillaEditBase::savePointChanged, this, [this](bool){ updateTitle(); });
    m_ed->setFocus();

    if (!m_initialFile.isEmpty())
        openPath(m_initialFile);
}

intptr_t MainWindow::sci(unsigned msg, uintptr_t w, intptr_t l) const
{
    return m_ed ? m_ed->send(msg, w, l) : 0;
}

void MainWindow::applyFont()
{
    if (!m_ed) return;
    const QByteArray fam = m_cfg.fontFamily.toUtf8();
    sci(SCI_STYLESETFONT, STYLE_DEFAULT, reinterpret_cast<intptr_t>(fam.constData()));
    sci(SCI_STYLESETSIZE, STYLE_DEFAULT, m_cfg.fontSize);
    sci(SCI_STYLECLEARALL);                         // propagate default style to all styles
}

void MainWindow::updateTitle()
{
    const QString name = m_path.isEmpty() ? tr("Untitled") : QFileInfo(m_path).fileName();
    setWindowModified(m_ed && sci(SCI_GETMODIFY));
    setWindowTitle(name + QStringLiteral("[*] - GiLamp"));
}

bool MainWindow::maybeSave()
{
    if (!m_ed || !sci(SCI_GETMODIFY)) return true;
    const auto r = QMessageBox::warning(this, tr("GiLamp"),
        tr("The document has unsaved changes."),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (r == QMessageBox::Save) return save();
    return r == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    maybeSave() ? e->accept() : e->ignore();
}

void MainWindow::newFile()
{
    if (!m_ed || !maybeSave()) return;
    sci(SCI_CLEARALL);
    sci(SCI_EMPTYUNDOBUFFER);
    sci(SCI_SETSAVEPOINT);
    m_path.clear();
    updateTitle();
}

void MainWindow::openFile()
{
    if (!m_ed || !maybeSave()) return;
    const QString p = QFileDialog::getOpenFileName(this, tr("Open"));
    if (!p.isEmpty()) openPath(p);
}

bool MainWindow::openPath(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::critical(this, tr("GiLamp"), tr("Cannot open %1:\n%2").arg(path, f.errorString()));
        return false;
    }
    const QByteArray data = f.readAll();
    sci(SCI_SETUNDOCOLLECTION, 0);
    sci(SCI_CLEARALL);
    sci(SCI_ADDTEXT, data.size(), reinterpret_cast<intptr_t>(data.constData()));
    sci(SCI_SETUNDOCOLLECTION, 1);
    sci(SCI_EMPTYUNDOBUFFER);
    sci(SCI_SETSAVEPOINT);
    sci(SCI_GOTOPOS, 0);
    m_path = path;
    updateTitle();
    return true;
}

bool MainWindow::save()   { return m_path.isEmpty() ? saveAs() : saveTo(m_path); }

bool MainWindow::saveAs()
{
    const QString p = QFileDialog::getSaveFileName(this, tr("Save As"), m_path);
    return !p.isEmpty() && saveTo(p);
}

bool MainWindow::saveTo(const QString &path)
{
    if (!m_ed) return false;
    const intptr_t len = sci(SCI_GETLENGTH);
    QByteArray buf(int(len) + 1, '\0');
    sci(SCI_GETTEXT, len + 1, reinterpret_cast<intptr_t>(buf.data()));

    QSaveFile f(path);                              // atomic write
    if (!f.open(QIODevice::WriteOnly) || f.write(buf.constData(), len) != len || !f.commit()) {
        QMessageBox::critical(this, tr("GiLamp"), tr("Cannot save %1:\n%2").arg(path, f.errorString()));
        return false;
    }
    sci(SCI_SETSAVEPOINT);
    m_path = path;
    updateTitle();
    return true;
}

void MainWindow::preferences()
{
    PreferencesDialog dlg(m_cfg, this);
    if (dlg.exec() != QDialog::Accepted) return;
    dlg.apply(m_cfg);
    m_cfg.save();
    applyFont();
}

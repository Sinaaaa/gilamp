#include "MainWindow.h"
#include "PreferencesDialog.h"
#include "Languages.h"

#include <QAction>
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenuBar>
#include <QMessageBox>
#include <QPalette>
#include <QSaveFile>
#include <QTimer>
#include <string>

#include "ILexer.h"
#include "Lexilla.h"
#include "SciLexer.h"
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
    sci(SCI_SETMARGINTYPEN, 0, SC_MARGIN_NUMBER);
    applyStyles();
    updateLineMargin(true);
    connect(m_ed, &ScintillaEditBase::savePointChanged, this, [this](bool){ updateTitle(); });
    connect(m_ed, &ScintillaEditBase::linesAdded, this, [this]{ updateLineMargin(); });
    m_ed->setFocus();

    if (!m_initialFile.isEmpty())
        openPath(m_initialFile);
}

intptr_t MainWindow::sci(unsigned msg, uintptr_t w, intptr_t l) const
{
    return m_ed ? m_ed->send(msg, w, l) : 0;
}

static intptr_t bgr(const QColor &c) { return c.red() | (c.green() << 8) | (c.blue() << 16); }
static intptr_t bgr(unsigned rgb)     { return ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16); }

void MainWindow::applyStyles()
{
    if (!m_ed) return;
    const QPalette pal = palette();
    const bool dark = pal.color(QPalette::Base).lightness() < 128;
    const QColor fg = pal.color(QPalette::Text), bg = pal.color(QPalette::Base);

    // Default style first, then CLEARALL propagates it to every other style
    const QByteArray fam = m_cfg.fontFamily.toUtf8();
    sci(SCI_STYLESETFONT, STYLE_DEFAULT, reinterpret_cast<intptr_t>(fam.constData()));
    sci(SCI_STYLESETSIZE, STYLE_DEFAULT, m_cfg.fontSize);
    sci(SCI_STYLESETFORE, STYLE_DEFAULT, bgr(fg));
    sci(SCI_STYLESETBACK, STYLE_DEFAULT, bgr(bg));
    sci(SCI_SETCARETFORE, bgr(fg));
    sci(SCI_STYLECLEARALL);

    // Line number margin
    sci(SCI_STYLESETFORE, STYLE_LINENUMBER, bgr(pal.color(QPalette::PlaceholderText)));
    sci(SCI_STYLESETBACK, STYLE_LINENUMBER, bgr(pal.color(QPalette::Window)));

    // Language colours
    if (m_lang) {
        for (int i = 0; i < m_lang->nStyles; ++i) {
            const auto &sm = m_lang->styles[i];
            sci(SCI_STYLESETFORE, sm.style, bgr(Languages::color(sm.cat, dark)));
            if (sm.cat == Languages::Comment) sci(SCI_STYLESETITALIC, sm.style, 1);
            if (sm.cat == Languages::Keyword || sm.cat == Languages::Heading) sci(SCI_STYLESETBOLD, sm.style, 1);
        }
    }
    updateLineMargin(true);   // font metrics changed
}

void MainWindow::applyLexer()
{
    if (!m_ed) return;
    sci(SCI_CLEARDOCUMENTSTYLE);                       // drop stale style bytes from a previous language
    const char *name = m_lang ? m_lang->lexer : "null";
    Scintilla::ILexer5 *lx = CreateLexer(name);       // static Lexilla, cheap; only called on demand
    if (!lx) return;
    sci(SCI_SETILEXER, 0, reinterpret_cast<intptr_t>(lx));
    if (m_lang)
        for (int i = 0; i < 3; ++i)
            if (m_lang->keywords[i])
                sci(SCI_SETKEYWORDS, i, reinterpret_cast<intptr_t>(m_lang->keywords[i]));
}

void MainWindow::setLanguageFor(const QString &path, qint64 size)
{
    constexpr qint64 kMaxHighlightBytes = 8 * 1024 * 1024;   // skip highlighting for huge files
    const Languages::Lang *lang = (size > kMaxHighlightBytes) ? nullptr : Languages::forFile(path);
    if (lang == m_lang) return;
    m_lang = lang;
    applyLexer();
    applyStyles();
}

void MainWindow::updateLineMargin(bool force)
{
    if (!m_ed) return;
    int digits = 3;
    for (intptr_t n = sci(SCI_GETLINECOUNT); n >= 1000; n /= 10) ++digits;
    if (!force && digits == m_marginDigits) return;
    m_marginDigits = digits;
    const std::string probe(size_t(digits) + 1, '9');          // one extra digit of padding
    sci(SCI_SETMARGINWIDTHN, 0, sci(SCI_TEXTWIDTH, STYLE_LINENUMBER, reinterpret_cast<intptr_t>(probe.c_str())));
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
    setLanguageFor(QString());
    updateLineMargin();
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
    setLanguageFor(path, data.size());
    updateLineMargin();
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
    setLanguageFor(path, len);
    updateTitle();
    return true;
}

void MainWindow::preferences()
{
    PreferencesDialog dlg(m_cfg, this);
    if (dlg.exec() != QDialog::Accepted) return;
    dlg.apply(m_cfg);
    m_cfg.save();
    applyStyles();
}

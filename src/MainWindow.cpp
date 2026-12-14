#include "MainWindow.h"
#include "PreferencesDialog.h"
#include "Languages.h"
#include "Theme.h"
#include <QApplication>
#include "MarginGrip.h"
#include "Search.h"

#include <QAction>
#include <QCloseEvent>
#include <QFile>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenuBar>
#include <QMessageBox>
#include <QPalette>
#include <QSplitter>
#include <QSaveFile>
#include <QTimer>
#include <algorithm>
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
    QMenu *file = menuBar()->addMenu(tr("File"));
    file->addAction(tr("New"),        QKeySequence::New,    this, &MainWindow::newFile);
    file->addAction(tr("Open..."),    QKeySequence::Open,   this, &MainWindow::openFile);
    file->addAction(tr("Save"),       QKeySequence::Save,   this, &MainWindow::save);
    file->addAction(tr("Save As..."), QKeySequence::SaveAs, this, &MainWindow::saveAs);
    file->addAction(tr("Quit"),       QKeySequence::Quit,   this, &QWidget::close);

    QMenu *edit = menuBar()->addMenu(tr("Edit"));
    edit->addAction(tr("Undo"),       QKeySequence::Undo,      this, [this]{ if (m_ed) sci(SCI_UNDO); });
    edit->addAction(tr("Redo"),       QKeySequence::Redo,      this, [this]{ if (m_ed) sci(SCI_REDO); });
    edit->addAction(tr("Cut"),        QKeySequence::Cut,       this, [this]{ if (m_ed) sci(SCI_CUT); });
    edit->addAction(tr("Copy"),       QKeySequence::Copy,      this, [this]{ if (m_ed) sci(SCI_COPY); });
    edit->addAction(tr("Paste"),      QKeySequence::Paste,     this, [this]{ if (m_ed) sci(SCI_PASTE); });
    edit->addAction(tr("Select All"), QKeySequence::SelectAll, this, [this]{ if (m_ed) sci(SCI_SELECTALL); });
    edit->addAction(tr("Find..."),        QKeySequence::Find,         this, &MainWindow::showFind);
    edit->addAction(tr("Find Next"),      QKeySequence::FindNext,     this, [this]{ findStep(true); });
    edit->addAction(tr("Find Previous"),  QKeySequence::FindPrevious, this, [this]{ findStep(false); });
    edit->addAction(tr("Preferences..."), QKeySequence::Preferences, this, &MainWindow::preferences);

    m_split = new QSplitter(Qt::Vertical, this);   // cheap; the editor and results bar are added later
    m_split->setChildrenCollapsible(false);
    m_split->setHandleWidth(3);
    setCentralWidget(m_split);

    updateTitle();

    // Runs on the first event-loop iteration, i.e. after the window is mapped/painted.
    QTimer::singleShot(0, this, &MainWindow::initEditor);
}

void MainWindow::initEditor()
{
    m_cfg.load();                                   // creates gilamp.conf if missing
    applyTheme();
    applyMenuFont();

    m_ed = new ScintillaEditBase(this);
    m_split->addWidget(m_ed);
    m_split->setStretchFactor(0, 1);

    sci(SCI_SETCODEPAGE, SC_CP_UTF8);
    setupMargins();
    applyStyles();
    updateLineMargin(true);
    connect(m_ed, &ScintillaEditBase::savePointChanged, this, [this](bool){ updateTitle(); });
    connect(m_ed, &ScintillaEditBase::linesAdded, this, [this]{ updateLineMargin(); });
    m_ed->setFocus();

    if (!m_initialFile.isEmpty()) {
        if (QFileInfo::exists(m_initialFile)) {
            openPath(m_initialFile);
        } else {                                   // `gilamp newfile.cpp`: start a new document with that name
            m_path = QFileInfo(m_initialFile).absoluteFilePath();
            setLanguageFor(m_path);
            updateTitle();
        }
    }
}

intptr_t MainWindow::sci(unsigned msg, uintptr_t w, intptr_t l) const
{
    return m_ed ? m_ed->send(msg, w, l) : 0;
}

int MainWindow::foldWidth() const
{ return qBound(6, qRound(kFoldWidth * m_cfg.gutterFontSize / 10.0), 96); }
void MainWindow::applyGutterDefaultWidth()
{
    m_gutterHidden = false;
    if (m_cfg.gutterDefaultWidth < 0) { m_userMarginSet = false; m_userMarginPx = 0; m_userFoldPx = foldWidth(); }
    else {
        const int total = qBound(0, m_cfg.gutterDefaultWidth, 416);
        m_userFoldPx = std::min(total, foldWidth());
        m_userMarginPx = qBound(0, total - m_userFoldPx, 400);
        m_userMarginSet = true;
    }
}
void MainWindow::applyTheme()
{
    // Whole window from ONE palette: menu bar, dialogs, editor chrome.
    // Without this, Qt falls back to the OS light palette for the bar /
    // dialogs and you get the bright white strips around a dark editor.
    m_theme = Theme::load(m_cfg.theme);
    QPalette pal;
    pal.setColor(QPalette::Window, m_theme.window);
    pal.setColor(QPalette::WindowText, m_theme.windowText);
    pal.setColor(QPalette::Base, m_theme.base);
    pal.setColor(QPalette::AlternateBase, m_theme.alternateBase);
    pal.setColor(QPalette::Text, m_theme.text);
    pal.setColor(QPalette::Button, m_theme.button);
    pal.setColor(QPalette::ButtonText, m_theme.buttonText);
    pal.setColor(QPalette::Highlight, m_theme.highlight);
    pal.setColor(QPalette::HighlightedText, m_theme.highlightedText);
    pal.setColor(QPalette::Mid, m_theme.mid);
    pal.setColor(QPalette::Midlight, m_theme.midlight);
    pal.setColor(QPalette::Dark, m_theme.dark);
    pal.setColor(QPalette::Shadow, m_theme.shadow);
    pal.setColor(QPalette::Link, m_theme.link);
    pal.setColor(QPalette::PlaceholderText, m_theme.lineNumber);
    pal.setColor(QPalette::ToolTipBase, m_theme.window);
    pal.setColor(QPalette::ToolTipText, m_theme.windowText);
    qApp->setPalette(pal);
    setPalette(pal);
    if (m_ed) { m_ed->setPalette(pal); m_ed->viewport()->setPalette(pal); m_ed->viewport()->setAutoFillBackground(true); }
    // No Fusion/native white leftovers: the bar paints from the palette.
    menuBar()->setAutoFillBackground(true);
}
void MainWindow::applyMenuFont()
{
    QFont f(m_cfg.menuFontFamily);
    f.setPointSize(m_cfg.menuFontSize);
    menuBar()->setFont(f);
    // Why the previous version broke hover / smeared under the bar:
    //  * Any stylesheet on QMenu/QMenuBar switches Qt off the native
    //    style for item states. With no :selected rule defined, there
    //    was no hover highlight at all.
    //  * The old stylesheet set padding but NO background, so the bar
    //    and the popups painted over whatever was underneath them and
    //    left the smeared band visible under File/Edit when closed.
    // This stylesheet therefore defines BOTH explicitly, using the
    // palette so light/dark themes still work:
    //  * background: palette(window) on bar + menus -> opaque, repaints cleanly.
    //  * :selected / :pressed -> palette(highlight) + highlighted-text,
    //    i.e. the same blue hover you had before the stylesheet.
    //  * :separator -> height 0, so even a leftover separator is invisible.
    //  * icon/indicator -> 0, so no blank icon gutter on the left.
    QString css = QStringLiteral(
        "QMenuBar { background: %1; color: %2; padding: 0px; margin: 0px; border: none; }"
        "QMenuBar::item { padding: 1px 8px 1px 8px; margin: 0px; background: transparent; }"
        "QMenuBar::item:selected, QMenuBar::item:pressed { background: %3; color: %4; }"
        "QMenu { background: %1; color: %2; padding: 2px; margin: 0px; border: 1px solid %5; }"
        "QMenu::item { padding: 2px 8px 2px 8px; margin: 0px; background: transparent; }"
        "QMenu::item:selected { background: %3; color: %4; }"
        "QMenu::icon { width: 0px; height: 0px; }"
        "QMenu::indicator { width: 0px; height: 0px; left: 0px; }"
        "QMenu::separator { height: 0px; margin: 0px; background: transparent; }")
        .arg(m_theme.window.name(), m_theme.windowText.name(), m_theme.highlight.name(),
             m_theme.highlightedText.name(), m_theme.mid.name());
    const QString kMenuCss = css;
    menuBar()->setAutoFillBackground(true);
    menuBar()->setStyleSheet(kMenuCss);
    for (QMenu *m : menuBar()->findChildren<QMenu*>()) { m->setFont(f); m->setAutoFillBackground(true); m->setStyleSheet(kMenuCss); }
    menuBar()->updateGeometry();
    menuBar()->update();
}
void MainWindow::setupMargins()
{
    // 0: line numbers (right-aligned by Scintilla), 1: unused, 2: fold strip
    sci(SCI_SETMARGINTYPEN, 0, SC_MARGIN_NUMBER);
    sci(SCI_SETMARGINWIDTHN, 1, 0);

    sci(SCI_SETMARGINTYPEN, 2, SC_MARGIN_SYMBOL);
    sci(SCI_SETMARGINMASKN, 2, SC_MASK_FOLDERS);
    sci(SCI_SETMARGINSENSITIVEN, 2, 1);
    sci(SCI_SETMARGINWIDTHN, 2, 0);                    // shown once a language with folding is active

    // Geany-style box tree: [-] open, [+] closed, vertical lines and corners
    static const struct { int marker, symbol; } kMarks[] = {
        {SC_MARKNUM_FOLDEROPEN,    SC_MARK_BOXMINUS},
        {SC_MARKNUM_FOLDER,        SC_MARK_BOXPLUS},
        {SC_MARKNUM_FOLDERSUB,     SC_MARK_VLINE},
        {SC_MARKNUM_FOLDERTAIL,    SC_MARK_LCORNER},
        {SC_MARKNUM_FOLDEREND,     SC_MARK_BOXPLUSCONNECTED},
        {SC_MARKNUM_FOLDEROPENMID, SC_MARK_BOXMINUSCONNECTED},
        {SC_MARKNUM_FOLDERMIDTAIL, SC_MARK_TCORNER},
    };
    for (const auto &m : kMarks) sci(SCI_MARKERDEFINE, m.marker, m.symbol);
    sci(SCI_MARKERENABLEHIGHLIGHT, 1);                 // highlight the lines of the block under the caret

    // Click on [+]/[-] folds/unfolds; folded text stays in the document (selecting or copying
    // across a folded block includes it), unfold automatically when edited or revealed.
    sci(SCI_SETAUTOMATICFOLD, SC_AUTOMATICFOLD_SHOW | SC_AUTOMATICFOLD_CLICK | SC_AUTOMATICFOLD_CHANGE);
    sci(SCI_SETFOLDFLAGS, SC_FOLDFLAG_LINEAFTER_CONTRACTED);   // thin line under a folded block
    static const char kFoldText[] = " ... ";
    sci(SCI_SETDEFAULTFOLDDISPLAYTEXT, 0, reinterpret_cast<intptr_t>(kFoldText));
    sci(SCI_FOLDDISPLAYTEXTSETSTYLE, SC_FOLDDISPLAYTEXT_BOXED);

    // Style the visible part first, the rest in the background: instant first paint, but
    // fold levels for the whole file are known shortly after opening.
    sci(SCI_SETIDLESTYLING, SC_IDLESTYLING_AFTERVISIBLE);

    // Launch state is the DEFAULT width setting; the last drag is never restored.
    m_lastGutterFontSize = m_cfg.gutterFontSize;
    applyGutterDefaultWidth();
    m_grip = new MarginGrip(m_ed);
    m_ed->installEventFilter(this);
    m_ed->viewport()->installEventFilter(this);
    connect(m_grip, &MarginGrip::dragStarted, this, [this]{ m_draggingGrip = true; m_hasPendingEdge = false; m_pendingEdgeX = -1; });
    connect(m_grip, &MarginGrip::dragFinished, this, [this]{
        m_draggingGrip = false;
        if (m_hasPendingEdge) {
            const int total = m_pendingEdgeX; m_hasPendingEdge = false;
            const int curTotal = m_gutterHidden ? 0 : int(sci(SCI_GETMARGINWIDTHN, 0)) + int(sci(SCI_GETMARGINWIDTHN, 2));
            const bool sameSpot = (m_gutterHidden && total <= 6) || (!m_gutterHidden && std::abs(total - curTotal) <= 1);
            if (!sameSpot) {
                const int base = foldWidth();
                if (m_gutterHidden) {
                    if (total > base) { m_gutterHidden = false; m_userFoldPx = std::min(total, base); m_userMarginPx = qBound(0, total - m_userFoldPx, 400); m_userMarginSet = true; }
                } else if (total <= 6) {
                    m_preHideMarginPx = m_userMarginSet ? m_userMarginPx : numberWidthNeeded();
                    m_preHideFoldPx = m_userMarginSet ? m_userFoldPx : base; m_gutterHidden = true;
                } else { m_userFoldPx = std::min(total, base); m_userMarginPx = qBound(0, total - m_userFoldPx, 400); m_userMarginSet = true; }
                updateLineMargin(true);
            }
        }
        positionGrip();
    });
    connect(m_grip, &MarginGrip::doubleClicked, this, [this]{
        if (m_gutterHidden) { m_gutterHidden = false; m_userMarginPx = m_preHideMarginPx > 0 ? m_preHideMarginPx : numberWidthNeeded(); m_userFoldPx = m_preHideFoldPx > 0 ? m_preHideFoldPx : foldWidth(); m_userMarginSet = true; }
        else { m_preHideMarginPx = m_userMarginSet ? m_userMarginPx : numberWidthNeeded(); m_preHideFoldPx = m_userMarginSet ? m_userFoldPx : foldWidth(); m_gutterHidden = true; }
        updateLineMargin(true);
    });
    connect(m_grip, &MarginGrip::dragged, this, [this](int parentX) { m_pendingEdgeX = parentX - m_ed->viewport()->x(); m_hasPendingEdge = true; });
}

void MainWindow::positionGrip()
{
    if (!m_grip || m_draggingGrip) return;
    int edge = 0;
    for (int m = 0; m < 3; ++m) edge += int(sci(SCI_GETMARGINWIDTHN, m));
    m_grip->setEdge(m_ed->viewport()->x() + edge, m_ed->viewport()->y(), m_ed->viewport()->height());
}

bool MainWindow::eventFilter(QObject *o, QEvent *e)
{
    if (m_ed && (o == m_ed || o == m_ed->viewport()) && e->type() == QEvent::Resize) positionGrip();
    return QMainWindow::eventFilter(o, e);
}

static intptr_t bgr(const QColor &c) { return c.red() | (c.green() << 8) | (c.blue() << 16); }
static intptr_t bgr(unsigned rgb)     { return ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16); }

void MainWindow::applyStyles()
{
    if (!m_ed) return;
    const QPalette pal = palette();
    const QColor fg = m_theme.editorForeground, bg = m_theme.editorBackground;

    // Default style first, then CLEARALL propagates it to every other style
    const QByteArray fam = m_cfg.fontFamily.toUtf8();
    sci(SCI_STYLESETFONT, STYLE_DEFAULT, reinterpret_cast<intptr_t>(fam.constData()));
    sci(SCI_STYLESETSIZE, STYLE_DEFAULT, m_cfg.fontSize);
    sci(SCI_STYLESETFORE, STYLE_DEFAULT, bgr(fg));
    sci(SCI_STYLESETBACK, STYLE_DEFAULT, bgr(bg));
    sci(SCI_SETCARETFORE, bgr(fg));
    sci(SCI_STYLECLEARALL);

    { const QByteArray gfam = m_cfg.gutterFontFamily.toUtf8();
      sci(SCI_STYLESETFONT, STYLE_LINENUMBER, reinterpret_cast<intptr_t>(gfam.constData()));
      sci(SCI_STYLESETSIZE, STYLE_LINENUMBER, m_cfg.gutterFontSize); }
    if (m_lastGutterFontSize > 0 && m_lastGutterFontSize != m_cfg.gutterFontSize) {
        const double f = double(m_cfg.gutterFontSize) / double(m_lastGutterFontSize);
        m_userMarginPx = qBound(0, qRound(m_userMarginPx * f), 400);
        m_userFoldPx = qBound(0, qRound(m_userFoldPx * f), 96);
        m_preHideMarginPx = qBound(0, qRound(m_preHideMarginPx * f), 400);
        m_preHideFoldPx = qBound(0, qRound(m_preHideFoldPx * f), 96);
    }
    m_lastGutterFontSize = m_cfg.gutterFontSize;
    // Line number margin
    sci(SCI_STYLESETFORE, STYLE_LINENUMBER, bgr(m_theme.lineNumber));
    sci(SCI_STYLESETBACK, STYLE_LINENUMBER, bgr(m_theme.lineNumberBackground));
    sci(SCI_SETCARETFORE, bgr(m_theme.caret));
    sci(SCI_SETSELBACK, 1, bgr(m_theme.selection));
    sci(SCI_SETSELFORE, 1, bgr(m_theme.selectionText));
    // Caret line: a translucent tint, NOT an opaque block. The old code
    // used alpha 255 with a near-black background, so the line you were
    // typing on was painted solid and the text vanished into it.
    // Alpha ~60 over the editor background is the VS Code-style subtle
    // highlight: you can see where the caret is and still read the text.
    sci(SCI_SETCARETLINEBACK, bgr(m_theme.alternateBase));
    sci(SCI_SETCARETLINEVISIBLE, 1);
    sci(SCI_SETCARETLINEBACKALPHA, 75); // twice as transparent as 150: much less visible
    sci(SCI_SETCARETLINEFRAME, 0);

    // Fold strip: [+]/[-] boxes filled with the editor background, outline/lines in grey
    const intptr_t lineCol = bgr(m_theme.fold);
    for (int m = SC_MARKNUM_FOLDEREND; m <= SC_MARKNUM_FOLDEROPEN; ++m) {
        sci(SCI_MARKERSETFORE, m, bgr(bg));
        sci(SCI_MARKERSETBACK, m, lineCol);
        sci(SCI_MARKERSETBACKSELECTED, m, bgr(m_theme.highlight));
    }
    sci(SCI_SETFOLDMARGINCOLOUR, 1, bgr(m_theme.foldBackground));
    sci(SCI_SETFOLDMARGINHICOLOUR, 1, bgr(m_theme.foldBackground));
    sci(SCI_STYLESETFORE, STYLE_FOLDDISPLAYTEXT, lineCol);

    // Language colours
    if (m_lang) {
        for (int i = 0; i < m_lang->nStyles; ++i) {
            const auto &sm = m_lang->styles[i];
            sci(SCI_STYLESETFORE, sm.style, bgr(m_theme.syntax[sm.cat]));
            if (sm.cat == Languages::Comment) sci(SCI_STYLESETITALIC, sm.style, 1);
            // Tokyo Night: keywords bold, upright. Catppuccin/Geany: keywords
            // and builtins (Special) italic, not bold.
            if (sm.cat == Languages::Keyword) {
                sci(SCI_STYLESETBOLD, sm.style, m_theme.italicKeywords ? 0 : 1);
                sci(SCI_STYLESETITALIC, sm.style, m_theme.italicKeywords ? 1 : 0);
            }
            if (sm.cat == Languages::Heading) sci(SCI_STYLESETBOLD, sm.style, 1);
            if (sm.cat == Languages::Special) sci(SCI_STYLESETITALIC, sm.style, m_theme.italicKeywords ? 1 : 0);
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
        for (int i = 0; i < 9; ++i)
            if (m_lang->keywords[i])
                sci(SCI_SETKEYWORDS, i, reinterpret_cast<intptr_t>(m_lang->keywords[i]));

    // Enable code folding in the lexer (braces for C-like, indentation for Python, tags for markup)
    static const char *const kProps[][2] = {{"fold", "1"}, {"fold.compact", "0"}, {"fold.comment", "1"}, {"fold.html", "1"}};
    for (const auto &kv : kProps)
        sci(SCI_SETPROPERTY, reinterpret_cast<uintptr_t>(kv[0]), reinterpret_cast<intptr_t>(kv[1]));
    updateLineMargin(true);                            // fold strip only when there is something to fold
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

int MainWindow::numberWidthNeeded() const
{
    int digits = 3;
    for (intptr_t n = sci(SCI_GETLINECOUNT); n >= 1000; n /= 10) ++digits;
    const std::string probe(size_t(digits) + 1, '9');          // one extra digit of padding
    return int(sci(SCI_TEXTWIDTH, STYLE_LINENUMBER, reinterpret_cast<intptr_t>(probe.c_str())));
}

void MainWindow::updateLineMargin(bool force)
{
    if (!m_ed) return;
    const int needed = numberWidthNeeded();
    if (!force && needed == m_lastNeeded) return;
    m_lastNeeded = needed;
    const int numW  = m_gutterHidden ? 0 : (m_userMarginSet ? m_userMarginPx : std::max(needed, m_userMarginPx));   // dragged width wins outright: thin widths clip the numbers, as asked
    const int foldW = (m_lang && !m_gutterHidden) ? (m_userMarginSet ? m_userFoldPx : foldWidth()) : 0;
    if (int(sci(SCI_GETMARGINWIDTHN, 0)) != numW) sci(SCI_SETMARGINWIDTHN, 0, numW);
    if (int(sci(SCI_GETMARGINWIDTHN, 2)) != foldW) sci(SCI_SETMARGINWIDTHN, 2, foldW);
    positionGrip();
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
    hideResults();
    setLanguageFor(QString());
    updateLineMargin();
    updateTitle();
}

// Hidden files/folders ALWAYS shown. Stack dialog on purpose: a heap dialog
// deleted on close would be a use-after-free after exec() returns.
static void setupHiddenFileDialog(QFileDialog &dlg, const QString &title, const QString &startPath, QFileDialog::FileMode mode)
{
    dlg.setWindowTitle(title);
    dlg.setDirectory(startPath);
    dlg.setOption(QFileDialog::DontUseNativeDialog);
    dlg.setFileMode(mode);
    dlg.setFilter(QDir::Files | QDir::AllDirs | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    dlg.setViewMode(QFileDialog::Detail);
}
void MainWindow::openFile()
{
    if (!m_ed || !maybeSave()) return;
    QFileDialog dlg(this);
    setupHiddenFileDialog(dlg, tr("Open"), m_path.isEmpty() ? QDir::homePath() : QFileInfo(m_path).absolutePath(), QFileDialog::ExistingFile);
    if (dlg.exec() == QDialog::Accepted && !dlg.selectedFiles().isEmpty()) openPath(dlg.selectedFiles().constFirst());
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
    hideResults();
    setLanguageFor(path, data.size());
    updateLineMargin();
    updateTitle();
    return true;
}

bool MainWindow::save()   { return m_path.isEmpty() ? saveAs() : saveTo(m_path); }

bool MainWindow::saveAs()
{
    QFileDialog dlg(this);
    setupHiddenFileDialog(dlg, tr("Save As"), m_path.isEmpty() ? QDir::homePath() : m_path, QFileDialog::AnyFile);
    dlg.setAcceptMode(QFileDialog::AcceptSave);
    if (dlg.exec() != QDialog::Accepted || dlg.selectedFiles().isEmpty()) return false;
    return saveTo(dlg.selectedFiles().constFirst());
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
    const int oldDefault = m_cfg.gutterDefaultWidth;
    dlg.apply(m_cfg);
    m_cfg.save();
    applyTheme();
    applyStyles();
    applyMenuFont();
    applySearchFont();
    if (m_cfg.gutterDefaultWidth != oldDefault) { applyGutterDefaultWidth(); updateLineMargin(true); }
}

// ---------------------------------------------------------------------------------------------
// Search
// ---------------------------------------------------------------------------------------------
static QString unescapeSeq(const QString &s)       // \n \r \t \\ \xHH \uHHHH
{
    QString out;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c != QLatin1Char('\\') || i + 1 >= s.size()) { out += c; continue; }
        const QChar n = s.at(++i);
        switch (n.unicode()) {
        case 'n':  out += QLatin1Char('\n'); break;
        case 'r':  out += QLatin1Char('\r'); break;
        case 't':  out += QLatin1Char('\t'); break;
        case '\\': out += QLatin1Char('\\'); break;
        case 'x': case 'u': {
            const int digits = n == QLatin1Char('x') ? 2 : 4;
            const QString hex = s.mid(i + 1, digits);
            bool ok = false;
            const uint v = hex.toUInt(&ok, 16);
            if (ok && hex.size() == digits) { out += QChar(v); i += digits; }
            else { out += QLatin1Char('\\'); out += n; }
            break;
        }
        default: out += QLatin1Char('\\'); out += n;
        }
    }
    return out;
}
static QByteArray searchPattern(const SearchOptions &o)
{
    return (o.escapes && !o.regex ? unescapeSeq(o.text) : o.text).toUtf8();
}
static int searchFlags(const SearchOptions &o)
{
    int f = 0;
    if (o.matchCase) f |= SCFIND_MATCHCASE;
    if (o.wholeWord) f |= SCFIND_WHOLEWORD;
    if (o.wordStart) f |= SCFIND_WORDSTART;
    if (o.regex)     f |= SCFIND_REGEXP | SCFIND_CXX11REGEX;
    return f;
}

void MainWindow::showFind()
{
    if (!m_ed) return;
    if (!m_findDlg) {
        m_findDlg = new SearchDialog(this);
        connect(m_findDlg, &SearchDialog::findNext,       this, [this]{ findStep(true); });
        connect(m_findDlg, &SearchDialog::findPrevious,   this, [this]{ findStep(false); });
        connect(m_findDlg, &SearchDialog::findInDocument, this, &MainWindow::findInDocument);
    }
    QString seed;                                   // prefill with a short single-line selection
    const intptr_t a = sci(SCI_GETSELECTIONSTART), b = sci(SCI_GETSELECTIONEND);
    if (b > a && b - a <= 200) {
        QByteArray buf(int(b - a) + 1, '\0');
        sci(SCI_GETSELTEXT, 0, reinterpret_cast<intptr_t>(buf.data()));
        const QString t = QString::fromUtf8(buf.constData());
        if (!t.contains(QLatin1Char('\n')) && !t.contains(QLatin1Char('\r'))) seed = t;
    }
    m_findDlg->show();
    m_findDlg->raise();
    m_findDlg->activateWindow();
    m_findDlg->focusSearch(seed);
}

void MainWindow::selectMatch(intptr_t start, intptr_t end)
{
    sci(SCI_ENSUREVISIBLE, sci(SCI_LINEFROMPOSITION, start));   // unfold if hidden in a fold
    sci(SCI_SETSEL, start, end);
    sci(SCI_SCROLLCARET);
}

void MainWindow::findStep(bool forward)
{
    if (!m_ed) return;
    if (!m_findDlg || m_findDlg->options().text.isEmpty()) { showFind(); return; }
    const SearchOptions o = m_findDlg->options();
    const QByteArray pat = searchPattern(o);
    sci(SCI_SETSEARCHFLAGS, searchFlags(o));
    const intptr_t len = sci(SCI_GETLENGTH);
    const intptr_t from = forward ? sci(SCI_GETSELECTIONEND) : sci(SCI_GETSELECTIONSTART);
    const auto run = [&](intptr_t s, intptr_t e) {
        sci(SCI_SETTARGETRANGE, s, e);                       // start > end searches backwards
        return sci(SCI_SEARCHINTARGET, uintptr_t(pat.size()), reinterpret_cast<intptr_t>(pat.constData()));
    };
    intptr_t r = run(from, forward ? len : 0);
    if (r >= 0 && forward && sci(SCI_GETTARGETEND) == sci(SCI_GETTARGETSTART)
            && sci(SCI_GETTARGETSTART) == from && from < len)
        r = run(from + 1, len);                              // don't get stuck on an empty regex match
    if (r == -1) r = run(forward ? 0 : len, forward ? len : 0);   // wrap around
    if (r < 0) { QApplication::beep(); return; }
    selectMatch(sci(SCI_GETTARGETSTART), sci(SCI_GETTARGETEND));
}

void MainWindow::findInDocument()
{
    if (!m_ed || !m_findDlg) return;
    const SearchOptions o = m_findDlg->options();
    if (o.text.isEmpty()) return;
    const QByteArray pat = searchPattern(o);
    sci(SCI_SETSEARCHFLAGS, searchFlags(o));

    constexpr int kMaxHits = 20000;
    constexpr int kMaxChars = 300;
    const intptr_t len = sci(SCI_GETLENGTH), lineCount = sci(SCI_GETLINECOUNT);
    QVector<SearchHit> hits;
    bool truncated = false, bad = false;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (intptr_t pos = 0; pos <= len; ) {
        sci(SCI_SETTARGETRANGE, pos, len);
        const intptr_t r = sci(SCI_SEARCHINTARGET, uintptr_t(pat.size()), reinterpret_cast<intptr_t>(pat.constData()));
        if (r == -2) { bad = true; break; }
        if (r < 0) break;
        const intptr_t s = sci(SCI_GETTARGETSTART), e = sci(SCI_GETTARGETEND);
        const intptr_t line = sci(SCI_LINEFROMPOSITION, s);
        if (hits.size() >= kMaxHits) { truncated = true; break; }

        const intptr_t ls = sci(SCI_POSITIONFROMLINE, line);
        QByteArray buf(int(sci(SCI_LINELENGTH, line)) + 1, '\0');
        sci(SCI_GETLINE, line, reinterpret_cast<intptr_t>(buf.data()));
        QString text = QString::fromUtf8(buf.constData()).trimmed();
        if (text.size() > kMaxChars) text = text.left(kMaxChars) + QChar(0x2026);
        SearchHit h;
        h.line = int(line); h.col = int(s - ls); h.len = int(e - s); h.text = text;
        hits.append(h);

        if (line + 1 >= lineCount) break;                    // one row per line: jump to the next line
        pos = std::max(e, sci(SCI_POSITIONFROMLINE, line + 1));
    }
    QApplication::restoreOverrideCursor();

    if (!m_results) {
        m_results = new SearchResultsPanel(m_split);
        m_results->hide();
        m_split->addWidget(m_results);
        m_split->setStretchFactor(1, 0);
        connect(m_results, &SearchResultsPanel::closeRequested, this, [this]{ hideResults(); if (m_ed) m_ed->setFocus(); });
        connect(m_results, &SearchResultsPanel::resultChosen, this, [this](int line, int col, int n){
            if (!m_ed || line >= sci(SCI_GETLINECOUNT)) return;
            const intptr_t s = std::min<intptr_t>(sci(SCI_POSITIONFROMLINE, line) + col, sci(SCI_GETLENGTH));
            selectMatch(s, std::min<intptr_t>(s + n, sci(SCI_GETLENGTH)));
            m_ed->setFocus();
        });
        applySearchFont();
    }
    m_results->setResults(o.text, hits, truncated, bad);
    if (m_results->isHidden()) {                             // bottom third of the window
        m_results->show();
        const int h = m_split->height();
        m_split->setSizes({ h - h / 3, h / 3 });
    }
}

void MainWindow::applySearchFont()
{
    if (!m_results) return;
    QFont f(m_cfg.searchFontFamily);
    f.setPointSize(m_cfg.searchFontSize);
    m_results->setResultFont(f);
}

void MainWindow::hideResults()
{
    if (m_results) m_results->hide();
}

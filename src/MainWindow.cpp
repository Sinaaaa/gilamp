#include "MainWindow.h"
#include "PreferencesDialog.h"
#include "Languages.h"
#include "Theme.h"
#include <QApplication>
#include "MarginGrip.h"
#include "Search.h"
#include "FilePicker.h"
#include "FileHistory.h"
#include <QContextMenuEvent>
#include <QFontMetrics>
#include <QMenu>
#include <QClipboard>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <cstring>

#include <QAction>
#include <QCloseEvent>
#include <QFile>
#include <QDir>
#include <QPointer>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QIcon>
#include <QThread>
#include <QWindow>
#include <atomic>
#include <memory>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPalette>
#include <QResizeEvent>
#include <QFrame>
#include <QScrollBar>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QSplitter>
#include <QSaveFile>
#include <QCursor>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <string>

#include "ILexer.h"
#include "ILoader.h"
#include "Lexilla.h"
#include "SciLexer.h"
#include "Scintilla.h"
#include "ScintillaEditBase.h"

// Scintilla's paste first deletes the selection and then inserts the clipboard, so with an EMPTY clipboard
// it would just delete the selected text. Every paste path checks this first.
static bool clipboardHasText()
{
    const QMimeData *md = QGuiApplication::clipboard()->mimeData();
    return md && md->hasText() && !md->text().isEmpty();
}

MainWindow::MainWindow(const QString &initialFile)
    : m_initialFile(initialFile)
{
    resize(900, 650);

    // Config + theme + palette BEFORE any widget exists and before the first show: the very first frame
    // is already in its final colours, and Qt never has to re-polish live widgets for a palette change
    // that used to happen right after the window appeared. (Both are tiny INI reads.)
    m_cfg.load();                                   // creates gilamp.conf if missing
    applyTheme();

    // --- Menus (cheap; built before first show). Actions no-op until editor exists. ---
    QMenu *file = menuBar()->addMenu(tr("File"));
    file->addAction(tr("New"),        QKeySequence::New,    this, &MainWindow::newFile);
    file->addAction(tr("Open..."),    QKeySequence::Open,   this, &MainWindow::openFile);
    m_saveAct = file->addAction(tr("Save"), QKeySequence::Save, this, &MainWindow::save);
    file->addAction(tr("Save As..."), QKeySequence::SaveAs, this, &MainWindow::saveAs);
    file->addAction(tr("Quit"),       QKeySequence::Quit,   this, &QWidget::close);

    QMenu *edit = menuBar()->addMenu(tr("Edit"));
    edit->addAction(tr("Undo"),       QKeySequence::Undo,      this, [this]{ if (m_ed) sci(SCI_UNDO); });
    edit->addAction(tr("Redo"),       QKeySequence::Redo,      this, [this]{ if (m_ed) sci(SCI_REDO); });
    edit->addAction(tr("Cut"),        QKeySequence::Cut,       this, [this]{ if (m_ed) sci(SCI_CUT); });
    edit->addAction(tr("Copy"),       QKeySequence::Copy,      this, [this]{ if (m_ed) sci(SCI_COPY); });
    edit->addAction(tr("Paste"),      QKeySequence::Paste,     this, [this]{ if (m_ed && clipboardHasText()) sci(SCI_PASTE); });
    edit->addAction(tr("Select All"), QKeySequence::SelectAll, this, [this]{ if (m_ed) sci(SCI_SELECTALL); });
    edit->addAction(tr("Delete Word Before Cursor"), QKeySequence(Qt::CTRL | Qt::Key_K), this,
                    [this]{ if (m_ed) sci(SCI_DELWORDLEFT); });
    edit->addSeparator();
    edit->addAction(tr("Toggle Line Commentation"), QKeySequence(Qt::CTRL | Qt::Key_E), this, [this]{ editComment(2); });
    edit->addSeparator();
    edit->addAction(tr("Preferences..."), QKeySequence::Preferences, this, &MainWindow::preferences);

    QMenu *view = menuBar()->addMenu(tr("View"));
    m_wrapAct = view->addAction(QString());
    connect(m_wrapAct, &QAction::triggered, this, [this]{ m_wrap = !m_wrap; m_wrapUserSet = true; applyView(); });
    m_guideAct = view->addAction(QString());
    connect(m_guideAct, &QAction::triggered, this, [this]{ m_guides = !m_guides; applyView(); });
    applyView();    // sets the two menu texts (no editor yet: nothing else happens)

    QMenu *search = menuBar()->addMenu(tr("Search"));
    search->addAction(tr("Find..."),        QKeySequence::Find,         this, &MainWindow::showFind);
    search->addAction(tr("Find Next"),      QKeySequence::FindNext,     this, [this]{ findStep(true); });
    search->addAction(tr("Find Previous"),  QKeySequence::FindPrevious, this, [this]{ findStep(false); });
    search->addAction(tr("Replace..."),     QKeySequence(Qt::CTRL | Qt::Key_H), this, &MainWindow::showReplace);

    QMenu *history = menuBar()->addMenu(tr("History"));
    m_fileHistMenu   = history->addMenu(tr("File History >"));
    m_searchHistMenu = history->addMenu(tr("Search History >"));
    m_fileHistMenu->setToolTipsVisible(true);
    m_searchHistMenu->setToolTipsVisible(true);
    // Rebuilt every time the History menu opens (the file list may have been changed by another GiLamp process).
    connect(history, &QMenu::aboutToShow, this, [this]{ fillFileHistory(m_fileHistMenu); fillSearchHistory(m_searchHistMenu); });

    // Central area: banners on top, then the editor/results splitter.
    auto *central = new QWidget(this);
    auto *vlay = new QVBoxLayout(central);
    vlay->setContentsMargins(0, 0, 0, 0);
    vlay->setSpacing(0);

    // Persistent stale banner: STAYS in the layout, keeps pushing text down. Unchanged.
    m_staleBanner = new QLabel(tr("Read Only Mode!"), central);
    m_staleBanner->setAlignment(Qt::AlignCenter);
    m_staleBanner->setAutoFillBackground(true);
    m_staleBanner->hide();
    vlay->addWidget(m_staleBanner);

    // Transient toast: floating overlay, NOT in the layout, so it never pushes text down.
    m_toast = new QLabel(central);
    m_toast->setAlignment(Qt::AlignCenter);
    m_toast->setAutoFillBackground(true);
    m_toast->setAttribute(Qt::WA_TransparentForMouseEvents); // clicks pass through to the editor
    m_toast->hide();
    // Deliberately NOT added to vlay.

    m_toastTimer = new QTimer(this);
    m_toastTimer->setSingleShot(true);
    connect(m_toastTimer, &QTimer::timeout, m_toast, &QLabel::hide);

    m_split = new QSplitter(Qt::Vertical, central);
    m_split->setChildrenCollapsible(false);
    m_split->setHandleWidth(3);
    vlay->addWidget(m_split, 1);

    setCentralWidget(central);

    // Permanent app-wide filter: the edge-scrollbar grab must see presses/moves
    // whose receiver is NOT the scrollbar. At x == window width Qt Widgets
    // falls back to the top-level/central widget, so a filter installed only
    // on the bar/editor/viewport never runs for the absolute edge pixel.
    // eventFilter() geometry-gates this to this window's right-edge strip.
    qApp->installEventFilter(this);

    // m_watcher is created lazily in watchCurrentPath(): no inotify instance until a file is actually open.

    applyMenuFont();    // menu stylesheet + font: needs the menus above, part of the first frame's look
    updateTitle();

    // The editor is NOT built from here: a timer is ready on the very first loop iteration, long before the
    // window system has exposed the window, so initEditor() (and the file load) ran while nothing was visible.
    // showEvent() arms a wait for the real Expose event instead (see startEditorInit()).
}

void MainWindow::showEvent(QShowEvent *e)
{
    QMainWindow::showEvent(e);
    if (m_initArmed) return;
    m_initArmed = true;
    if (QWindow *w = windowHandle()) w->installEventFilter(this);   // eventFilter(): first Expose -> startEditorInit()
    // Safety net if no Expose ever arrives (started minimized, odd platform): still build the editor, just later.
    QTimer::singleShot(1000, this, &MainWindow::startEditorInit);
}

void MainWindow::startEditorInit()
{
    if (m_initStarted) return;
    m_initStarted = true;
    if (QWindow *w = windowHandle()) w->removeEventFilter(this);
    // Qt only hands a painted frame to the X server / Wayland compositor when the event loop goes idle. The work
    // below blocks the loop, so without this the frame sat in Qt's output queue and the user saw the bare
    // window-manager frame until the work was done (hit on awesomeWM/Xorg and qtile/Wayland).
    //  1st sync: let a tiling WM's resize/expose land, so the frame is painted at its FINAL size
    //  repaint:  paint the whole window synchronously
    //  2nd sync: push that frame out to the display server now
    QGuiApplication::sync();
    repaint();
    QGuiApplication::sync();
    QTimer::singleShot(0, this, &MainWindow::initEditor);
}

void MainWindow::initEditor()
{
    // (config, theme and menu styling were already applied in the constructor, before the first show)
    // The icon-theme lookup (index.theme parsing, directory scans) used to run in main() before the window
    // existed; it is only needed once the window is up.
    {
        const QIcon ic = QIcon::fromTheme(QStringLiteral("gilamp"));   // installed to the hicolor icon theme
        QApplication::setWindowIcon(ic);
        setWindowIcon(ic);
    }

    m_ed = new ScintillaEditBase(this);
    // Default QAbstractScrollArea frame is 1px; on Sway/qtile (and some other
    // Wayland compositors) that pixel sits at the screen edge in maximized/
    // fullscreen and is not part of the scrollbar's hit area, so edge-drag
    // muscle memory fails. X11 and other compositors often still grab through
    // it. NoFrame puts the scrollbar flush with the surface edge.
    m_ed->setFrameShape(QFrame::NoFrame);
    m_split->addWidget(m_ed);
    m_split->setStretchFactor(0, 1);

    sci(SCI_SETCODEPAGE, SC_CP_UTF8);
    sci(SCI_USEPOPUP, SC_POPUP_NEVER);   // right-click menu is built in showEditorMenu()
    // Tab key inserts SPACES up to the next indent stop (the indentation guides), never a tab character,
    // so Python never sees mixed tabs and spaces. Stops every 4 columns: 4, 8, 12, ... for deeper nesting.
    sci(SCI_SETUSETABS, 0);
    sci(SCI_SETTABWIDTH, 4);
    sci(SCI_SETINDENT, 0);               // 0 = indent step equals the tab width
    sci(SCI_SETTABINDENTS, 1);           // Tab inside leading whitespace jumps to the next stop
    sci(SCI_SETBACKSPACEUNINDENTS, 1);   // Backspace in leading whitespace removes a whole stop, not one space
    setupMargins();
    applyStyles();
    updateLineMargin(true);
    m_rbTimer = new QTimer(this);
    m_rbTimer->setTimerType(Qt::PreciseTimer);
    m_rbTimer->setInterval(16);
    connect(m_rbTimer, &QTimer::timeout, this, &MainWindow::rubberTick);
    connect(m_ed, &ScintillaEditBase::savePointChanged, this, [this](bool){ updateTitle(); });
    connect(m_ed, &ScintillaEditBase::linesAdded, this, [this]{ updateLineMargin(); });
    m_ed->setFocus();

    if (!m_initialFile.isEmpty()) {
        if (QFileInfo::exists(m_initialFile)) {
            startLoad(m_initialFile, true);       // threaded: the window stays responsive while a big file loads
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
    m_theme = Theme::load(m_cfg.theme);
    if (m_cfg.hotSwap) m_theme.hotSwapGreenPurple();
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

    // Refresh banners if currently visible.
    if (m_externallyModified)
        setExternallyModified(true);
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
    // palette so light/dark themes still work.
    QString css = QStringLiteral(
        "QMenuBar { background: %1; color: %6; padding: 0px; margin: 0px; border: none; }"
        "QMenuBar::item { padding: %7px %8px %7px %8px; margin: 0px; background: transparent; }"
        "QMenuBar::item:selected, QMenuBar::item:pressed { background: %3; color: %4; }"
        "QMenu { background: %1; color: %2; padding: 0px; margin: 0px; border: 1px solid %5; }"
        "QMenu::item { padding: %7px %8px %7px %8px; margin: 0px; background: transparent; }"
        "QMenu::item:selected { background: %3; color: %4; }"
        "QMenu::icon { width: 0px; height: 0px; }"
        "QMenu::indicator { width: 0px; height: 0px; left: 0px; }"
        "QMenu::right-arrow { image: none; width: 0px; height: 0px; }"     // submenu entries carry a literal '>' in their text instead
        "QMenu::separator { height: 0px; margin: 0px; background: transparent; }")
        .arg(m_theme.window.name(), m_theme.windowText.name(), m_theme.highlight.name(),
             m_theme.highlightedText.name(), m_theme.mid.name(),
             m_theme.syntax[Languages::Comment].name())
        .arg(m_cfg.menuMarginV).arg(m_cfg.menuMarginH);      // %7 vertical, %8 horizontal (Preferences > Menu)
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
    // A plain click on the grip (no drag) puts the caret at the start of the clicked line:
    // the grip covers the first pixels of the text, which made column 0 hard to hit.
    connect(m_grip, &MarginGrip::clicked, this, [this](int y) {
        m_ed->setFocus();
        int edge = 0;
        for (int m = 0; m < 3; ++m) edge += int(sci(SCI_GETMARGINWIDTHN, m));
        const intptr_t end = sci(SCI_GETLENGTH);
        if (y >= sci(SCI_POINTYFROMPOSITION, 0, end) + sci(SCI_TEXTHEIGHT, sci(SCI_LINEFROMPOSITION, end))) return;   // below the last line
        const intptr_t hit = sci(SCI_POSITIONFROMPOINT, edge + 2, y);
        sci(SCI_GOTOPOS, sci(SCI_POSITIONFROMLINE, sci(SCI_LINEFROMPOSITION, hit)));
    });
    connect(m_grip, &MarginGrip::dragged, this, [this](int parentX) { m_pendingEdgeX = parentX - m_ed->viewport()->x(); m_hasPendingEdge = true; });
}

void MainWindow::positionGrip()
{
    syncHScrollInset();
    if (!m_grip || m_draggingGrip) return;
    int edge = 0;
    for (int m = 0; m < 3; ++m) edge += int(sci(SCI_GETMARGINWIDTHN, m));
    m_grip->setEdge(m_ed->viewport()->x() + edge, m_ed->viewport()->y(), m_ed->viewport()->height());
}

bool MainWindow::eventFilter(QObject *o, QEvent *e)
{
    if (!m_initStarted && e->type() == QEvent::Expose && o == windowHandle() && windowHandle()->isExposed()) {
        QTimer::singleShot(0, this, &MainWindow::startEditorInit);   // after this Expose has been handled (= window painted)
        return false;
    }

    // Ctrl+V / Shift+Insert straight to Scintilla (not through the Edit menu): same empty-clipboard rule
    if (m_ed && o == m_ed && e->type() == QEvent::KeyPress
            && static_cast<QKeyEvent *>(e)->matches(QKeySequence::Paste) && !clipboardHasText())
        return true;
    if (m_ed && e->type() == QEvent::ContextMenu && (o == m_ed || o == m_ed->viewport())) {
        showEditorMenu(static_cast<QContextMenuEvent *>(e));
        return true;
    }
    if (m_ed && (o == m_ed || o == m_ed->viewport()) && e->type() == QEvent::Resize) positionGrip();
    if (m_ed && o == m_ed->viewport()) {
        switch (e->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick: {
            const auto *me = static_cast<QMouseEvent *>(e);
            int margins = 0;                                   // presses on the gutter keep Scintilla's line-select behaviour
            for (int m = 0; m < 3; ++m) margins += int(sci(SCI_GETMARGINWIDTHN, m));
            m_rbDown = me->button() == Qt::LeftButton && me->position().x() >= margins;
            break;
        }
        case QEvent::MouseMove: {
            const auto *me = static_cast<QMouseEvent *>(e);
            if (!m_rbDown || !(me->buttons() & Qt::LeftButton)) break;
            const int y = int(me->position().y());
            if (y < 0 || y >= m_ed->viewport()->height()) {    // dragging beyond the top/bottom edge
                if (!m_rbScrolling) {
                    m_rbScrolling = true; m_rbAccum = 0; m_rbLastT = 0;
                    m_rbClock.start();
                    m_rbTimer->start();
                }
                return true;    // swallow: Scintilla's own autoscroll depends on mouse distance and moves in whole-line jumps
            }
            if (m_rbScrolling) rubberStop();                   // back inside: Scintilla drives the selection again
            break;
        }
        case QEvent::MouseButtonRelease:
            rubberStop(); m_rbDown = false;
            break;
        default: break;
        }
    }

    // --- Edge scrollbar grab (Fitts's law) --------------------------------------
    // Debug showed: at the last *inside* pixel (x=width-1) events reach QScrollBar
    // fine. Muscle memory still aims at the absolute screen edge, and stylesheet
    // handle margins can make only the middle columns of the 12px bar start a
    // drag. Jerry-rig: any left-press on the vertical bar, OR on the editor/
    // viewport within 3px of the window's right edge, starts a thumb drag.
    // During the drag we track QCursor::pos() so it keeps working if the
    // pointer slips 1px outside the surface.
    if (m_ed) {
        QScrollBar *sb = m_ed->verticalScrollBar();
        const bool onBar = sb && (o == sb);
        // Handle hover from geometry, not native :hover. Native stylesheet
        // hover needs the pointer delivered to the bar and hit-testing
        // inside the handle rect; at x == width() / y == height() neither
        // holds, and the handle margins shrink the rect further, so hover
        // flickered or stuck depending on tile geometry and leave/move
        // ordering. Here the grab area is the hover area: full bar width /
        // height, up to 2px past the outer edge, along the handle's span.
        // Driven through an edgeHover dynamic property, repainted only on
        // transitions, so ordinary moves in the text area cost arithmetic.
        auto setEdgeHover = [](QScrollBar *bar, bool on) {
            if (!bar || bar->property("edgeHover").toBool() == on) return;
            bar->setProperty("edgeHover", on);
            bar->style()->unpolish(bar);
            bar->style()->polish(bar);
            bar->update();
        };
        auto clearEdgeHover = [this, sb, &setEdgeHover] {
            setEdgeHover(sb, false);
            setEdgeHover(m_ed->horizontalScrollBar(), false);
        };
        // App-wide filter also sees dialogs/menus/other windows: only act on
        // events for this window (a widget in it, or the QWindow itself).
        QWidget *rw = qobject_cast<QWidget *>(o);
        if (o != windowHandle() && !(rw && rw->window() == this)) {
            if (e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonPress
                    || e->type() == QEvent::ApplicationDeactivate)
                clearEdgeHover();
            return QMainWindow::eventFilter(o, e);
        }
        if (e->type() == QEvent::Leave || e->type() == QEvent::HoverLeave
                || e->type() == QEvent::WindowDeactivate) {
            clearEdgeHover();
            return QMainWindow::eventFilter(o, e);
        }
        auto handleRect = [](QScrollBar *bar, Qt::Orientation orient) {
            QStyleOptionSlider opt;
            opt.initFrom(bar);
            opt.orientation = orient;
            opt.minimum = bar->minimum();
            opt.maximum = bar->maximum();
            opt.sliderPosition = bar->sliderPosition();
            opt.sliderValue = bar->value();
            opt.pageStep = bar->pageStep();
            opt.upsideDown = bar->invertedAppearance();
            opt.rect = bar->rect();
            return bar->style()->subControlRect(QStyle::CC_ScrollBar, &opt,
                                                QStyle::SC_ScrollBarSlider, bar);
        };
        auto updateEdgeHover = [this, sb, &setEdgeHover, &handleRect](const QPointF &gp) {
            QScrollBar *hsb = m_ed->horizontalScrollBar();
            bool vHover = m_vScrollDragging;
            if (!vHover && sb && sb->isVisible()) {
                const int xInBar = int(gp.x() - sb->mapToGlobal(QPoint(0, 0)).x());
                const int yInBar = int(gp.y() - sb->mapToGlobal(QPoint(0, 0)).y());
                if (xInBar >= 0 && xInBar < sb->width() + 2
                        && yInBar >= 0 && yInBar < sb->height()) {
                    const QRect handle = handleRect(sb, Qt::Vertical);
                    vHover = yInBar >= handle.top()
                          && yInBar < handle.top() + handle.height();
                }
            }
            bool hHover = m_hScrollDragging;
            if (!hHover && hsb && hsb->isVisible()) {
                const int xInBar = int(gp.x() - hsb->mapToGlobal(QPoint(0, 0)).x());
                const int yInBar = int(gp.y() - hsb->mapToGlobal(QPoint(0, 0)).y());
                if (yInBar >= 0 && yInBar < hsb->height() + 2
                        && xInBar >= m_hInset && xInBar < hsb->width()) {
                    const QRect handle = handleRect(hsb, Qt::Horizontal);
                    hHover = xInBar >= handle.left()
                          && xInBar < handle.left() + handle.width();
                }
            }
            setEdgeHover(sb, vHover);
            setEdgeHover(hsb, hHover);
        };
        if (e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonPress)
            updateEdgeHover(static_cast<QMouseEvent *>(e)->globalPosition());

        auto startEdgeDrag = [this, sb, &setEdgeHover](int yInBar) -> bool {
            if (!sb || !sb->isVisible()) return false;
            QStyleOptionSlider opt;
            opt.initFrom(sb);
            opt.orientation = Qt::Vertical;
            opt.minimum = sb->minimum();
            opt.maximum = sb->maximum();
            opt.sliderPosition = sb->sliderPosition();
            opt.sliderValue = sb->value();
            opt.singleStep = sb->singleStep();
            opt.pageStep = sb->pageStep();
            opt.upsideDown = sb->invertedAppearance();
            opt.rect = sb->rect();
            QRect handle = sb->style()->subControlRect(QStyle::CC_ScrollBar, &opt,
                                                       QStyle::SC_ScrollBarSlider, sb);
            QRect groove = sb->style()->subControlRect(QStyle::CC_ScrollBar, &opt,
                                                       QStyle::SC_ScrollBarGroove, sb);
            if (groove.height() <= 0) groove = sb->rect();
            // Offset so the thumb doesn't jump: keep relative position inside handle
            // if we pressed on it; otherwise centre the thumb under the cursor.
            if (handle.contains(QPoint(sb->width() / 2, yInBar)))
                m_vScrollDragOffset = yInBar - handle.top();
            else
                m_vScrollDragOffset = handle.height() / 2;
            m_vScrollDragging = true;
            setEdgeHover(sb, true);
            sb->setSliderDown(true);
            // Apply immediately at press position
            const int span = qMax(1, groove.height() - handle.height());
            const int y = yInBar - m_vScrollDragOffset - groove.top();
            sb->setValue(QStyle::sliderValueFromPosition(
                sb->minimum(), sb->maximum(), y, span, opt.upsideDown));
            sb->grabMouse();
            return true;
        };

        auto driveEdgeDrag = [this, sb](const QPointF &gp) {
            if (!m_vScrollDragging || !sb) return;
            QStyleOptionSlider opt;
            opt.initFrom(sb);
            opt.orientation = Qt::Vertical;
            opt.minimum = sb->minimum();
            opt.maximum = sb->maximum();
            opt.sliderPosition = sb->sliderPosition();
            opt.sliderValue = sb->value();
            opt.pageStep = sb->pageStep();
            opt.upsideDown = sb->invertedAppearance();
            opt.rect = sb->rect();
            QRect handle = sb->style()->subControlRect(QStyle::CC_ScrollBar, &opt,
                                                       QStyle::SC_ScrollBarSlider, sb);
            QRect groove = sb->style()->subControlRect(QStyle::CC_ScrollBar, &opt,
                                                       QStyle::SC_ScrollBarGroove, sb);
            if (groove.height() <= 0) groove = sb->rect();
            // Event position, not QCursor::pos(): the latter is clamped/stale
            // at the surface boundary on Wayland, the event is authoritative.
            const int yInBar = int(gp.y() - sb->mapToGlobal(QPoint(0, 0)).y());
            const int span = qMax(1, groove.height() - handle.height());
            const int y = yInBar - m_vScrollDragOffset - groove.top();
            sb->setValue(QStyle::sliderValueFromPosition(
                sb->minimum(), sb->maximum(), y, span, opt.upsideDown));
        };

        if (e->type() == QEvent::MouseButtonPress) {
            const auto *me = static_cast<QMouseEvent *>(e);
            if (me->button() == Qt::LeftButton && sb && sb->isVisible()) {
                // Geometry, not receiver identity: at the absolute edge Qt may
                // deliver to the top-level/central/splitter instead of the bar,
                // and the event x can be == width() (just outside the surface).
                const QPointF gp = me->globalPosition();
                const double localX = gp.x() - mapToGlobal(QPoint(0, 0)).x();
                const int yInBar = int(gp.y() - sb->mapToGlobal(QPoint(0, 0)).y());
                bool fire = onBar;
                if (!fire && localX >= width() - 4 && localX < width() + 2
                        && yInBar >= 0 && yInBar < sb->height())
                    fire = true;
                if (fire) {
                    const int y = onBar ? me->pos().y() : yInBar;
                    if (startEdgeDrag(y))
                        return true;
                }
            }
        } else if (e->type() == QEvent::MouseMove && m_vScrollDragging) {
            const auto *me = static_cast<QMouseEvent *>(e);
            if (!(me->buttons() & Qt::LeftButton)) {   // release missed outside
                m_vScrollDragging = false;
                if (sb) { sb->setSliderDown(false); sb->releaseMouse(); }
                return false;
            }
            driveEdgeDrag(me->globalPosition());
            return true;
        } else if (e->type() == QEvent::MouseButtonRelease && m_vScrollDragging) {
            m_vScrollDragging = false;
            updateEdgeHover(static_cast<QMouseEvent *>(e)->globalPosition());
            if (sb) {
                sb->setSliderDown(false);
                sb->releaseMouse();
            }
            return true;
        }

        // --- Bottom-edge horizontal grab: same principle as the vertical bar.
        // Geometry, not receiver identity, for the strip at the bar's bottom
        // (y can be == height(), just outside the surface, delivered to the
        // top-level/central/splitter instead of the bar). The x gate starts
        // at m_hInset so bottom-left clicks under the gutter do not grab the
        // thumb, and ends at the bar's width so the bottom-right corner is
        // claimed by neither bar. The geometry strip only fires when the bar
        // is flush with the window bottom: with the results panel open the
        // bar is internal, native presses already reach it, and bottom-edge
        // clicks belong to the results panel, not this bar.
        QScrollBar *hsb = m_ed->horizontalScrollBar();
        const bool onHBar = hsb && (o == hsb);
        auto startHEdgeDrag = [this, hsb, &setEdgeHover](int xInBar) -> bool {
            if (!hsb || !hsb->isVisible()) return false;
            QStyleOptionSlider opt;
            opt.initFrom(hsb);
            opt.orientation = Qt::Horizontal;
            opt.minimum = hsb->minimum();
            opt.maximum = hsb->maximum();
            opt.sliderPosition = hsb->sliderPosition();
            opt.sliderValue = hsb->value();
            opt.singleStep = hsb->singleStep();
            opt.pageStep = hsb->pageStep();
            opt.upsideDown = hsb->invertedAppearance();
            opt.rect = hsb->rect();
            QRect handle = hsb->style()->subControlRect(QStyle::CC_ScrollBar, &opt,
                                                       QStyle::SC_ScrollBarSlider, hsb);
            QRect groove = hsb->style()->subControlRect(QStyle::CC_ScrollBar, &opt,
                                                       QStyle::SC_ScrollBarGroove, hsb);
            if (groove.width() <= 0) groove = hsb->rect();
            if (handle.contains(QPoint(xInBar, hsb->height() / 2)))
                m_hScrollDragOffset = xInBar - handle.left();
            else
                m_hScrollDragOffset = handle.width() / 2;
            m_hScrollDragging = true;
            setEdgeHover(hsb, true);
            hsb->setSliderDown(true);
            const int span = qMax(1, groove.width() - handle.width());
            const int x = xInBar - m_hScrollDragOffset - groove.left();
            hsb->setValue(QStyle::sliderValueFromPosition(
                hsb->minimum(), hsb->maximum(), x, span, opt.upsideDown));
            hsb->grabMouse();
            return true;
        };
        auto driveHEdgeDrag = [this, hsb](const QPointF &gp) {
            if (!m_hScrollDragging || !hsb) return;
            QStyleOptionSlider opt;
            opt.initFrom(hsb);
            opt.orientation = Qt::Horizontal;
            opt.minimum = hsb->minimum();
            opt.maximum = hsb->maximum();
            opt.sliderPosition = hsb->sliderPosition();
            opt.sliderValue = hsb->value();
            opt.pageStep = hsb->pageStep();
            opt.upsideDown = hsb->invertedAppearance();
            opt.rect = hsb->rect();
            QRect handle = hsb->style()->subControlRect(QStyle::CC_ScrollBar, &opt,
                                                       QStyle::SC_ScrollBarSlider, hsb);
            QRect groove = hsb->style()->subControlRect(QStyle::CC_ScrollBar, &opt,
                                                       QStyle::SC_ScrollBarGroove, hsb);
            if (groove.width() <= 0) groove = hsb->rect();
            const int xInBar = int(gp.x() - hsb->mapToGlobal(QPoint(0, 0)).x());
            const int span = qMax(1, groove.width() - handle.width());
            const int x = xInBar - m_hScrollDragOffset - groove.left();
            hsb->setValue(QStyle::sliderValueFromPosition(
                hsb->minimum(), hsb->maximum(), x, span, opt.upsideDown));
        };
        if (e->type() == QEvent::MouseButtonPress) {
            const auto *me = static_cast<QMouseEvent *>(e);
            if (me->button() == Qt::LeftButton && hsb && hsb->isVisible()) {
                const QPointF gp = me->globalPosition();
                const int xInBar = int(gp.x() - hsb->mapToGlobal(QPoint(0, 0)).x());
                const int yInBar = int(gp.y() - hsb->mapToGlobal(QPoint(0, 0)).y());
                const int hsbBottom = int(hsb->mapToGlobal(QPoint(0, hsb->height())).y()
                                          - mapToGlobal(QPoint(0, 0)).y());
                bool fire = onHBar && xInBar >= m_hInset;
                if (!fire && hsbBottom >= height() - 2
                        && yInBar >= hsb->height() - 4 && yInBar < hsb->height() + 2
                        && xInBar >= m_hInset && xInBar < hsb->width())
                    fire = true;
                if (fire && startHEdgeDrag(xInBar))
                    return true;
            }
        } else if (e->type() == QEvent::MouseMove && m_hScrollDragging) {
            const auto *me = static_cast<QMouseEvent *>(e);
            if (!(me->buttons() & Qt::LeftButton)) {   // release missed outside
                m_hScrollDragging = false;
                if (hsb) { hsb->setSliderDown(false); hsb->releaseMouse(); }
                return false;
            }
            driveHEdgeDrag(me->globalPosition());
            return true;
        } else if (e->type() == QEvent::MouseButtonRelease && m_hScrollDragging) {
            m_hScrollDragging = false;
            updateEdgeHover(static_cast<QMouseEvent *>(e)->globalPosition());
            if (hsb) {
                hsb->setSliderDown(false);
                hsb->releaseMouse();
            }
            return true;
        }
    }

    return QMainWindow::eventFilter(o, e);
}

void MainWindow::rubberStop()
{
    m_rbScrolling = false;
    if (m_rbTimer) m_rbTimer->stop();
}

// Two speeds only: speed 1 (lines/s) until the scroll has run for 3 s, then speed 1 * multiplier.
// Mouse distance and mouse speed are ignored on purpose. Scintilla scrolls in whole lines, so
// "smooth" here means a steady, evenly paced rate (fractional lines are carried over between ticks).
void MainWindow::rubberTick()
{
    if (!m_ed || !m_rbScrolling) { rubberStop(); return; }
    if (!(QGuiApplication::mouseButtons() & Qt::LeftButton)) { rubberStop(); m_rbDown = false; return; }
    QWidget *vp = m_ed->viewport();
    const QPoint p = vp->mapFromGlobal(QCursor::pos());
    if (p.y() >= 0 && p.y() < vp->height()) { rubberStop(); return; }
    const int dir = p.y() < 0 ? -1 : 1;

    const double t = m_rbClock.elapsed() / 1000.0;
    const double dt = std::min(t - m_rbLastT, 0.1);            // a stalled UI must not cause a big jump
    m_rbLastT = t;
    const double speed = t < 3.0 ? m_cfg.rubberSpeed : m_cfg.rubberSpeed * m_cfg.rubberMultiplier;
    m_rbAccum += dir * speed * dt;
    const int whole = int(m_rbAccum);                          // truncates toward zero
    if (whole != 0) { m_rbAccum -= whole; sci(SCI_LINESCROLL, 0, whole); }

    // keep the selection end on the edge line, under the mouse's x
    const int x = std::clamp(p.x(), 0, std::max(0, vp->width() - 1));
    const int y = dir < 0 ? 0 : std::max(0, vp->height() - 1);
    const intptr_t pos = sci(SCI_POSITIONFROMPOINT, x, y);
    if (pos != sci(SCI_GETCURRENTPOS)) sci(SCI_SETCURRENTPOS, pos);   // keeps the anchor, extends the selection
}

static intptr_t bgr(const QColor &c) { return c.red() | (c.green() << 8) | (c.blue() << 16); }
static intptr_t bgr(unsigned rgb)     { return ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16); }

// Slim, flat scrollbars (Geany-like): no arrow buttons, no outline, a rounded handle coloured from
// the theme (mid, brighter on hover/drag) on a track that matches the editor background.
// Set on the scrollbar widgets themselves, so nothing else in the window is affected.
static QString scrollbarCss(const Theme &t, int hInset = 0, const QColor &track = QColor())   // hInset: left gap of the horizontal bar (the gutter); track: default = editor background
{
    // Wayland/wlroots (Sway, qtile-wayland, labwc, …) often report the cursor on the
    // absolute right/bottom screen edge as *just outside* the surface (x == width).
    // Qt then never delivers the event to the scrollbar. GTK apps handle the boundary
    // inclusively, which is why pcmanfm/sakura work under the same compositor.
    //
    // Workaround: hang the bar 2px past the outer edge with a negative margin, and
    // keep the handle flush to that outer side so the edge column is the handle.
    // (Proper fix is a wlroots build with the 1/256 closest-point patch.)
    return QStringLiteral(
        "QScrollBar:vertical { background: %1; width: 12px; margin: 0px -2px 0px 0px; border: none; padding: 0; }"
        "QScrollBar:horizontal { background: %1; height: 8px; margin: 0px 0px -2px %4px; border: none; padding: 0; }"
        "QScrollBar::handle:vertical { background: %2; border: none; border-radius: 4px; min-height: 28px; margin: 1px 0 1px 2px; }"
        "QScrollBar::handle:horizontal { background: %2; border: none; border-radius: 2px; min-width: 28px; margin: 2px 1px 0 1px; }"
        "QScrollBar::handle:hover, QScrollBar::handle:pressed { background: %3; }"
        "QScrollBar[edgeHover=\"true\"]::handle:vertical, "
        "QScrollBar[edgeHover=\"true\"]::handle:horizontal { background: %3; }"
        "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }"
        "QScrollBar::add-page, QScrollBar::sub-page { background: none; }")
        .arg((track.isValid() ? track : t.editorBackground).name(), t.mid.name(), t.midlight.name())
        .arg(hInset);
}

// The horizontal scrollbar spans the whole viewport, gutter included; the gutter never scrolls
// sideways, so the bar is inset by the total margin width and starts where the gutter's border ends.
void MainWindow::syncHScrollInset()
{
    if (!m_ed) return;
    int edge = 0;
    for (int m = 0; m < 3; ++m) edge += int(sci(SCI_GETMARGINWIDTHN, m));
    if (edge == m_hInset) return;
    m_hInset = edge;
    m_ed->horizontalScrollBar()->setStyleSheet(scrollbarCss(m_theme, m_hInset));
}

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
    sci(SCI_STYLESETFORE, STYLE_INDENTGUIDE, bgr(m_theme.fold));          // indentation guides: same grey as the fold lines
    sci(SCI_STYLESETBACK, STYLE_INDENTGUIDE, bgr(bg));
    sci(SCI_SETCARETFORE, bgr(m_theme.caret));
    sci(SCI_SETSELBACK, 1, bgr(m_theme.selection));
    sci(SCI_SETSELFORE, 1, bgr(m_theme.selectionText));
    // Caret line: the tint is blended into an opaque colour and drawn UNDER the text
    // (SC_ALPHA_NOALPHA). The old translucent overlay was painted over the glyphs and
    // dimmed them; this leaves text colours exactly as they are on other lines.
    {
        const double k = 0.40;                       // strength of the tint (was ~0.29 as an overlay)
        const QColor a = m_theme.alternateBase, b0 = m_theme.editorBackground;
        const QColor mix(qRound(b0.red()   + (a.red()   - b0.red())   * k),
                         qRound(b0.green() + (a.green() - b0.green()) * k),
                         qRound(b0.blue()  + (a.blue()  - b0.blue())  * k));
        sci(SCI_SETCARETLINEBACK, bgr(mix));
        sci(SCI_SETCARETLINEVISIBLE, 1);
        sci(SCI_SETCARETLINEBACKALPHA, SC_ALPHA_NOALPHA);
    }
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
            // bold/italic come from the theme's [Style] section per category,
            // unless the style map pins its own (markdown **bold** / *italic*)
            const int fs = sm.fs >= 0 ? sm.fs : m_theme.fontStyle[sm.cat];
            sci(SCI_STYLESETBOLD, sm.style, (fs & Languages::FsBold) ? 1 : 0);
            sci(SCI_STYLESETITALIC, sm.style, (fs & Languages::FsItalic) ? 1 : 0);
        }
    }
    const QString sbCss = scrollbarCss(m_theme);
    m_ed->verticalScrollBar()->setStyleSheet(sbCss);
    m_ed->horizontalScrollBar()->setStyleSheet(scrollbarCss(m_theme, m_hInset));
    if (m_results) m_results->setScrollStyle(sbCss);
    if (m_grip) m_grip->setBadgeColors(m_theme.mid, m_theme.midlight);   // same colours as the scrollbar handles
    installScrollEdgeGrab();
    applyView();
    updateLineMargin(true);   // font metrics changed
}

void MainWindow::applyLexer()
{
    if (!m_ed) return;
    // Per-language indentation (Languages.h: tabWidth / useTabs); plain text and unknown files get 4 spaces.
    sci(SCI_SETUSETABS, (m_lang && m_lang->useTabs) ? 1 : 0);
    sci(SCI_SETTABWIDTH, m_lang ? m_lang->tabWidth : 4);
    sci(SCI_CLEARDOCUMENTSTYLE);                       // drop stale style bytes from a previous language
    const char *name = m_lang ? m_lang->lexer : "null";
    Scintilla::ILexer5 *lx = CreateLexer(name);       // static Lexilla, cheap; only called on demand
    if (!lx) return;
    sci(SCI_SETILEXER, 0, reinterpret_cast<intptr_t>(lx));
    if (m_lang)
        for (int i = 0; i < 9; ++i)
            if (m_lang->keywords[i])
                sci(SCI_SETKEYWORDS, i, reinterpret_cast<intptr_t>(m_lang->keywords[i]));
    if (m_lang && m_lang->props) {                     // per-language lexer properties, e.g. SCSS/LESS mode
        const QList<QByteArray> pairs = QByteArray(m_lang->props).split(';');
        for (const QByteArray &p : pairs) {
            const int eq = p.indexOf('=');
            if (eq <= 0) continue;
            const QByteArray k = p.left(eq), v = p.mid(eq + 1);
            sci(SCI_SETPROPERTY, reinterpret_cast<uintptr_t>(k.constData()), reinterpret_cast<intptr_t>(v.constData()));
        }
    }

    // Enable code folding in the lexer (braces for C-like, indentation for Python, tags for markup)
    static const char *const kProps[][2] = {{"fold", "1"}, {"fold.compact", "0"}, {"fold.comment", "1"}, {"fold.html", "1"}};
    for (const auto &kv : kProps)
        sci(SCI_SETPROPERTY, reinterpret_cast<uintptr_t>(kv[0]), reinterpret_cast<intptr_t>(kv[1]));
    // SCI_CLEARDOCUMENTSTYLE above marks the whole document as "already styled". Scintilla only restyles when the
    // lexer reports a changed word list / property, which lexers without keywords or options (Makefile, Diff, ...)
    // never do, so they stayed uncoloured until the first edit. Rewind the styled position so the next paint lexes
    // from the top (lazily: only up to what is visible).
    sci(SCI_STARTSTYLING, 0, 0);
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

void MainWindow::setExternallyModified(bool on)
{
    m_externallyModified = on;
    // Hide Save completely while read-only (removes it from the File menu and disables Ctrl+S).
    if (m_saveAct)
        m_saveAct->setVisible(!on);
    if (m_staleBanner) {
        m_staleBanner->setVisible(on);
        if (on) {
            QFont f(m_cfg.fontFamily);
            f.setPointSize(qMax(12, m_cfg.fontSize * 2));
            f.setBold(true);
            m_staleBanner->setFont(f);
            QPalette pal = m_staleBanner->palette();
            const QColor err = m_theme.syntax[Languages::Error];
            pal.setColor(QPalette::WindowText, err);
            QColor bg = m_theme.window;
            bg.setRed(qMin(255, bg.red() + 40));
            bg.setGreen(qMax(0, bg.green() - 10));
            bg.setBlue(qMax(0, bg.blue() - 10));
            pal.setColor(QPalette::Window, bg);
            m_staleBanner->setPalette(pal);
        }
    }
}

void MainWindow::watchCurrentPath()
{
    if (!m_watcher) {
        if (m_path.isEmpty() || !QFileInfo::exists(m_path)) return;   // nothing to watch: don't create the watcher yet
        m_watcher = new QFileSystemWatcher(this);
        connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &MainWindow::onFileChanged);
    }
    const QStringList watched = m_watcher->files();
    if (!watched.isEmpty())
        m_watcher->removePaths(watched);
    if (!m_path.isEmpty() && QFileInfo::exists(m_path))
        m_watcher->addPath(m_path);
}

void MainWindow::onFileChanged(const QString &path)
{
    if (path != m_path) return;
    if (m_watcher && !m_watcher->files().contains(path) && QFileInfo::exists(path))
        m_watcher->addPath(path);
    if (m_ignoreNextChange) {
        m_ignoreNextChange = false;
        return;
    }
    setExternallyModified(true);
}

void MainWindow::positionToast()
{
    if (!m_toast || !m_split) return;
    // Full-width strip across the top of the editor/results area.
    // `central` already excludes the menu bar, and m_split starts
    // below the (persistent) stale banner, so this sits above the text.
    m_toast->setFixedWidth(m_split->width());
    m_toast->adjustSize();
    m_toast->move(m_split->x(), m_split->y());
}

void MainWindow::showToast(const QString &text)
{
    if (!m_toast) return;
    // Orange from the theme (Number / Constant colour — orange in Tokyo Night, peach in Catppuccin).
    const QColor orange = m_theme.syntax[Languages::Number];
    QFont f(m_cfg.fontFamily);
    f.setPointSize(qMax(12, m_cfg.fontSize * 2));
    f.setBold(true);
    m_toast->setFont(f);
    m_toast->setText(text);
    QPalette pal = m_toast->palette();
    pal.setColor(QPalette::WindowText, orange);
    QColor bg = m_theme.window;
    // Warm tint so the toast stands out against the editor background.
    bg.setRed(qMin(255, bg.red() + 30));
    bg.setGreen(qMin(255, bg.green() + 15));
    bg.setBlue(qMax(0, bg.blue() - 10));
    pal.setColor(QPalette::Window, bg);
    m_toast->setPalette(pal);
    positionToast();
    m_toast->raise();   // above the editor / results splitter
    m_toast->show();
    // Auto-hide after 500 ms. Restarting (not stacking) means a second
    // save/replace within 500 ms gets a full fresh 500 ms.
    if (m_toastTimer) m_toastTimer->start(500);
}

void MainWindow::resizeEvent(QResizeEvent *e)
{
    QMainWindow::resizeEvent(e);
    if (m_toast && m_toast->isVisible())
        positionToast();
}

// Stylesheet margins shrink the *interactive* handle even when the bar is flush with
// the window edge. On Sway/qtile the rightmost column then misses the handle hit-test
// and the press falls through as a track click (or nothing). We intercept presses on
// the vertical bar, expand the handle hit rect to the full bar width, and drive the
// slider ourselves when the expanded rect is hit.
void MainWindow::installScrollEdgeGrab()
{
    if (!m_ed) return;
    QScrollBar *vsb = m_ed->verticalScrollBar();
    if (!vsb) return;
    vsb->removeEventFilter(this);   // idempotent: applyStyles can run again on theme change
    vsb->installEventFilter(this);
    vsb->setMouseTracking(true);
    if (QScrollBar *hsb = m_ed->horizontalScrollBar())
        hsb->setMouseTracking(true);
}

// Focus policy for ALL popups in this file:
//  - Never exec() a dialog. exec() runs a local event loop that grabs
//    keyboard focus and forces activation, bypassing the window manager.
//  - Never raise() / activateWindow() / setFocus() a dialog.
//  - Create the dialog on the heap, WA_DeleteOnClose, WindowModality
//    NonModal, and show()/open() it. The window manager then decides
//    placement, stacking and focus, exactly like any other window.
//  - Because nothing blocks, every flow that used to wait on a dialog
//    now continues in a callback (see promptMaybeSave / saveAsWithCallback).
void MainWindow::promptMaybeSave(std::function<void(bool)> done)
{
    // In read-only mode the buffer is stale; do not nag about "unsaved changes".
    // m_loading: the user already answered this question (Discard/Save) when the load that is still running began.
    if (!m_ed || m_externallyModified || m_loading || !sci(SCI_GETMODIFY)) { done(true); return; }
    if (m_promptOpen) {
        // BUG THAT WAS HERE: `if (m_promptOpen) return;` dropped this
        // caller's `done` without ever calling it. Sequence that bit:
        // file 1 (mime-opened, edited) -> Open -> unsaved prompt still
        // open/unanswered (NonModal, WM decides focus, so it can sit
        // unnoticed) -> Quit -> dropped, nothing happens -> user
        // answers the Open prompt (its answer goes to the Open flow,
        // not to Quit) -> Quit again -> no prompt open, file 2
        // unmodified -> quits with no warning. Queue instead: when
        // the open prompt is answered, every pending caller gets the
        // same answer (Discard/Save means "proceed", Cancel means "stop").
        m_pendingPromptCallbacks.push_back(std::move(done));
        return;
    }
    m_promptOpen = true;
    auto *box = new QMessageBox(this);
    m_savePrompt = box;
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::NonModal);
    box->setIcon(QMessageBox::NoIcon);   // no warning triangle: text only, minimalism
    box->setWindowTitle(tr("GiLamp"));
    box->setText(tr("The document has unsaved changes."));
    // Plain text buttons, no icons: setStandardButtons() pulls the
    // 1998-era themed icons (floppy for Save, trash for Discard, X for
    // Cancel) from the icon theme. Hand-made buttons stay icon-free.
    auto *saveBtn = box->addButton(tr("Save"), QMessageBox::AcceptRole);
    auto *discardBtn = box->addButton(tr("Discard"), QMessageBox::DestructiveRole);
    auto *cancelBtn = box->addButton(tr("Cancel"), QMessageBox::RejectRole);
    // Compact: shrink the dialog's margins now the icon column is gone.
    if (auto *lay = box->layout()) lay->setContentsMargins(12, 10, 12, 10);
    // Discard is the default button (Enter). This only picks the button inside the box; there is still no
    // setFocus / activateWindow / raise on the window itself: the WM decides.
    box->setDefaultButton(discardBtn);
    // Exactly-once answer: buttonClicked and destroyed can both fire for
    // one box (button -> close -> delete). Without this guard `done`
    // could run twice and e.g. close() twice.
    auto answered = std::make_shared<bool>(false);
    // `done` is the opener's callback (e.g. Quit). It MUST be called:
    // the previous version's answer() only ran the queued callbacks
    // and never called `done`, so Discard answered nobody and the
    // window never closed.
    auto answer = [this, answered, done](bool ok){
        if (*answered) return;
        *answered = true;
        m_savePrompt = nullptr;
        m_promptOpen = false;
        auto pending = std::move(m_pendingPromptCallbacks);
        m_pendingPromptCallbacks.clear();
        // The caller that opened the prompt gets the answer first;
        // queued callers (e.g. a Quit pressed while the prompt was
        // already open) get it right after, in order.
        done(ok);
        for (auto &cb : pending) cb(ok);
    };
    connect(box, &QMessageBox::buttonClicked, this, [this, answer, saveBtn, discardBtn, cancelBtn](QAbstractButton *b){
        Q_UNUSED(cancelBtn);
        if (b == discardBtn) { answer(true); return; }
        if (b == saveBtn) {
            // Save may itself open the (non-modal) Save As dialog; only
            // answer the original question once that has finished.
            // Keep the prompt marked open until then so a second
            // Quit queues instead of opening a second prompt.
            m_promptOpen = true;
            if (m_path.isEmpty() || m_externallyModified)
                saveAsWithCallback([answer](bool ok){ answer(ok); });
            else
                answer(saveTo(m_path));
            return;
        }
        answer(false);   // Cancel
    });
    connect(box, &QMessageBox::destroyed, this, [answer]{
        answer(false);   // closed via X / window teardown: same as Cancel
    });
    box->show();   // not exec(): no focus grab, no local event loop
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_closeConfirmed) { e->accept(); return; }
    // Cannot block for the answer: ignore for now, close in the callback.
    e->ignore();
    promptMaybeSave([this](bool ok){
        if (!ok) return;
        m_closeConfirmed = true;
        // NEVER close() synchronously here: when the document is
        // unmodified, promptMaybeSave calls this callback synchronously
        // from inside closeEvent, and a re-entrant close() from inside
        // its own closeEvent is swallowed by Qt — while
        // m_closeConfirmed is already true, so the NEXT Quit then quits
        // with no prompt even if you edited in between. Defer to the
        // next event-loop turn, when no closeEvent is on the stack.
        QTimer::singleShot(0, this, [this]{ close(); });
    });
}

void MainWindow::newFile()
{
    if (!m_ed) return;
    promptMaybeSave([this](bool ok){ if (ok) doNewFile(); });
}

void MainWindow::doNewFile()
{
    cancelLoad();      // File > New while a file is still loading: drop that load, the document becomes writable again
    sci(SCI_CLEARALL);
    sci(SCI_EMPTYUNDOBUFFER);
    sci(SCI_SETSAVEPOINT);
    m_path.clear();
    hideResults();
    applyWrapDefault(QString());
    setLanguageFor(QString());
    applyView();
    setExternallyModified(false);
    watchCurrentPath();
    updateLineMargin();
    updateTitle();
}

void MainWindow::openFile()
{
    if (!m_ed) return;
    promptMaybeSave([this](bool ok){ if (ok) doOpenFile(); });
}

void MainWindow::doOpenFile()
{
    if (m_fileDlg) return;   // one file dialog at a time
    auto *dlg = new FilePicker(FilePicker::Open, this);   // self-deleting, non-modal
    m_fileDlg = dlg;
    dlg->setScrollStyle(scrollbarCss(m_theme, 0, m_theme.base));
    dlg->setStart(FilePicker::defaultStartDir());          // ~/Downloads if present, else home
    // No raise()/activateWindow(): the WM decides focus.
    connect(dlg, &FilePicker::picked, this, [this](const QString &f){ openPath(f); });
    connect(dlg, &QObject::destroyed, this, [this]{ m_fileDlg = nullptr; });
    dlg->show();
}

// Non-modal error popup: QMessageBox::critical() is a blocking exec() call,
// so it grabs focus exactly like the dialogs this file now avoids.
static void showCritical(QWidget *parent, const QString &title, const QString &text)
{
    auto *box = new QMessageBox(parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::NonModal);
    box->setIcon(QMessageBox::Critical);
    box->setWindowTitle(title);
    box->setText(text);
    box->setStandardButtons(QMessageBox::Ok);
    box->show();
}

// Text-only notice: no icon and no stock-icon buttons; non-modal like every other prompt here.
static void showNotice(QWidget *parent, const QString &text)
{
    auto *box = new QMessageBox(parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::NonModal);
    box->setIcon(QMessageBox::NoIcon);
    box->setWindowTitle(QStringLiteral("GiLamp"));
    box->setText(text);
    box->addButton(QMessageBox::tr("OK"), QMessageBox::AcceptRole);
    box->show();
}

// ---------------------------------------------------------------- threaded loading
// Scintilla's ILoader (SCI_CREATELOADER) exists for exactly this: a separate Document that a worker thread fills
// and line-splits without touching the editor. The GUI thread only creates the loader (cheap) and, once the
// worker is done, swaps the finished document in with SCI_SETDOCPOINTER (O(1)). The window stays painted and
// responsive the whole time.
//  - Startup: the editor shows an empty placeholder until the swap.
//  - File > Open / Open Recent: the CURRENT document stays on screen (read-only, so no edit can be lost to the
//    swap) until the new one is ready. A failed open therefore leaves it exactly as it was, as before.
//  - "Which load is current": every start bumps m_loadSeq and stamps the job with it. A job that finishes with an
//    older id (user opened something else, or File > New, meanwhile) is released instead of swapped in.
struct LoadJob {
    Scintilla::ILoader *loader = nullptr;   // nulled once released
    void *doc = nullptr;                    // Document* from ConvertToDocument(); NOT an ILoader* (multiple inheritance)
    QString path, error;
    qint64 size = 0;
    quint64 id = 0;
    bool prepared = false;                  // startup: language/wrap/title were already applied to the empty placeholder
    std::atomic<bool> cancel{false};
    QPointer<QThread> thread;
};

void MainWindow::cancelLoad()
{
    bool revertPlaceholder = false;
    for (const auto &j : m_jobs) {
        if (j->prepared && !j->cancel) revertPlaceholder = true;   // startup load that never got to swap in
        j->cancel = true;                             // workers stop at their next chunk
    }
    ++m_loadSeq;                                      // every job in flight is stale now
    if (m_loading) { m_loading = false; sci(SCI_SETREADONLY, 0); }
    if (revertPlaceholder) {                          // the empty placeholder must not stay labelled with the startup file
        m_path.clear();
        applyWrapDefault(QString());
        setLanguageFor(QString());
        applyView();
        updateTitle();
    }
}

void MainWindow::startLoad(const QString &path, bool initial)
{
    cancelLoad();                                     // a newer request supersedes any load still running
    const qint64 size = QFileInfo(path).size();
    auto *loader = reinterpret_cast<Scintilla::ILoader *>(sci(SCI_CREATELOADER, uintptr_t(size > 0 ? size : 0), 0));
    if (!loader) { openPathSync(path); return; }      // no loader available: plain synchronous load

    auto job = std::make_shared<LoadJob>();
    job->loader = loader;
    job->path = path;
    job->size = size;
    job->id = ++m_loadSeq;

    if (initial) {
        // View-level state (language -> styles, wrap, title) can be prepared right now on the empty placeholder.
        m_path = path;
        applyWrapDefault(path);
        setLanguageFor(path, size);
        applyView();
        updateTitle();                                // the file name is in the title bar immediately
        job->prepared = true;
    }
    sci(SCI_SETREADONLY, 1);                          // nothing typed meanwhile can be lost to the swap
    m_loading = true;
    m_jobs.push_back(job);

    QThread *t = QThread::create([job]{
        Scintilla::ILoader *ld = job->loader;
        QFile f(job->path);
        if (!f.open(QIODevice::ReadOnly)) { job->error = f.errorString(); ld->Release(); job->loader = nullptr; return; }
        QByteArray buf(1 << 20, Qt::Uninitialized);
        for (;;) {
            if (job->cancel) { ld->Release(); job->loader = nullptr; return; }
            const qint64 n = f.read(buf.data(), buf.size());
            if (n < 0) { job->error = f.errorString(); ld->Release(); job->loader = nullptr; return; }
            if (n == 0) break;
            if (ld->AddData(buf.constData(), Sci_Position(n)) != SC_STATUS_OK) {
                job->error = QStringLiteral("Out of memory"); ld->Release(); job->loader = nullptr; return;
            }
        }
        job->doc = ld->ConvertToDocument();
    });
    job->thread = t;
    connect(t, &QThread::finished, this, [this, job]{ finishLoad(job); });   // queued: runs on the GUI thread
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

void MainWindow::finishLoad(std::shared_ptr<LoadJob> job)
{
    for (size_t i = 0; i < m_jobs.size(); ++i)
        if (m_jobs[i] == job) { m_jobs.erase(m_jobs.begin() + i); break; }

    if (job->id != m_loadSeq || job->cancel) {        // stale: superseded by a newer open / File > New
        if (job->loader) job->loader->Release();      // finished but never adopted: free the document
        job->loader = nullptr; job->doc = nullptr;
        return;
    }
    m_loading = false;

    if (!job->doc) {                                  // read error: the shown document is left as it was
        sci(SCI_SETREADONLY, 0);
        showCritical(this, tr("GiLamp"), tr("Cannot open %1:\n%2").arg(job->path, job->error));
        if (job->prepared) {                          // startup: same outcome as a failed open, an untitled document
            m_path.clear();
            applyWrapDefault(QString());
            setLanguageFor(QString());
            applyView();
            updateTitle();
        }
        return;
    }

    void *doc = job->doc;
    job->doc = nullptr; job->loader = nullptr;        // ownership moves to the editor below
    sci(SCI_SETDOCPOINTER, 0, reinterpret_cast<intptr_t>(doc));
    sci(SCI_RELEASEDOCUMENT, 0, reinterpret_cast<intptr_t>(doc));   // drop our reference, the editor holds its own

    // Document-level settings belong to the Document, so the fresh one needs them again.
    // applyLexer() re-applies tab width / tabs-or-spaces, the lexer, keywords and fold properties.
    sci(SCI_SETCODEPAGE, SC_CP_UTF8);
    sci(SCI_SETINDENT, 0);
    sci(SCI_SETTABINDENTS, 1);
    sci(SCI_SETBACKSPACEUNINDENTS, 1);
    if (job->prepared) {
        applyLexer();
    } else {
        m_path = job->path;
        hideResults();
        applyWrapDefault(job->path);
        const Languages::Lang *before = m_lang;
        setLanguageFor(job->path, job->size);         // a changed language applies lexer + styles itself...
        if (m_lang == before) applyLexer();           // ...otherwise the new document still needs its lexer
        applyView();
    }
    sci(SCI_SETUNDOCOLLECTION, 1);                    // loader documents start with undo collection off
    sci(SCI_SETSAVEPOINT);
    sci(SCI_GOTOPOS, 0);
    updateLineMargin(true);
    setExternallyModified(false);
    watchCurrentPath();
    updateTitle();
    const QString path = m_path;
    QTimer::singleShot(0, [path]{ FileHistory::add(path); });
}

MainWindow::~MainWindow()
{
    // Loads may still be running (window closed within the first second): stop them and free their documents.
    for (const auto &j : m_jobs) {
        j->cancel = true;
        if (j->thread) j->thread->wait();
        if (j->loader) j->loader->Release();
    }
}

bool MainWindow::openPath(const QString &path)
{
    if (!m_ed) return false;
    startLoad(path, false);
    return true;
}

bool MainWindow::openPathSync(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        showCritical(this, tr("GiLamp"), tr("Cannot open %1:\n%2").arg(path, f.errorString()));
        return false;
    }
    const QByteArray data = f.readAll();
    // Language, lexer, styles and wrap mode are set BEFORE the text goes in: on a big document every one of
    // these (CLEARDOCUMENTSTYLE, restyle, re-wrap) is O(size) work, on the still-empty document it is free.
    // Final state is identical; the document is simply lexed lazily from position 0 as it is painted.
    m_path = path;
    hideResults();
    applyWrapDefault(path);
    setLanguageFor(path, data.size());
    applyView();                       // wrap state (setLanguageFor only re-applies it when the language changed)
    sci(SCI_SETUNDOCOLLECTION, 0);
    sci(SCI_CLEARALL);
    sci(SCI_ADDTEXT, data.size(), reinterpret_cast<intptr_t>(data.constData()));
    sci(SCI_SETUNDOCOLLECTION, 1);
    sci(SCI_EMPTYUNDOBUFFER);
    sci(SCI_SETSAVEPOINT);
    sci(SCI_GOTOPOS, 0);
    updateLineMargin();
    setExternallyModified(false);
    watchCurrentPath();
    updateTitle();
    // History bookkeeping takes a cross-process lock file (up to 2 s if a stale one is lying around):
    // never on the path to showing the text.
    QTimer::singleShot(0, [path]{ FileHistory::add(path); });
    return true;
}

void MainWindow::save()
{
    if (m_loading) return;      // the buffer is still the empty placeholder: saving now would overwrite the file with nothing
    if (m_path.isEmpty() || m_externallyModified)
        saveAs();
    else
        saveTo(m_path);
}

void MainWindow::saveAs()
{
    if (m_loading) return;
    saveAsWithCallback([](bool){});
}

// NOTE: deliberately NOT named saveAs(...) — a second saveAs overload
// made QMenu::addAction(..., &MainWindow::saveAs) ambiguous and failed
// to compile ("no matching function for call to addAction", unresolved
// overloaded function type). The callback form has its own name.
void MainWindow::saveAsWithCallback(std::function<void(bool)> done)
{
    if (m_fileDlg) { done(false); return; }   // one file dialog at a time
    auto *dlg = new FilePicker(FilePicker::Save, this);
    m_fileDlg = dlg;
    dlg->setScrollStyle(scrollbarCss(m_theme, 0, m_theme.base));
    if (m_path.isEmpty()) dlg->setStart(FilePicker::defaultStartDir());
    else                  dlg->setStart(QFileInfo(m_path).absolutePath(), QFileInfo(m_path).fileName());
    // No raise()/activateWindow(): the WM decides focus.
    connect(dlg, &FilePicker::picked, this, [this, done](const QString &f){ done(saveTo(f)); });
    connect(dlg, &QDialog::rejected, this, [done]{ done(false); });
    connect(dlg, &QObject::destroyed, this, [this]{ m_fileDlg = nullptr; });
    dlg->show();
}

bool MainWindow::saveTo(const QString &path)
{
    if (!m_ed || m_loading) return false;
    if (m_externallyModified && path == m_path)
        return false;

    const intptr_t len = sci(SCI_GETLENGTH);
    QByteArray buf(int(len) + 1, '\0');
    sci(SCI_GETTEXT, len + 1, reinterpret_cast<intptr_t>(buf.data()));

    m_ignoreNextChange = true;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(buf.constData(), len) != len || !f.commit()) {
        m_ignoreNextChange = false;
        showCritical(this, tr("GiLamp"), tr("Cannot save %1:\n%2").arg(path, f.errorString()));
        return false;
    }
    sci(SCI_SETSAVEPOINT);
    m_path = path;
    setLanguageFor(path, len);
    setExternallyModified(false);
    watchCurrentPath();
    updateTitle();
    showToast(tr("File Saved"));
    FileHistory::add(path);
    return true;
}

void MainWindow::preferences()
{
    // Same no-grab policy: heap dialog, non-modal, open() instead of exec().
    auto *dlg = new PreferencesDialog(m_cfg, this);
    dlg->setScrollStyle(scrollbarCss(m_theme, 0, m_theme.window));   // track = dialog background
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowModality(Qt::NonModal);
    const int oldDefault = m_cfg.gutterDefaultWidth;
    connect(dlg, &QDialog::accepted, this, [this, dlg, oldDefault]{
        dlg->apply(m_cfg);
        m_cfg.save();
        applyTheme();
        applyStyles();
        applyMenuFont();
        applySearchFont();
        if (m_cfg.gutterDefaultWidth != oldDefault) { applyGutterDefaultWidth(); updateLineMargin(true); }
    });
    dlg->show();   // NOT open(): QDialog::open() is modal by definition and overrides NonModal
}

// Search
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
        connect(m_findDlg, &SearchDialog::findInSelection, this, &MainWindow::findInSelection);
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
    findWith(m_findDlg->options(), forward);
}

bool MainWindow::findWith(const SearchOptions &o, bool forward)
{
    if (!m_ed || o.text.isEmpty()) return false;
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
    if (r < 0) { QApplication::beep(); return false; }
    selectMatch(sci(SCI_GETTARGETSTART), sci(SCI_GETTARGETEND));
    return true;
}

void MainWindow::findInDocument()  { searchToResults(false); }
void MainWindow::findInSelection() { searchToResults(true); }

void MainWindow::searchToResults(bool selectionOnly)
{
    if (!m_ed || !m_findDlg) return;
    const SearchOptions o = m_findDlg->options();
    if (o.text.isEmpty()) return;
    intptr_t rangeStart = 0, rangeEnd = sci(SCI_GETLENGTH);
    if (selectionOnly) {
        rangeStart = sci(SCI_GETSELECTIONSTART); rangeEnd = sci(SCI_GETSELECTIONEND);
        if (rangeEnd <= rangeStart) { QApplication::beep(); return; }   // nothing selected: keep the dialog open
        m_findDlg->hide();                                              // like In Document, the search box closes
    }
    const QByteArray pat = searchPattern(o);
    sci(SCI_SETSEARCHFLAGS, searchFlags(o));

    constexpr int kMaxHits = 20000;
    constexpr int kMaxChars = 300;
    const intptr_t lineCount = sci(SCI_GETLINECOUNT);
    QVector<SearchHit> hits;
    bool truncated = false, bad = false;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (intptr_t pos = rangeStart; pos <= rangeEnd; ) {
        sci(SCI_SETTARGETRANGE, pos, rangeEnd);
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

    if (!bad) recordSearch(o.text, selectionOnly, hits, truncated);
    ensureResults();
    m_results->setResults(o.text, hits, truncated, bad, selectionOnly ? tr(" (in selection)") : QString());
    showResultsBar(m_cfg.searchHeightPct, true);             // % of the window, unless already open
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

void MainWindow::ensureResults()
{
    if (m_results) return;
    m_results = new SearchResultsPanel(m_split);
    m_results->hide();
    m_split->addWidget(m_results);
    m_split->setStretchFactor(1, 0);
    connect(m_results, &SearchResultsPanel::closeRequested, this, [this]{ hideResults(); if (m_ed) m_ed->setFocus(); });
    connect(m_results, &SearchResultsPanel::resultChosen, this, [this](int line, int col, int n){
        if (!m_ed || line >= sci(SCI_GETLINECOUNT)) return;   // that line no longer exists: do nothing
        const intptr_t ls = sci(SCI_POSITIONFROMLINE, line), le = sci(SCI_GETLINEENDPOSITION, line);
        const intptr_t s = std::min<intptr_t>(ls + col, le);   // clamp: old history entries may point past the edited line
        selectMatch(s, std::min<intptr_t>(s + n, le));
        m_ed->setFocus();
    });
    applySearchFont();
    m_results->setScrollStyle(scrollbarCss(m_theme));
}

void MainWindow::showResultsBar(int percent, bool onlyIfHidden)
{
    if (!m_results) return;
    // A bar the user dragged down to a sliver counts as "closed" for the next search.
    if (onlyIfHidden && !m_results->isHidden() && m_results->height() > 30) return;
    m_results->show();
    const int h = m_split->height(), bar = h * percent / 100;
    m_split->setSizes({ h - bar, bar });
}

// Replace
static QByteArray replacementText(const SearchOptions &o, const QString &r)
{
    return (o.escapes && !o.regex ? unescapeSeq(r) : r).toUtf8();   // regex: \1.. handled by Scintilla
}

void MainWindow::showReplace()
{
    if (!m_ed) return;
    if (!m_replDlg) {
        m_replDlg = new ReplaceDialog(this);
        connect(m_replDlg, &ReplaceDialog::findNext,           this, [this]{ findWith(m_replDlg->options(), true); });
        connect(m_replDlg, &ReplaceDialog::replaceOne,         this, &MainWindow::replaceOne);
        connect(m_replDlg, &ReplaceDialog::replaceInSelection, this, [this]{ replaceAll(true); });
        connect(m_replDlg, &ReplaceDialog::replaceInDocument,  this, [this]{ replaceAll(false); });
    }
    QString seed;                                   // prefill with a short single-line selection
    const intptr_t a = sci(SCI_GETSELECTIONSTART), b = sci(SCI_GETSELECTIONEND);
    if (b > a && b - a <= 200) {
        QByteArray buf(int(b - a) + 1, '\0');
        sci(SCI_GETSELTEXT, 0, reinterpret_cast<intptr_t>(buf.data()));
        const QString t = QString::fromUtf8(buf.constData());
        if (!t.contains(QLatin1Char('\n')) && !t.contains(QLatin1Char('\r'))) seed = t;
    }
    m_replDlg->show();
    m_replDlg->raise();
    m_replDlg->activateWindow();
    m_replDlg->focusSearch(seed);
}

void MainWindow::replaceOne()
{
    if (!m_ed || !m_replDlg) return;
    const SearchOptions o = m_replDlg->options();
    if (o.text.isEmpty()) return;
    const QByteArray pat = searchPattern(o);
    sci(SCI_SETSEARCHFLAGS, searchFlags(o));
    const intptr_t ss = sci(SCI_GETSELECTIONSTART), se = sci(SCI_GETSELECTIONEND);
    if (se > ss) {                                   // only replace if the selection IS a match
        sci(SCI_SETTARGETRANGE, ss, se);
        const intptr_t r = sci(SCI_SEARCHINTARGET, uintptr_t(pat.size()), reinterpret_cast<intptr_t>(pat.constData()));
        if (r == ss && sci(SCI_GETTARGETEND) == se) {
            const QByteArray rep = replacementText(o, m_replDlg->replacement());
            sci(o.regex ? SCI_REPLACETARGETRE : SCI_REPLACETARGET, uintptr_t(rep.size()), reinterpret_cast<intptr_t>(rep.constData()));
            const intptr_t endPos = sci(SCI_GETTARGETEND);
            sci(SCI_SETSEL, endPos, endPos);
        }
    }
    findWith(o, true);
}

void MainWindow::replaceAll(bool selectionOnly)
{
    if (!m_ed || !m_replDlg) return;
    const SearchOptions o = m_replDlg->options();
    if (o.text.isEmpty()) return;
    intptr_t start = 0, end = sci(SCI_GETLENGTH);
    if (selectionOnly) {
        start = sci(SCI_GETSELECTIONSTART); end = sci(SCI_GETSELECTIONEND);
        if (end <= start) { QApplication::beep(); return; }      // nothing selected: keep the dialog open
    }
    const QByteArray pat = searchPattern(o), rep = replacementText(o, m_replDlg->replacement());
    const unsigned repMsg = o.regex ? SCI_REPLACETARGETRE : SCI_REPLACETARGET;
    sci(SCI_SETSEARCHFLAGS, searchFlags(o));

    int count = 0; bool bad = false;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    sci(SCI_BEGINUNDOACTION);                        // the whole replace is ONE undo step
    intptr_t pos = start;
    while (pos <= end) {
        sci(SCI_SETTARGETRANGE, pos, end);
        const intptr_t r = sci(SCI_SEARCHINTARGET, uintptr_t(pat.size()), reinterpret_cast<intptr_t>(pat.constData()));
        if (r == -2) { bad = true; break; }
        if (r < 0) break;
        const intptr_t ts = sci(SCI_GETTARGETSTART), te = sci(SCI_GETTARGETEND);
        const intptr_t n = sci(repMsg, uintptr_t(rep.size()), reinterpret_cast<intptr_t>(rep.constData()));
        end += n - (te - ts);
        ++count;
        pos = ts + n;
        if (te == ts) { if (pos >= end) break; pos = sci(SCI_POSITIONAFTER, pos); }   // empty match: step over one char
    }
    sci(SCI_ENDUNDOACTION);
    QApplication::restoreOverrideCursor();
    if (selectionOnly && !bad) sci(SCI_SETSEL, start, end);
    updateLineMargin();

    m_replDlg->hide();
    if (bad) {
        ensureResults();
        m_results->setMessage(tr("Replace \"%1\" with \"%2\"").arg(o.text, m_replDlg->replacement()),
                              tr("Invalid regular expression"));
        showResultsBar(m_cfg.replaceHeightPct, false);
    } else {
        // Brief orange toast instead of the results bar for a successful replace.
        showToast(count == 1 ? tr("Replaced 1 String") : tr("Replaced %1 Strings").arg(count));
    }
    if (m_ed) m_ed->setFocus();
}

// ---------------------------------------------------------------- right-click menu
// Only items that apply right now are shown (Scintilla's own popup shows them greyed out).
void MainWindow::showEditorMenu(QContextMenuEvent *ev)
{
    if (!m_ed) return;
    QPoint global = ev->globalPos();
    if (ev->reason() == QContextMenuEvent::Keyboard) {                // menu key: anchor at the caret
        const intptr_t caret = sci(SCI_GETCURRENTPOS);
        const QPoint p(int(sci(SCI_POINTXFROMPOSITION, 0, caret)),
                       int(sci(SCI_POINTYFROMPOSITION, 0, caret)) + int(sci(SCI_TEXTHEIGHT, sci(SCI_LINEFROMPOSITION, caret))));
        global = m_ed->viewport()->mapToGlobal(p);
    } else {                                                          // like Scintilla: a click outside the selection moves the caret there
        const QPoint vp = m_ed->viewport()->mapFromGlobal(global);
        const intptr_t pos = sci(SCI_POSITIONFROMPOINT, vp.x(), vp.y());
        const intptr_t a = sci(SCI_GETSELECTIONSTART), b = sci(SCI_GETSELECTIONEND);
        if (a == b || pos < a || pos > b) sci(SCI_SETEMPTYSELECTION, pos);
    }

    const bool readOnly = sci(SCI_GETREADONLY) != 0;
    const bool hasSel = sci(SCI_GETSELECTIONEND) > sci(SCI_GETSELECTIONSTART);

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setFont(menuBar()->font());
    menu->setStyleSheet(menuBar()->styleSheet());                      // same look as the top menus
    menu->setAutoFillBackground(true);

    bool needSep = false;
    const auto startGroup = [&]{ if (!menu->isEmpty()) needSep = true; };
    const auto add = [&](const QString &text, unsigned msg){
        if (needSep) { menu->addSeparator(); needSep = false; }
        QAction *act = menu->addAction(text);
        connect(act, &QAction::triggered, this, [this, msg]{ sci(msg); });
    };
    const auto addFn = [&](const QString &text, std::function<void()> fn){
        if (needSep) { menu->addSeparator(); needSep = false; }
        QAction *act = menu->addAction(text);
        connect(act, &QAction::triggered, this, [fn]{ fn(); });
    };
    if (sci(SCI_CANUNDO)) add(tr("Undo"), SCI_UNDO);
    if (sci(SCI_CANREDO)) add(tr("Redo"), SCI_REDO);
    startGroup();
    if (hasSel && !readOnly) add(tr("Cut"), SCI_CUT);
    if (hasSel)              add(tr("Copy"), SCI_COPY);
    if (sci(SCI_CANPASTE) && clipboardHasText()) add(tr("Paste"), SCI_PASTE);
    if (hasSel && !readOnly) add(tr("Delete"), SCI_CLEAR);
    startGroup();
    if (hasSel && !readOnly) {                                          // hidden when not possible (the Edit menu explains why instead)
        if (commentProblem(true).isEmpty())  addFn(tr("Comment Line(s)"),   [this]{ commentLines(true); });
        if (commentProblem(false).isEmpty()) addFn(tr("Uncomment Line(s)"), [this]{ commentLines(false); });
    }
    startGroup();
    if (sci(SCI_GETLENGTH) > 0) add(tr("Select All"), SCI_SELECTALL);

    if (menu->isEmpty()) { delete menu; return; }
    menu->popup(global);
}

// ---------------------------------------------------------------- History menu
void MainWindow::fillFileHistory(QMenu *m)
{
    m->clear();
    const QStringList files = FileHistory::load();
    if (files.isEmpty()) { m->addAction(tr("(empty)"))->setEnabled(false); return; }
    const QFontMetrics fm(m->font());
    const QString home = QDir::homePath();
    for (const QString &p : files) {
        QString shown = p.startsWith(home + QLatin1Char('/')) ? QStringLiteral("~") + p.mid(home.size()) : p;
        shown = fm.elidedText(shown, Qt::ElideMiddle, 480);
        shown.replace(QLatin1Char('&'), QStringLiteral("&&"));        // '&' would otherwise become a mnemonic
        QAction *act = m->addAction(shown);
        act->setToolTip(p);
        connect(act, &QAction::triggered, this, [this, p]{ openRecent(p); });
    }
}

void MainWindow::openRecent(const QString &path)
{
    if (!m_ed) return;
    promptMaybeSave([this, path](bool ok){
        if (!ok) return;
        if (!QFileInfo::exists(path)) {
            FileHistory::remove(path);
            showCritical(this, tr("GiLamp"), tr("%1 no longer exists.").arg(path));
            return;
        }
        openPath(path);
    });
}

// Search history is per document: entries are keyed by the file's absolute path ("" = untitled).
static QString fileKey(const QString &path)
{
    return path.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

void MainWindow::recordSearch(const QString &query, bool inSelection, const QVector<SearchHit> &hits, bool truncated)
{
    SearchHistoryEntry e;
    e.query = query; e.file = fileKey(m_path); e.inSelection = inSelection; e.hits = hits; e.truncated = truncated;
    SearchHistory::add(e);                                             // tmpfs, shared with other GiLamp processes
}

void MainWindow::fillSearchHistory(QMenu *m)
{
    m->clear();
    const QString file = fileKey(m_path);                              // only searches made in the current file
    const QVector<SearchHistoryItem> items = SearchHistory::list(file);
    if (items.isEmpty()) { m->addAction(tr("(empty)"))->setEnabled(false); return; }
    for (const SearchHistoryItem &h : items) {
        QString shown = h.query.left(15);
        if (!shown.isEmpty() && shown.back().isHighSurrogate()) shown.chop(1);   // never split a surrogate pair
        if (h.query.size() > 15) shown += QChar(0x2026);
        shown.replace(QLatin1Char('\n'), QLatin1Char(' ')).replace(QLatin1Char('\t'), QLatin1Char(' '));
        shown.replace(QLatin1Char('&'), QStringLiteral("&&"));
        QAction *act = m->addAction(shown);
        act->setToolTip(tr("%1\n%2, %3 lines").arg(h.query, h.inSelection ? tr("In Selection") : tr("In Document")).arg(h.hitCount));
        const QString q = h.query;
        const bool sel = h.inSelection;
        connect(act, &QAction::triggered, this, [this, q, sel, file]{ showHistoricalSearch(q, sel, file); });
    }
}

// Shows the remembered results as they were: no new search is run.
void MainWindow::showHistoricalSearch(const QString &query, bool inSelection, const QString &file)
{
    SearchHistoryEntry h;
    if (!SearchHistory::fetch(query, inSelection, file, h)) return;    // evicted by another process meanwhile
    ensureResults();
    m_results->setResults(h.query, h.hits, h.truncated, false,
                          h.inSelection ? tr(" (in selection, history)") : tr(" (history)"));
    showResultsBar(m_cfg.searchHeightPct, true);
}

// View menu: the state lives in two bools and is shown by swapping the label text (U+25C7 off / U+25C6 on).
// Nothing here is saved: wrapping is off and indentation guides are on at every start.
void MainWindow::applyView()
{
    const auto mark = [](bool on){ return QString(QChar(on ? 0x25C6 : 0x25C7)); };
    if (m_wrapAct)    m_wrapAct->setText(tr("Line Wrapping %1").arg(mark(m_wrap)));
    if (m_guideAct) m_guideAct->setText(tr("Indentation Guides %1").arg(mark(m_guides)));
    if (!m_ed) return;
    sci(SCI_SETWRAPMODE, m_wrap ? SC_WRAP_WORD : SC_WRAP_NONE);
    sci(SCI_SETINDENTATIONGUIDES, m_guides ? SC_IV_LOOKFORWARD : SC_IV_NONE);   // every language, plain text included
}

// Wrapping default: ON for plain .txt documents, OFF for everything else (code, new documents).
// A .txt that is really a source file (CMakeLists.txt) has a language and stays unwrapped.
// Once the View menu has been used, the user's choice wins for the rest of the session.
void MainWindow::applyWrapDefault(const QString &path)
{
    if (m_wrapUserSet) return;
    m_wrap = !path.isEmpty()
          && QFileInfo(path).suffix().compare(QLatin1String("txt"), Qt::CaseInsensitive) == 0
          && Languages::forFile(path) == nullptr;
}

// ---------------------------------------------------------------- comment / uncomment
// Line-comment languages: Comment adds ONE marker (plus a space) to every non-blank selected line, even to lines that
// already start with one ("// x" -> "// // x"); Uncomment removes exactly ONE marker (and one following space) from
// each line that starts with one. Comment followed by Uncomment therefore restores the text exactly.
// Block-comment-only languages (CSS, HTML, XML, Markdown): every non-blank line is wrapped on its own
// ("/* x */"); Comment is refused when the selection already contains a marker (nesting would break the file),
// Uncomment unwraps such lines, or a multi-line comment whose first line opens and last line closes it.
// All lines share one insertion column (the least indented non-blank line). One undo step.

// The lines a selection touches. A selection that ends at the very start of a line does not include that line.
void MainWindow::selectedLines(intptr_t &first, intptr_t &last) const
{
    const intptr_t a = sci(SCI_GETSELECTIONSTART), b = sci(SCI_GETSELECTIONEND);
    first = sci(SCI_LINEFROMPOSITION, a);
    last  = sci(SCI_LINEFROMPOSITION, b);
    if (last > first && b == sci(SCI_POSITIONFROMLINE, last)) --last;
}

bool MainWindow::lineBlank(intptr_t l) const
{
    return sci(SCI_GETLINEINDENTPOSITION, l) >= sci(SCI_GETLINEENDPOSITION, l);
}

bool MainWindow::textAt(intptr_t pos, const char *s) const
{
    for (int i = 0; s[i]; ++i)
        if (char(sci(SCI_GETCHARAT, pos + i)) != s[i]) return false;
    return true;
}

intptr_t MainWindow::lastNonWsEnd(intptr_t l) const        // end (exclusive) of the last non-space/tab character
{
    intptr_t e = sci(SCI_GETLINEENDPOSITION, l);
    const intptr_t s = sci(SCI_POSITIONFROMLINE, l);
    while (e > s) {
        const char c = char(sci(SCI_GETCHARAT, e - 1));
        if (c != ' ' && c != '\t') break;
        --e;
    }
    return e;
}

bool MainWindow::blockLineCommented(intptr_t l, const Languages::CommentStyle &cs) const
{
    if (lineBlank(l)) return false;
    const intptr_t first = sci(SCI_GETLINEINDENTPOSITION, l), end = lastNonWsEnd(l);
    const intptr_t ol = intptr_t(std::strlen(cs.open)), cl = intptr_t(std::strlen(cs.close));
    if (!textAt(first, cs.open)) return false;
    if (end - cl < first + ol) return false;                   // opener and closer must not overlap
    return textAt(end - cl, cs.close);
}

// One comment over several lines: the first non-blank line starts with the opener, the last one ends with the closer.
bool MainWindow::multiLineBlockCommented(intptr_t l1, intptr_t l2, const Languages::CommentStyle &cs,
                                         intptr_t *firstLine, intptr_t *lastLine) const
{
    intptr_t f = l1, t = l2;
    while (f <= l2 && lineBlank(f)) ++f;
    while (t >= l1 && lineBlank(t)) --t;
    if (f >= t) return false;                                  // a single line is the per-line case
    const intptr_t cl = intptr_t(std::strlen(cs.close));
    const intptr_t end = lastNonWsEnd(t);
    if (!textAt(sci(SCI_GETLINEINDENTPOSITION, f), cs.open)) return false;
    if (end - cl < sci(SCI_POSITIONFROMLINE, t) || !textAt(end - cl, cs.close)) return false;
    if (firstLine) *firstLine = f;
    if (lastLine) *lastLine = t;
    return true;
}

bool MainWindow::allSelectedCommented() const              // used by Toggle: uncomment only if nothing would be left uncommented
{
    const Languages::CommentStyle cs = Languages::commentStyle(m_lang);
    if (!m_ed || (!cs.line && !cs.open)) return false;
    intptr_t l1, l2;
    selectedLines(l1, l2);
    if (!cs.line && multiLineBlockCommented(l1, l2, cs)) return true;
    bool any = false;
    for (intptr_t l = l1; l <= l2; ++l) {
        if (lineBlank(l)) continue;
        any = true;
        const bool c = cs.line ? textAt(sci(SCI_GETLINEINDENTPOSITION, l), cs.line) : blockLineCommented(l, cs);
        if (!c) return false;
    }
    return any;
}

// "" when the action can be done; otherwise a short reason. The right-click menu hides the item, the Edit menu shows the reason.
QString MainWindow::commentProblem(bool comment) const
{
    if (!m_ed) return tr("There is no document.");
    if (sci(SCI_GETREADONLY)) return tr("The document is read only.");
    const Languages::CommentStyle cs = Languages::commentStyle(m_lang);
    if (!cs.line && !cs.open) return tr("This file type has no comment syntax.");
    if (sci(SCI_GETSELECTIONEND) <= sci(SCI_GETSELECTIONSTART))
        return comment ? tr("Select the lines to comment first.") : tr("Select the lines to uncomment first.");
    intptr_t l1, l2;
    selectedLines(l1, l2);
    bool anyText = false;
    for (intptr_t l = l1; l <= l2 && !anyText; ++l) anyText = !lineBlank(l);
    if (!anyText) return tr("The selected lines are blank.");

    if (cs.line) {
        if (comment) return QString();
        for (intptr_t l = l1; l <= l2; ++l)
            if (!lineBlank(l) && textAt(sci(SCI_GETLINEINDENTPOSITION, l), cs.line)) return QString();
        return tr("None of the selected lines is commented.");
    }
    if (comment) {                                             // wrapping a line that holds a marker would nest comments
        const intptr_t s = sci(SCI_POSITIONFROMLINE, l1), e = sci(SCI_GETLINEENDPOSITION, l2);
        sci(SCI_SETSEARCHFLAGS, 0);
        for (const char *marker : { cs.open, cs.close }) {
            sci(SCI_SETTARGETRANGE, s, e);
            if (sci(SCI_SEARCHINTARGET, uintptr_t(std::strlen(marker)), reinterpret_cast<intptr_t>(marker)) >= 0)
                return tr("The selection already contains comment markers (%1 %2). Uncomment it first.")
                           .arg(QString::fromLatin1(cs.open), QString::fromLatin1(cs.close));
        }
        return QString();
    }
    for (intptr_t l = l1; l <= l2; ++l)
        if (blockLineCommented(l, cs)) return QString();
    if (multiLineBlockCommented(l1, l2, cs)) return QString();
    return tr("None of the selected lines is commented.");
}

void MainWindow::commentLines(bool comment)
{
    const Languages::CommentStyle cs = Languages::commentStyle(m_lang);
    if (!m_ed || (!cs.line && !cs.open) || sci(SCI_GETREADONLY)) return;
    intptr_t l1, l2;
    selectedLines(l1, l2);

    sci(SCI_BEGINUNDOACTION);
    if (comment) {
        intptr_t col = -1;                                     // shared insertion column (bytes): the least indented non-blank line
        for (intptr_t l = l1; l <= l2; ++l) {
            if (lineBlank(l)) continue;
            const intptr_t c = sci(SCI_GETLINEINDENTPOSITION, l) - sci(SCI_POSITIONFROMLINE, l);
            col = (col < 0) ? c : std::min(col, c);
        }
        if (col >= 0) {
            const QByteArray open  = QByteArray(cs.line ? cs.line : cs.open) + ' ';
            const QByteArray close = cs.line ? QByteArray() : QByteArray(" ") + cs.close;
            for (intptr_t l = l1; l <= l2; ++l) {
                if (lineBlank(l)) continue;
                const intptr_t at = sci(SCI_POSITIONFROMLINE, l) + col;
                if (!close.isEmpty())                          // closer first: it sits later in the line, so `at` stays valid
                    sci(SCI_INSERTTEXT, uintptr_t(sci(SCI_GETLINEENDPOSITION, l)), reinterpret_cast<intptr_t>(close.constData()));
                sci(SCI_INSERTTEXT, uintptr_t(at), reinterpret_cast<intptr_t>(open.constData()));
            }
        }
    } else if (cs.line) {
        const int mlen = int(std::strlen(cs.line));
        for (intptr_t l = l1; l <= l2; ++l) {
            const intptr_t p = sci(SCI_GETLINEINDENTPOSITION, l);
            if (lineBlank(l) || !textAt(p, cs.line)) continue;
            const int len = mlen + (char(sci(SCI_GETCHARAT, p + mlen)) == ' ' ? 1 : 0);
            sci(SCI_DELETERANGE, uintptr_t(p), len);
        }
    } else {
        const intptr_t ol = intptr_t(std::strlen(cs.open)), cl = intptr_t(std::strlen(cs.close));
        // unwrap `open ... close` from one position pair; removes one space inside each marker if present
        const auto unwrap = [&](intptr_t firstPos, intptr_t endPos, bool opener, bool closer){
            if (closer) {
                intptr_t cs0 = endPos - cl, n = cl;
                if (cs0 - 1 >= firstPos + (opener ? ol : 0) && char(sci(SCI_GETCHARAT, cs0 - 1)) == ' ') { --cs0; ++n; }
                sci(SCI_DELETERANGE, uintptr_t(cs0), n);       // closer first (later in the line)
            }
            if (opener)
                sci(SCI_DELETERANGE, uintptr_t(firstPos), ol + (char(sci(SCI_GETCHARAT, firstPos + ol)) == ' ' ? 1 : 0));
        };
        bool any = false;
        for (intptr_t l = l1; l <= l2; ++l)
            if (blockLineCommented(l, cs)) {
                unwrap(sci(SCI_GETLINEINDENTPOSITION, l), lastNonWsEnd(l), true, true);
                any = true;
            }
        intptr_t f = 0, t = 0;
        if (!any && multiLineBlockCommented(l1, l2, cs, &f, &t)) {
            unwrap(sci(SCI_GETLINEINDENTPOSITION, t), lastNonWsEnd(t), false, true);                // closer on the last line (first pos only guards the space check)
            unwrap(sci(SCI_GETLINEINDENTPOSITION, f), 0, true, false);                            // opener on the first line
        }
    }
    sci(SCI_ENDUNDOACTION);
    sci(SCI_SETSEL, sci(SCI_POSITIONFROMLINE, l1), sci(SCI_GETLINEENDPOSITION, l2));   // keep the lines selected for the next action
}

// Edit menu entry point: mode 0 comment, 1 uncomment, 2 toggle (Geany's Ctrl+E).
void MainWindow::editComment(int mode)
{
    if (mode == 2) mode = allSelectedCommented() ? 1 : 0;
    const QString why = commentProblem(mode == 0);
    if (!why.isEmpty()) { showNotice(this, why); return; }
    commentLines(mode == 0);
}

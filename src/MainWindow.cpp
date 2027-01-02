#include <QtGlobal>
#ifdef Q_OS_LINUX
#include <sys/syscall.h>
#include <unistd.h>
#include <cstdint>
#endif
#include "MainWindow.h"
#include "PreferencesDialog.h"
#include "Languages.h"
#include "TextLexer.h"
#include "Theme.h"
#include "ScrollStyle.h"
#include <QApplication>
#include "Search.h"
#include "FilePicker.h"
#include "FileHistory.h"
#include <QContextMenuEvent>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QMenu>
#include <QClipboard>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <cstring>
#include <cstdio>
#include <unistd.h>   // geteuid/fchown/fchmod, root banner and root saves
#include <sys/stat.h> // stat, for preserving owner/mode on root saves
#include <cerrno>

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
#include <QScreen>
#include <atomic>
#include <memory>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QFont>
#include <QPlainTextEdit>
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
#include <QPainter>
#include <QPaintEvent>
#include <QCoreApplication>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <string>
#include <array>
#include <cctype>
#include <cmath>
#include <functional>
#include <string_view>
#include <vector>

#include "ILexer.h"
#include "ILoader.h"
#include "Lexilla.h"
#include "SciLexer.h"
#include "Scintilla.h"
#include "ScintillaEditBase.h"

// Contextual recolour pass (defined after bgr() below): the cpp lexer only
// distinguishes identifier vs keyword, so kinds like class names, properties
// and function calls all share one colour. The pass recolours the visible
// range with dedicated custom styles, by local context only.
static void recolourVisible(ScintillaEditBase *ed, const Languages::Lang *lang, const Theme &theme);
static void scheduleRecolour(QObject *context, ScintillaEditBase *ed, int delayMs, std::function<void()> run);

// Pixmap overlay presented instead of Scintilla during drag-select
// auto-scroll (see rubberBufferBegin). Mouse-transparent: the press
// grab stays with the viewport underneath. No Q_OBJECT: no signals,
// slots or properties, just a paintEvent.
namespace {
class RubberBufferOverlay final : public QWidget {
public:
    explicit RubberBufferOverlay(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setFocusPolicy(Qt::NoFocus);
    }
    const QPixmap *source = nullptr;   // MainWindow's m_rbBuffer, stable address
    int origin = 0;   // ring origin: pixmap row = (overlay y + origin) % buffer height
protected:
    void paintEvent(QPaintEvent *event) override
    {
        if (!source || source->isNull()) return;
        QPainter painter(this);
        const qreal dpr = source->devicePixelRatioF();
        const int bufH = qRound(source->height() / dpr);
        if (bufH <= 0) return;
        for (const QRect &rect : event->region()) {
            int y = rect.y();
            int remaining = rect.height();
            while (remaining > 0) {
                int physY = (y + origin) % bufH;
                if (physY < 0) physY += bufH;
                const int chunk = std::min(remaining, bufH - physY);
                const QRect dest(rect.x(), y, rect.width(), chunk);
                const QRectF src(QPointF(rect.x(), physY) * dpr,
                                 QSizeF(rect.width(), chunk) * dpr);
                painter.drawPixmap(QRectF(dest), *source, src);
                y += chunk;
                remaining -= chunk;
            }
        }
    }
};
} // namespace

// Scintilla's paste first deletes the selection and then inserts the clipboard, so with an EMPTY clipboard
// it would just delete the selected text. Every paste path checks this first.
static bool clipboardHasText()
{
    const QMimeData *md = QGuiApplication::clipboard()->mimeData();
    return md && md->hasText() && !md->text().isEmpty();
}

// Our own horizontal rubberband scroll, mirroring the vertical one:
// dragging beyond the left or right edge starts it. The vertical
// view does not move, so the selection row follows the pointer's y
// (clamped to the visible rows) while the selection end stays pinned
// to the edge column. One speed in pixels per second, no gears.
// State lives in properties on the window so no header member is
// needed. Scintilla's own horizontal drag autoscroll stays disabled
// by the drag-point clamp in eventFilter; this drives
// SCI_SETXOFFSET itself.
static QElapsedTimer &hRbClock()
{
    static QElapsedTimer clock;
    if (!clock.isValid()) clock.start();
    return clock;
}
static bool hRbActive(QObject *owner)
{
    return owner->property("gilampHRbActive").toBool();
}

// Drag x-offset guard. Clamping the drag points Scintilla sees is
// not enough to stop the sideways snap: its internal scroll tick
// replays the last drag point roughly every 100 ms, outside
// eventFilter, and ButtonMove/ButtonUp both end in
// EnsureCaretVisible. When the selection end sits on a short line
// whose text is scrolled off the left, that call snaps xOffset back
// to the caret. So for the whole left-button drag the x offset is
// pinned: the only intended change is our horizontal RB tick, which
// updates the expected value first. Every xOffset change goes
// through SetHorizontalScrollPos, i.e. the horizontal scrollbar's
// valueChanged, synchronously and before any paint, so the handler
// in initEditor can revert an unintended shift in the same call
// stack and the snapped state is never presented.
static void dragXGuardStart(QObject *owner, ScintillaEditBase *ed)
{
    if (!ed) return;
    owner->setProperty("gilampDragXGuard", true);
    owner->setProperty("gilampDragXOffset",
                       int(ed->send(SCI_GETXOFFSET)));
    owner->setProperty("gilampDragXRelease", false);
}
static void dragXGuardStop(QObject *owner)
{
    owner->setProperty("gilampDragXGuard", false);
    owner->setProperty("gilampDragXRelease", false);
}
static void dragXGuardExpect(QObject *owner, int offset)
{
    if (owner->property("gilampDragXGuard").toBool())
        owner->setProperty("gilampDragXOffset", offset);
}
static int hRbEdgeX(ScintillaEditBase *ed, int dir)
{
    QWidget *vp = ed->viewport();
    int margins = 0;
    for (int m = 0; m < 3; ++m) margins += int(ed->send(SCI_GETMARGINWIDTHN, m));
    int charW = int(ed->send(SCI_TEXTWIDTH, STYLE_DEFAULT,
                             reinterpret_cast<intptr_t>("M")));
    if (charW <= 0) charW = 8;
    // Same edge points as clampDragX: left in the first
    // character's left half, right boundary clear of the edge.
    // Do not mirror them.
    const int lo = margins + 2;
    const int hi = std::max(lo, vp->width() - 2 - charW / 2);
    return dir < 0 ? lo : hi;
}
static void hRbApplySelection(QObject *owner, ScintillaEditBase *ed)
{
    if (!ed || !hRbActive(owner)) return;
    const int dir = owner->property("gilampHRbDir").toInt();
    const int y = owner->property("gilampHRbY").toInt();
    const int x = hRbEdgeX(ed, dir);
    const bool fastSel = owner->property("gilampHRbFastSel").toBool();
    // Scintilla's scroll tick replays the last drag point it was
    // given. If that point still sits on the row where horizontal
    // RB started, the tick pulls the selection end back to that row
    // between pointer moves, so vertical selection while beyond
    // the side edge never sticks. Whenever the row changes, give
    // Scintilla a clamped move at the edge point on the new row
    // first: ButtonMove stores it as the replay point even when
    // its autoscroll throttle skips the selection update. Word,
    // rectangular and multi selection need that move on every tick
    // anyway, since the offset scrolling under a fixed point is
    // what extends them. The synthetic flag stops eventFilter
    // treating it as the pointer coming back inside, and any
    // sideways shift Scintilla makes while handling it is undone
    // synchronously (the x guard also reverts it).
    if (!fastSel
            || y != owner->property("gilampHRbSyntheticY").toInt()) {
        QWidget *vp = ed->viewport();
        const QPoint clamped(x, y);
        const auto mods = Qt::KeyboardModifiers(
            owner->property("gilampHRbModifiers").toInt());
        QMouseEvent synthetic(QEvent::MouseMove,
                              QPointF(clamped),
                              QPointF(vp->mapToGlobal(clamped)),
                              Qt::NoButton, Qt::LeftButton, mods);
        const int offsetBefore = int(ed->send(SCI_GETXOFFSET));
        owner->setProperty("gilampHRbSynthetic", true);
        QApplication::sendEvent(vp, &synthetic);
        owner->setProperty("gilampHRbSynthetic", false);
        owner->setProperty("gilampHRbSyntheticY", y);
        if (int(ed->send(SCI_GETXOFFSET)) != offsetBefore)
            ed->send(SCI_SETXOFFSET, uintptr_t(offsetBefore));
    }
    if (fastSel) {
        // Single stream selection: move the caret without claiming
        // the primary selection on every pixel step, like the
        // vertical fast path. hRbStop claims it once.
        const intptr_t pos = ed->send(SCI_POSITIONFROMPOINT, uintptr_t(x), y);
        if (pos != owner->property("gilampHRbLastPos").toLongLong()) {
            ed->send(SCI_SETSELECTIONNCARET, 0, pos);
            owner->setProperty("gilampHRbLastPos", qlonglong(pos));
        }
    }
}
static void hRbStop(QObject *owner, ScintillaEditBase *ed)
{
    if (!hRbActive(owner)) return;
    owner->setProperty("gilampHRbActive", false);
    if (QTimer *timer = owner->findChild<QTimer *>(
            QStringLiteral("gilampHRbTimer")))
        timer->stop();
    if (!ed) return;
    const intptr_t idle = owner->property("gilampHRbIdleStyling").toLongLong();
    if (idle != SC_IDLESTYLING_NONE)
        ed->send(SCI_SETIDLESTYLING, uintptr_t(idle));
    if (owner->property("gilampHRbFastSel").toBool()) {
        const intptr_t lastPos = owner->property("gilampHRbLastPos").toLongLong();
        if (lastPos >= 0) ed->send(SCI_SETCURRENTPOS, uintptr_t(lastPos));
    }
    ed->setProperty("gilampSuppressRecolour", false);
}
static void hRbStart(QObject *owner, ScintillaEditBase *ed, int dir, int y,
                     Qt::KeyboardModifiers mods, int speedPx, int fps,
                     std::function<void()> missedRelease)
{
    if (!ed || hRbActive(owner)) return;
    owner->setProperty("gilampHRbActive", true);
    owner->setProperty("gilampHRbDir", dir);
    owner->setProperty("gilampHRbY", y);
    owner->setProperty("gilampHRbSyntheticY", -100000);
    owner->setProperty("gilampHRbModifiers", int(mods));
    owner->setProperty("gilampHRbSpeed", std::max(1, speedPx));
    owner->setProperty("gilampHRbAccum", 0.0);
    owner->setProperty("gilampHRbLastMs", hRbClock().elapsed());
    owner->setProperty("gilampHRbNoButtonTicks", 0);
    owner->setProperty("gilampHRbFastSel",
                       ed->send(SCI_GETSELECTIONS) == 1
                       && ed->send(SCI_GETSELECTIONMODE) == SC_SEL_STREAM
                       && !ed->send(SCI_SELECTIONISRECTANGLE));
    owner->setProperty("gilampHRbLastPos",
                       qlonglong(ed->send(SCI_GETCURRENTPOS)));
    const intptr_t idle = ed->send(SCI_GETIDLESTYLING);
    owner->setProperty("gilampHRbIdleStyling", qlonglong(idle));
    if (idle != SC_IDLESTYLING_NONE)
        ed->send(SCI_SETIDLESTYLING, SC_IDLESTYLING_NONE);
    ed->setProperty("gilampSuppressRecolour", true);
    hRbApplySelection(owner, ed);   // selection end to the edge column now
    QTimer *timer = owner->findChild<QTimer *>(
        QStringLiteral("gilampHRbTimer"));
    if (!timer) {
        timer = new QTimer(owner);
        timer->setObjectName(QStringLiteral("gilampHRbTimer"));
        timer->setTimerType(Qt::PreciseTimer);
        QObject::connect(timer, &QTimer::timeout, owner,
                         [owner, ed, missedRelease] {
            if (!hRbActive(owner)) return;
            if (!(QGuiApplication::mouseButtons() & Qt::LeftButton)) {
                // Same debounce as the vertical step: a genuinely
                // missed release stops within 8 ticks.
                const int ticks = owner->property(
                    "gilampHRbNoButtonTicks").toInt() + 1;
                owner->setProperty("gilampHRbNoButtonTicks", ticks);
                if (ticks >= 8) { hRbStop(owner, ed); missedRelease(); }
                return;
            }
            owner->setProperty("gilampHRbNoButtonTicks", 0);
            const qint64 now = hRbClock().elapsed();
            const double dt = std::clamp(
                (now - owner->property("gilampHRbLastMs").toLongLong())
                    / 1000.0, 0.0, 0.25);
            owner->setProperty("gilampHRbLastMs", now);
            const int dir = owner->property("gilampHRbDir").toInt();
            const int speed = std::max(1, owner->property(
                "gilampHRbSpeed").toInt());
            double accum = owner->property("gilampHRbAccum").toDouble()
                         + dir * speed * dt;
            const int whole = int(accum);   // truncates toward zero
            if (whole == 0) {
                owner->setProperty("gilampHRbAccum", accum);
                return;
            }
            accum -= whole;
            const int before = int(ed->send(SCI_GETXOFFSET));
            // Clamp to the scrollbar range ourselves: the guard
            // would otherwise revert the scrollbar's own clamp
            // and the offset could run past the end forever.
            int target = std::max(0, before + whole);
            if (QScrollBar *hsb = ed->horizontalScrollBar())
                target = std::min(target, hsb->maximum());
            // The one intended x change during a drag: tell the
            // guard before making it, then adopt whatever the
            // scrollbar clamp actually allowed.
            dragXGuardExpect(owner, target);
            ed->send(SCI_SETXOFFSET, uintptr_t(target));
            const int actual = int(ed->send(SCI_GETXOFFSET));
            dragXGuardExpect(owner, actual);
            if (actual == before) accum = 0;   // at the scroll limit
            owner->setProperty("gilampHRbAccum", accum);
            if (actual != before) hRbApplySelection(owner, ed);
        });
    }
    const int interval = std::max(1, int(std::lround(
        1000.0 / std::clamp(fps, 24, 240))));
    timer->start(interval);
}

// Banner label with optical vertical centring. QLabel centres the
// font's ascent/descent box, but descent reserves space below the
// baseline that most glyphs never use, so the visible text mass
// sits high with a larger empty band under it. Shift the text down
// by half the excess descent over the space above the cap height,
// which centres cap-to-baseline instead. Truncation keeps a
// descender (the g in Editing, the y in Only) clear of the bottom
// edge. Height, colours and font are untouched; styleBanner and
// showToast still own those.
class BannerLabel final : public QLabel {
public:
    using QLabel::QLabel;

protected:
    void paintEvent(QPaintEvent *) override
    {
        const QFontMetricsF fm(font());
        int shift = qMax(0, int((fm.descent() - fm.ascent() + fm.capHeight()) / 2.0));
        // No descender glyph (File Saved, unlike Editing, Only or
        // Replaced String): nothing fills the reserved descent
        // space, so push further down, by half of a quarter
        // descent. A full quarter descent overshot.
        const QString descenders = QStringLiteral("gjpqy,;()[]{}Q");
        bool hasDescender = false;
        for (const QChar ch : text())
            if (descenders.contains(ch)) { hasDescender = true; break; }
        if (!hasDescender)
            shift += qMax(1, (qRound(fm.descent() / 4.0) + 1) / 2);
        QPainter painter(this);
        painter.setFont(font());
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(rect().translated(0, shift), Qt::AlignCenter, text());
    }
};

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
    edit->addAction(tr("Undo"),       QKeySequence::Undo,      this, [this]{ if (m_ed) { sci(SCI_UNDO); scheduleRecolour(this, m_ed, 40, [this]{ recolourVisible(m_ed, m_lang, m_theme); }); } });
    edit->addAction(tr("Redo"),       QKeySequence::Redo,      this, [this]{ if (m_ed) { sci(SCI_REDO); scheduleRecolour(this, m_ed, 40, [this]{ recolourVisible(m_ed, m_lang, m_theme); }); } });
    edit->addAction(tr("Cut"),        QKeySequence::Cut,       this, [this]{ if (m_ed) { sci(SCI_CUT); scheduleRecolour(this, m_ed, 40, [this]{ recolourVisible(m_ed, m_lang, m_theme); }); } });
    edit->addAction(tr("Copy"),       QKeySequence::Copy,      this, [this]{ if (m_ed) sci(SCI_COPY); });
    edit->addAction(tr("Paste"),      QKeySequence::Paste,     this, [this]{ if (m_ed && clipboardHasText()) { sci(SCI_PASTE); scheduleRecolour(this, m_ed, 40, [this]{ recolourVisible(m_ed, m_lang, m_theme); }); } });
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
    m_searchPanelAct = view->addAction(QString());
    m_searchPanelAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_B));
    connect(m_searchPanelAct, &QAction::triggered, this, &MainWindow::toggleSearchPanel);
    applyView();    // sets the three menu texts (no editor yet: nothing else happens)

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

    QMenu *help = menuBar()->addMenu(tr("Help"));
    help->addAction(tr("Credits"), this, &MainWindow::showCredits);

    // Central area: banners on top, then the editor/results splitter.
    auto *central = new QWidget(this);
    auto *vlay = new QVBoxLayout(central);
    vlay->setContentsMargins(0, 0, 0, 0);
    vlay->setSpacing(0);

    // Persistent stale banner: STAYS in the layout, keeps pushing text down. Unchanged.
    m_staleBanner = new BannerLabel(tr("Read Only Mode!"), central);
    m_staleBanner->setAlignment(Qt::AlignCenter);
    m_staleBanner->setAutoFillBackground(true);
    m_staleBanner->hide();
    vlay->addWidget(m_staleBanner);

    // Persistent root banner, directly under the stale banner: both
    // show when root's file also changes externally. Effective UID,
    // so sudo and setuid count, a dropped-privilege root does not.
    m_runningAsRoot = ::geteuid() == 0;
    m_rootBanner = new BannerLabel(tr("Editing as Root!"), central);
    m_rootBanner->setAlignment(Qt::AlignCenter);
    m_rootBanner->setAutoFillBackground(true);
    m_rootBanner->setVisible(m_runningAsRoot);
    styleBanner(m_rootBanner);
    vlay->addWidget(m_rootBanner);

    // Transient toast: floating overlay, NOT in the layout, so it never pushes text down.
    m_toast = new BannerLabel(central);
    m_toast->setAlignment(Qt::AlignCenter);
    m_toast->setAutoFillBackground(true);
    m_toast->setAttribute(Qt::WA_TransparentForMouseEvents); // clicks pass through to the editor
    m_toast->hide();
    // Deliberately NOT added to vlay.

    m_toastTimer = new QTimer(this);
    m_toastTimer->setSingleShot(true);
    connect(m_toastTimer, &QTimer::timeout, m_toast, &QLabel::hide);

    m_split = new PillSplitter(Qt::Vertical, central);
    m_split->setChildrenCollapsible(false);
    m_split->setHandleWidth(8);   // pill strip; applyStyles refines it from the thickness divisor
    vlay->addWidget(m_split, 1);

    setCentralWidget(central);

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
    // Filter on THIS window only (never app-wide): first Expose -> startEditorInit(), and for the whole session the raw
    // pointer events that the edge scrollbar grab needs (see eventFilter()).
    if (QWindow *w = windowHandle()) w->installEventFilter(this);
    // Safety net if no Expose ever arrives (started minimized, odd platform): still build the editor, just later.
    QTimer::singleShot(1000, this, &MainWindow::startEditorInit);
}

void MainWindow::startEditorInit()
{
    if (m_initStarted) return;
    m_initStarted = true;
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
    m_rbRenderTimer = new QTimer(this);
    m_rbRenderTimer->setTimerType(Qt::PreciseTimer);
    m_rbRenderTimer->setSingleShot(true);   // rubberRenderSchedule() arms it for the exact next deadline
    connect(m_rbRenderTimer, &QTimer::timeout, this, &MainWindow::rubberRenderTick);
    connect(m_ed, &ScintillaEditBase::savePointChanged, this, [this](bool){ updateTitle(); });
    connect(m_ed, &ScintillaEditBase::linesAdded, this, [this]{ updateLineMargin(); });
    // Any text change rewinds Scintilla's styled position to the edit, so the
    // next paint relexes everything below it and overwrites the contextual
    // custom styles (200..207) with plain lexer styles. The 40 ms recolour
    // timer then restored them one frame later: declaration keywords flashed
    // back to italic Keyword (local/function in Lua) and, the italic face
    // having a different advance, the whole line shifted and shifted back.
    // Flag the edit here; eventFilter() recolours before that paint instead.
    connect(m_ed, &ScintillaEditBase::modified, this,
            [this, ed = m_ed](Scintilla::ModificationFlags type, long, long, long,
                        const QByteArray &, long,
                        Scintilla::FoldLevel, Scintilla::FoldLevel) {
                if (static_cast<int>(type) & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT)) {
                    ed->setProperty("gilampRecolourBeforePaint", true);
                    // Plain text: quotes and brackets span lines, so the lexer must rescan.
                    if (!m_lang && !ed->property("gilampTextRescan").toBool()) {
                        ed->setProperty("gilampTextRescan", true);
                        // Deferred, and needed even if nothing below the edit repaints
                        // (a closer deleted at the very end of the file).
                        QTimer::singleShot(0, ed, [ed] {
                            ed->setProperty("gilampTextRescan", false);
                            const intptr_t length = ed->send(SCI_GETLENGTH);
                            if (length > 0) ed->send(SCI_COLOURISE, uintptr_t(length - 1), length);
                        });
                    }
                    if (!m_lang) ed->send(SCI_PRIVATELEXERCALL, kTextChanged, 0);
                }
            });
    // Plain text: an edit can change colours above it (a closer typed or removed), and
    // Scintilla restyles only from the edit down. Ask for the edited line once the
    // change is complete; TextLexer then repaints upwards as far as it needs.
    connect(m_ed, &ScintillaEditBase::modified, this,
            [this](Scintilla::ModificationFlags type, Scintilla::Position position) {
                if (m_lang || !(static_cast<int>(type) & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT))) return;
                sci(SCI_PRIVATELEXERCALL, kTextChanged, 0);
                const bool queued = property("gilampTextEdit").isValid();
                if (!queued || position < property("gilampTextEdit").toLongLong())
                    setProperty("gilampTextEdit", qlonglong(position));
                if (queued) return;
                QTimer::singleShot(0, this, [this]{
                    const intptr_t length = sci(SCI_GETLENGTH);
                    const intptr_t at = std::min<intptr_t>(property("gilampTextEdit").toLongLong(), length - 1);
                    setProperty("gilampTextEdit", QVariant());
                    if (!m_lang && at >= 0) sci(SCI_COLOURISE, uintptr_t(at), at + 1);
                });
            });
    if (QScrollBar *vsb = m_ed->verticalScrollBar())
        connect(vsb, &QScrollBar::valueChanged, this, [this](int){ scheduleRecolour(this, m_ed, 40, [this]{ recolourVisible(m_ed, m_lang, m_theme); }); });
    if (QScrollBar *hsb = m_ed->horizontalScrollBar())
        connect(hsb, &QScrollBar::valueChanged, this, [this, hsb](int value) {
            // X-offset guard enforcement (see dragXGuardStart).
            // valueChanged fires synchronously inside Scintilla's
            // SetHorizontalScrollPos, before paint, so reverting
            // here means the snapped offset is never shown. This
            // also catches Scintilla's internal scroll-tick replay,
            // which no event filter can see.
            if (hRbActive(this)) scrollBoost();
            if (!property("gilampDragXGuard").toBool()) return;
            if (hsb->isSliderDown()) {
                // The user is dragging the thumb themselves; that
                // is an intended scroll, adopt it.
                setProperty("gilampDragXOffset", value);
                return;
            }
            if (!(QGuiApplication::mouseButtons() & Qt::LeftButton)
                    && !property("gilampDragXRelease").toBool()) {
                // No drag in progress (missed release, drag-drop
                // finished outside): disarm rather than fight the
                // next keyboard/wheel scroll. During the release
                // itself gilampDragXRelease keeps the guard armed,
                // because ButtonUp's EnsureCaretVisible is exactly
                // one of the snaps being prevented.
                dragXGuardStop(this);
                return;
            }
            int expected = property("gilampDragXOffset").toInt();
            if (expected > hsb->maximum()) {
                // Range shrank under the drag (resize, shorter
                // lines): adopt the clamp instead of fighting it.
                expected = hsb->maximum();
                setProperty("gilampDragXOffset", expected);
            }
            if (value != expected)
                sci(SCI_SETXOFFSET, uintptr_t(expected));
        });
    scheduleRecolour(this, m_ed, 0, [this]{ recolourVisible(m_ed, m_lang, m_theme); });
    // Every document needs a lexer, plain text included. Without one, idle styling
    // never advances and spins a core. setLanguageFor() skips plain -> plain, so set it here.
    applyLexer();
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

void MainWindow::applyTheme()
{
    // Whole window from ONE palette: menu bar, dialogs, editor chrome.
    m_theme = Theme::builtin(m_cfg.theme);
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
    if (m_runningAsRoot)
        styleBanner(m_rootBanner);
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
    // Cache one page of line layouts. Extending a selection invalidates the whole visible
    // selection, so drag-select repainting re-lays-out every visible line per step without this.
    sci(SCI_SETLAYOUTCACHE, SC_CACHE_PAGE);

    m_ed->installEventFilter(this);
    m_ed->viewport()->installEventFilter(this);
}

bool MainWindow::eventFilter(QObject *o, QEvent *e)
{
    if (!m_initStarted && e->type() == QEvent::Expose && o == windowHandle() && windowHandle()->isExposed()) {
        QTimer::singleShot(0, this, &MainWindow::startEditorInit);   // after this Expose has been handled (= window painted)
        return false;
    }

    // Synthetic ButtonUp at the caret point: clears Scintilla's drag
    // state without reselecting from wherever the real pointer is.
    const auto syntheticReleaseAtCaret = [this] {
        if (!m_ed) return;
        QWidget *vp = m_ed->viewport();
        const intptr_t caret = sci(SCI_GETCURRENTPOS);
        const QPoint localVp(
            std::clamp(int(sci(SCI_POINTXFROMPOSITION, 0, caret)),
                       0, std::max(0, vp->width() - 1)),
            std::clamp(int(sci(SCI_POINTYFROMPOSITION, 0, caret)),
                       0, std::max(0, vp->height() - 1)));
        QMouseEvent synthetic(QEvent::MouseButtonRelease,
                              QPointF(localVp),
                              QPointF(vp->mapToGlobal(localVp)),
                              Qt::LeftButton, Qt::NoButton,
                              QGuiApplication::keyboardModifiers());
        // Must go to the viewport, not m_ed: QAbstractScrollArea
        // ignores mouse events delivered to the scroll area itself
        // and only remaps viewport events to mouseReleaseEvent.
        // Sending to m_ed left Scintilla's mouse capture alive, so
        // hover kept extending the selection after release.
        // ButtonUp ends in EnsureCaretVisible, which would snap
        // the view sideways to a short caret line; the x guard
        // stays armed for the release, then disarms.
        const int offsetBefore = int(sci(SCI_GETXOFFSET));
        setProperty("gilampDragSynthetic", true);
        setProperty("gilampDragXRelease", true);
        QApplication::sendEvent(vp, &synthetic);
        setProperty("gilampDragSynthetic", false);
        setProperty("gilampDragXRelease", false);
        if (int(sci(SCI_GETXOFFSET)) != offsetBefore)
            sci(SCI_SETXOFFSET, uintptr_t(offsetBefore));
        dragXGuardStop(this);
    };

    // Missed release: the pointer was released on another screen, so
    // no Release ever arrived and QGuiApplication::mouseButtons()
    // still reports Left held (hence noBtn never trips in
    // rubberStep). But the return Move events tell the truth:
    // buttons has no Left. Trust the event over the stuck app
    // state. Finish exactly like a release and swallow the move,
    // or Scintilla, which still thinks its drag is active, receives
    // the hover move and pulls the selection end to the returned
    // cursor while the RB timer keeps forcing it to the edge line.
    if (m_ed && m_rbDown && e->type() == QEvent::MouseMove
            && !(static_cast<QMouseEvent *>(e)->buttons()
                 & Qt::LeftButton)) {
        rubberStop();
        hRbStop(this, m_ed);
        m_rbDown = false;
        syntheticReleaseAtCaret();
        return true;
    }

    if (m_rbBufferActive && !m_rbBufferRendering && m_ed
            && o == m_ed->viewport() && e->type() == QEvent::Paint)
        return true;   // overlay is presenting; Scintilla paints only into the pixmap

    // Recolour an edit before Scintilla paints it (see the modified
    // connection in initEditor): this filter runs ahead of the viewport's
    // paintEvent, and recolourVisible() marks the scanned range styled, so
    // the paint's own lexing cannot overwrite the custom styles again.
    // The queued 40 ms run is then redundant; gilampRecolourSkip tells it
    // so (scheduleRecolour clears the skip if a new request arrives after
    // this flush, as that request is not covered by it). No m_lang means
    // no contextual paint to protect, so plain text keeps the old path.
    if (m_ed && m_lang && !m_rbBufferActive && o == m_ed->viewport()
            && e->type() == QEvent::Paint
            && m_ed->property("gilampRecolourBeforePaint").toBool()) {
        m_ed->setProperty("gilampRecolourBeforePaint", false);
        if (m_ed->property("gilampRecolourPending").toBool())
            m_ed->setProperty("gilampRecolourSkip", true);
        recolourVisible(m_ed, m_lang, m_theme);
    }

    if (m_ed && (o == m_ed || o == m_ed->viewport())
            && (e->type() == QEvent::KeyPress || e->type() == QEvent::Wheel
                || e->type() == QEvent::MouseButtonRelease || e->type() == QEvent::Resize))
        scheduleRecolour(this, m_ed, 40, [this]{ recolourVisible(m_ed, m_lang, m_theme); });

    // Ctrl+V / Shift+Insert straight to Scintilla (not through the Edit menu): same empty-clipboard rule
    if (m_ed && o == m_ed && e->type() == QEvent::KeyPress
            && static_cast<QKeyEvent *>(e)->matches(QKeySequence::Paste) && !clipboardHasText())
        return true;
    if (m_ed && e->type() == QEvent::ContextMenu && (o == m_ed || o == m_ed->viewport())) {
        showEditorMenu(static_cast<QContextMenuEvent *>(e));
        return true;
    }
    if (m_ed && (o == m_ed || o == m_ed->viewport()) && e->type() == QEvent::Resize) {
        if (m_rbFrac && o == m_ed->viewport()) {
            // The taller viewport changes the scrollbar range, which queues
            // a relayout that would reset the viewport geometry. Re-assert
            // the taller geometry synchronously, before it can present.
            // The viewport itself never shifts; the overlay carries the
            // fractional offset.
            QWidget *vp = m_ed->viewport();
            if (vp->width() == m_rbVpGeom.width()
                    && (vp->height() == m_rbVpGeom.height()
                        || vp->height() == m_rbVpGeom.height() + m_rbLineH)) {
                const QRect want(m_rbVpGeom.x(), m_rbVpGeom.y(),
                                 m_rbVpGeom.width(),
                                 m_rbVpGeom.height() + m_rbLineH);
                if (vp->geometry() != want) vp->setGeometry(want);
                if (m_rbBufferActive && m_rbOverlay)
                    m_rbOverlay->setGeometry(m_rbVpGeom.x(),
                                            m_rbVpGeom.y() - m_rbBufferOffsetPx,
                                            m_rbVpGeom.width(),
                                            m_rbVpGeom.height() + m_rbLineH
                                                + 32 * m_rbLineH);
            } else {
                // Genuine resize mid-drag: the captured pixmap no longer
                // matches. Adopt the new normal geometry and continue
                // in whole-line mode for the rest of the drag.
                m_rbVpGeom = vp->geometry();
                rubberFracEnd(false);
            }
        }
        syncHScrollInset();
    }
    if (m_ed && (o == m_ed->viewport() || o == m_ed)) {
        QWidget *vp = m_ed->viewport();
        const auto vpPos = [&](const QMouseEvent *me) {
            // A press/move on the one-pixel edge strip can be delivered
            // to the scroll area instead of the viewport. Normalize to
            // viewport coords either way, or m_rbDown stays false and
            // Scintilla's slow drag autoscroll owns the whole drag.
            return o == vp ? me->position().toPoint()
                           : vp->mapFrom(m_ed, me->position().toPoint());
        };
        // Scintilla horizontal RB scroll is disabled and replaced by
        // our own (hRbStart): clamp every drag point Scintilla sees
        // inside the text area. Its autoscroll timer replays the
        // last point it received, so if that point is never beyond
        // the edge, the selection end can never jump to a long
        // line's end and the x offset never moves during a drag.
        // Keyboard, wheel and scrollbar horizontal scrolling are
        // untouched.
        const auto clampDragX = [this, vp](int x) {
            int margins = 0;
            for (int m = 0; m < 3; ++m) margins += int(sci(SCI_GETMARGINWIDTHN, m));
            // The right point alone being inside is not enough:
            // Scintilla rounds it to a character boundary, up to
            // half a character beyond the point. At width - 4 that
            // boundary could still reach the right edge, triggering
            // its slop shift sideways, which the timer replay then
            // reversed through the anchor adjustment: the visible
            // 2-3 character jump and return. Keep the right boundary
            // itself clear of the edge.
            // The left side must not mirror this: text starts at
            // margins + 1, so margins + 2 + charW / 2 is already in
            // the right half of the first character and rounds to
            // after it, making the first character unselectable.
            // margins + 2 is in its left half and rounds to the
            // line start, whose boundary sits exactly on the text
            // edge; that does not trigger the slop shift. When
            // scrolled sideways a straddling boundary can still
            // make EnsureCaretVisible try to shift, but the x guard
            // / sendClamped revert that like a short line's.
            int charW = int(sci(SCI_TEXTWIDTH, STYLE_DEFAULT,
                                reinterpret_cast<intptr_t>("M")));
            if (charW <= 0) charW = 8;
            const int lo = margins + 2;
            const int hi = std::max(lo, vp->width() - 2 - charW / 2);
            return std::clamp(x, lo, hi);
        };
        // A clamped synthetic event should never move the view
        // sideways. If Scintilla shifts the x offset while handling
        // it anyway (anchor adjustment, a tab straddling the edge),
        // undo that shift synchronously, before any paint can show
        // the jumped state.
        const auto sendClamped = [this, vp](QMouseEvent *synthetic) {
            const int offsetBefore = int(sci(SCI_GETXOFFSET));
            setProperty("gilampDragSynthetic", true);
            QApplication::sendEvent(vp, synthetic);
            setProperty("gilampDragSynthetic", false);
            if (int(sci(SCI_GETXOFFSET)) != offsetBefore)
                sci(SCI_SETXOFFSET, uintptr_t(offsetBefore));
        };
        switch (e->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick: {
            if (property("gilampDragSynthetic").toBool()) break;
            const auto *me = static_cast<QMouseEvent *>(e);
            int margins = 0;                                   // presses on the gutter keep Scintilla's line-select behaviour
            for (int m = 0; m < 3; ++m) margins += int(sci(SCI_GETMARGINWIDTHN, m));
            if (me->button() == Qt::LeftButton) {
                hRbStop(this, m_ed);
                // Pin the x offset for the whole drag, gutter
                // line-select included: selecting a short line
                // that is scrolled out of view must not snap the
                // view back to it, with or without RB scrolling.
                dragXGuardStart(this, m_ed);
            } else {
                dragXGuardStop(this);
            }
            m_rbDown = me->button() == Qt::LeftButton && vpPos(me).x() >= margins;
            if (m_rbDown && vpPos(me).x() != clampDragX(vpPos(me).x())) {
                // Press in the edge strip: Scintilla would store this
                // point and its timer would replay it, creeping the
                // view sideways. Give it the clamped press instead;
                // the synthetic flag lets it straight through.
                const QPoint clamped(clampDragX(vpPos(me).x()), vpPos(me).y());
                QMouseEvent synthetic(e->type(),
                                      QPointF(clamped),
                                      QPointF(vp->mapToGlobal(clamped)),
                                      Qt::LeftButton, me->buttons(),
                                      me->modifiers());
                sendClamped(&synthetic);
                return true;
            }
            break;
        }
        case QEvent::MouseMove: {
            const auto *me = static_cast<QMouseEvent *>(e);
            if (property("gilampDragSynthetic").toBool()
                    || property("gilampHRbSynthetic").toBool()) {
                break;   // our own clamped move: straight to Scintilla
            }
            if (!m_rbDown || !(me->buttons() & Qt::LeftButton)) break;
            // The viewport never shifts, so event y is already in
            // visible-area coords; only the overlay carries the offset.
            const QPoint p = vpPos(me);
            int y = p.y();
            const int visibleH = m_rbFrac ? m_rbVpGeom.height()
                                           : vp->height();
            // Beyond the left/right edge starts our horizontal RB,
            // symmetric with beyond the top/bottom for vertical.
            // The gutter is inside, so dragging there still selects
            // to the line start without scrolling.
            const int hDir = p.x() >= vp->width() ? 1
                           : p.x() < 0 ? -1 : 0;
            const auto startHorizontal = [this, vp, me, syntheticReleaseAtCaret]
                                         (int dir, int startY) {
                hRbStart(this, m_ed, dir, startY, me->modifiers(),
                         m_cfg.rubberHorizontalSpeed, m_cfg.rubberFps,
                         [this, syntheticReleaseAtCaret] {
                             m_rbDown = false;
                             syntheticReleaseAtCaret();
                         });
                scrollBoost();
            };
            if (hRbActive(this)) {
                const int dir = property("gilampHRbDir").toInt();
                const bool backInside = dir > 0
                    ? p.x() < vp->width() - 4 : p.x() >= 4;
                if (!backInside) {
                    // The vertical view is not moving, so vertical
                    // selection stays available: the row follows
                    // the pointer, clamped to the visible rows,
                    // while horizontal RB keeps scrolling. The
                    // selection is applied (and shown) on the new
                    // row immediately, not just on the next tick.
                    bool changed = false;
                    if (hDir != 0 && hDir != dir) {
                        // Jumped straight to the opposite edge:
                        // reverse. The stored replay point is on
                        // the old edge, so force a fresh synthetic
                        // move at the new one.
                        setProperty("gilampHRbDir", hDir);
                        setProperty("gilampHRbAccum", 0.0);
                        setProperty("gilampHRbLastMs", hRbClock().elapsed());
                        setProperty("gilampHRbSyntheticY", -100000);
                        changed = true;
                    }
                    const int clampedY = std::clamp(
                        p.y(), 0, std::max(0, vp->height() - 1));
                    if (clampedY != property("gilampHRbY").toInt()) {
                        setProperty("gilampHRbY", clampedY);
                        changed = true;
                    }
                    if (changed) hRbApplySelection(this, m_ed);
                    return true;
                }
                hRbStop(this, m_ed);
                scheduleRecolour(this, m_ed, 0,
                                 [this]{ recolourVisible(m_ed, m_lang, m_theme); });
                // Fall through: this move is judged normally, so it
                // can start vertical RB if it is beyond the top or
                // bottom, exactly like coming back inside vertically.
            }
            if (m_rbScrolling) {
                // Hysteresis: within 4 px inside an edge still counts as
                // outside while scrolling, so jitter at the boundary cannot
                // stop and restart the drag and reset the gear clock.
                if (y >= 0 && y < visibleH && (y < 4 || y >= visibleH - 4))
                    y = y < 4 ? -1 : visibleH;
                if (y < 0 || y >= visibleH) {
                    const QPoint pos(p.x(), y);
                    if (pos.x() != m_rbMouse.x() && !m_rbMouseDirty) {
                        m_rbMouseDirty = true;   // selection column follows x, applied at the next render
                        m_rbMouse = pos;
                    } else m_rbMouse = pos;
                    return true;   // horizontal movement denied until over
                }
                rubberStop();   // back inside vertically
            } else if (y < 0 || y >= visibleH) {
                if (hDir != 0) {
                    // Diagonal jump beyond both edges in one move:
                    // the larger overshoot wins the axis.
                    const int dx = hDir > 0 ? p.x() - vp->width() + 1 : -p.x();
                    const int dy = y < 0 ? -y : y - visibleH + 1;
                    if (dx > dy) {
                        startHorizontal(hDir,
                                        std::clamp(y, 0, visibleH - 1));
                        return true;
                    }
                }
                rubberStart(QPoint(p.x(), y));
                return true;    // swallow: Scintilla's own autoscroll depends on mouse distance and moves in whole-line jumps
            }
            if (hDir != 0) {
                startHorizontal(hDir, std::clamp(y, 0, visibleH - 1));
                return true;
            }
            // Every drag move goes to Scintilla as a clamped
            // synthetic copy, edge rows included, so selecting
            // vertically onto the top/bottom visible line (or a
            // short line scrolled out of view) updates and shows
            // the selection at once. The stored replay point stays
            // inside, and the x guard reverts any sideways shift
            // EnsureCaretVisible tries, including on the internal
            // tick replay. Word, rectangular and multi selection
            // all keep working because Scintilla still drives
            // the drag.
            {
                const QPoint clamped(clampDragX(p.x()), y);
                QMouseEvent synthetic(QEvent::MouseMove,
                                      QPointF(clamped),
                                      QPointF(vp->mapToGlobal(clamped)),
                                      Qt::NoButton, me->buttons(),
                                      me->modifiers());
                sendClamped(&synthetic);
                return true;
            }
        }
        case QEvent::MouseButtonRelease: {
            if (property("gilampDragSynthetic").toBool()) break;
            const auto *me = static_cast<QMouseEvent *>(e);
            const bool wasScrolling = m_rbScrolling;
            const bool wasHorizontal = hRbActive(this);
            const bool wasDown = m_rbDown;
            rubberStop(); hRbStop(this, m_ed); m_rbDown = false;
            if (wasScrolling || wasHorizontal) {
                // Scintilla still thinks its drag is active. The real
                // release point is outside, and after the settle scroll
                // ButtonUp would reselect from it and take the newly
                // exposed edge line. Give it ButtonUp at the caret
                // point instead, so capture/drag state still clears,
                // and swallow the outside release.
                syntheticReleaseAtCaret();
                return true;
            }
            if (me->button() == Qt::LeftButton
                    && property("gilampDragXGuard").toBool()) {
                // Every left release is delivered as a clamped
                // synthetic copy with the guard still armed:
                // ButtonUp reselects from the release point and
                // ends in EnsureCaretVisible, which snaps the view
                // sideways to a short caret line even when the
                // release itself is inside. A gutter press keeps
                // its margin x so line-select release behaviour is
                // unchanged; only y is clamped to the visible rows.
                int margins = 0;
                for (int m = 0; m < 3; ++m)
                    margins += int(sci(SCI_GETMARGINWIDTHN, m));
                const QPoint p = vpPos(me);
                const QPoint clamped(
                    wasDown || p.x() >= margins ? clampDragX(p.x())
                                                : p.x(),
                    std::clamp(p.y(), 0,
                               std::max(0, vp->height() - 1)));
                QMouseEvent synthetic(QEvent::MouseButtonRelease,
                                      QPointF(clamped),
                                      QPointF(vp->mapToGlobal(clamped)),
                                      Qt::LeftButton, Qt::NoButton,
                                      me->modifiers());
                setProperty("gilampDragXRelease", true);
                sendClamped(&synthetic);
                setProperty("gilampDragXRelease", false);
                dragXGuardStop(this);
                return true;
            }
            dragXGuardStop(this);
            break;
        }
        default: break;
        }
    }

    // --- Edge scrollbar grab (Fitts's law) ------------------------------------------------
    // On Sway/qtile (wlroots) the pointer at the absolute right/bottom screen edge is reported as x == width()
    // (or y == height()): just OUTSIDE the surface. Qt then routes it to the top-level instead of the scrollbar,
    // so the bar never sees it. Pointer events are therefore judged by GEOMETRY on the raw QWindow event, before
    // Qt picks a receiver: a left press on a scrollbar (or up to 2px beyond its outer edge) starts a thumb drag
    // that we drive ourselves, and the matching moves/release are consumed the same way.
    // Cost: the filter sits on this window only (never app-wide); events other than pointer/resize/activation
    // return at the switch; a mouse move far from both bars costs a few integer compares, and QStyle is only
    // asked once the pointer really is over a bar.
    if (m_ed) {
        const QEvent::Type et = e->type();
        QScrollBar *sb  = m_ed->verticalScrollBar();
        QScrollBar *hsb = m_ed->horizontalScrollBar();
        QScrollBar *rsb = m_results ? m_results->verticalScrollBar() : nullptr;   // Ctrl+B results list

        // A re-tile under a stationary pointer may deliver no move/enter: re-check the cursor afterwards.
        if (et == QEvent::Resize || et == QEvent::WindowActivate) {
            if (o == windowHandle() || o == m_ed || o == m_ed->viewport() || o == sb || o == hsb || o == rsb)
                QTimer::singleShot(0, this, &MainWindow::refreshScrollCursor);
            return QMainWindow::eventFilter(o, e);
        }
        if (o != windowHandle()) return QMainWindow::eventFilter(o, e);   // pointer work: the raw window event only

        // Handle hover from geometry, not native :hover (which needs the pointer delivered to the bar and inside the
        // handle rect; neither holds at the edge columns). Driven through an edgeHover property, repainted only on
        // transitions.
        const auto setEdgeHover = [](QScrollBar *bar, bool on) {
            if (!bar || bar->property("edgeHover").toBool() == on) return;
            bar->setProperty("edgeHover", on);   // read by EditorScrollStyle when painting
            bar->update();
        };
        const auto clearEdgeHover = [&] {
            setEdgeHover(sb, false);
            setEdgeHover(hsb, false);
            setEdgeHover(rsb, false);
            setScrollCursorOverride(false);
        };
        // Handle and groove rects of a bar; returns upsideDown.
        const auto geom = [](QScrollBar *bar, Qt::Orientation orient, QRect &handle, QRect &groove) {
            QStyleOptionSlider opt;
            opt.initFrom(bar);
            opt.orientation = orient;
            opt.minimum = bar->minimum();
            opt.maximum = bar->maximum();
            opt.sliderPosition = bar->sliderPosition();
            opt.sliderValue = bar->value();
            opt.singleStep = bar->singleStep();
            opt.pageStep = bar->pageStep();
            opt.upsideDown = bar->invertedAppearance();
            opt.rect = bar->rect();
            handle = bar->style()->subControlRect(QStyle::CC_ScrollBar, &opt, QStyle::SC_ScrollBarSlider, bar);
            groove = bar->style()->subControlRect(QStyle::CC_ScrollBar, &opt, QStyle::SC_ScrollBarGroove, bar);
            if (groove.isEmpty()) groove = bar->rect();
            return opt.upsideDown;
        };
        // Pointer position (global) relative to a bar's top-left.
        const auto inBar = [](QScrollBar *bar, const QPointF &gp) {
            const QPoint org = bar->mapToGlobal(QPoint(0, 0));
            return QPoint(int(gp.x() - org.x()), int(gp.y() - org.y()));
        };
        // The bottom strip below the horizontal bar only counts while the bar is flush with the window bottom: with
        // the results panel open the bar is internal and bottom-edge clicks belong to the panel.
        const auto hFlush = [&] { return hsb->mapTo(this, QPoint(0, hsb->height())).y() >= height() - 2; };

        // Where is the pointer? Both tests are plain integer compares on the bar rectangles.
        const auto overVBar = [](QScrollBar *bar, const QPoint &p) {   // whole bar plus 2px beyond its outer (right) edge
            return p.x() >= 0 && p.x() < bar->width() + 2 && p.y() >= 0 && p.y() < bar->height();
        };
        const auto overHBar = [&](const QPoint &p, bool strict) {   // strict: the press zone (right of the gutter inset, strip only when flush)
            const int below = (!strict || hFlush()) ? 2 : 0;
            return p.y() >= 0 && p.y() < hsb->height() + below && p.x() >= (strict ? m_hInset : 0) && p.x() < hsb->width();
        };

        const auto updateEdgeHover = [&](const QPointF &gp, Qt::MouseButtons buttons, bool press = false) {
            bool overV = false, overH = false, overR = false;   // whole bar, for the cursor; hover below is handle-only
            bool vHover = m_vScrollDragging, hHover = m_hScrollDragging, rHover = m_rScrollDragging;
            if (sb && sb->isVisible()) {
                const QPoint p = inBar(sb, gp);
                if (overVBar(sb, p)) {
                    overV = true;
                    if (!vHover) {
                        QRect h, g; geom(sb, Qt::Vertical, h, g);
                        vHover = p.y() >= h.top() && p.y() < h.top() + h.height();
                    }
                }
            }
            if (rsb && rsb->isVisible()) {
                const QPoint p = inBar(rsb, gp);
                if (overVBar(rsb, p)) {
                    overR = true;
                    if (!rHover) {
                        QRect h, g; geom(rsb, Qt::Vertical, h, g);
                        rHover = p.y() >= h.top() && p.y() < h.top() + h.height();
                    }
                }
            }
            if (hsb && hsb->isVisible()) {
                const QPoint p = inBar(hsb, gp);
                if (overHBar(p, false)) {
                    overH = true;
                    if (!hHover && p.x() >= m_hInset) {
                        QRect h, g; geom(hsb, Qt::Horizontal, h, g);
                        hHover = p.x() >= h.left() && p.x() < h.left() + h.width();
                    }
                }
            }
            setEdgeHover(sb, vHover);
            setEdgeHover(hsb, hHover);
            setEdgeHover(rsb, rHover);
            // Arrow over the bars from geometry, not Qt's widget-under-mouse state (stale at the edge columns after a
            // retile). A text-selection drag over a bar keeps its I-beam: only engage with no buttons held, on the
            // press, or during our own edge drag.
            const bool edgeDrag = (m_vScrollDragging || m_hScrollDragging || m_rScrollDragging) && (buttons & Qt::LeftButton);
            setScrollCursorOverride(edgeDrag || ((overV || overH || overR) && (buttons == Qt::NoButton || press)));
        };

        // Thumb value for a pointer coordinate along the bar (offset keeps the thumb from jumping when grabbed on it).
        const auto driveBar = [&](QScrollBar *bar, Qt::Orientation orient, int pos, int offset) {
            QRect h, g;
            const bool upsideDown = geom(bar, orient, h, g);
            const bool vert = orient == Qt::Vertical;
            const int span = qMax(1, (vert ? g.height() - h.height() : g.width() - h.width()));
            const int v = pos - offset - (vert ? g.top() : g.left());
            const int before = bar->value();
            bar->setValue(QStyle::sliderValueFromPosition(bar->minimum(), bar->maximum(), v, span, upsideDown));
            if (bar->value() != before) scrollBoost();
        };
        const auto startDrag = [&](QScrollBar *bar, Qt::Orientation orient, int pos) {
            QRect h, g;
            geom(bar, orient, h, g);
            const bool vert = orient == Qt::Vertical;
            const int start = vert ? h.top() : h.left(), len = vert ? h.height() : h.width();
            const bool onHandle = pos >= start && pos < start + len;
            const int offset = onHandle ? pos - start : len / 2;   // on the thumb: no jump; elsewhere: centre it under the pointer
            int &dragOffset = bar == rsb ? m_rScrollDragOffset : vert ? m_vScrollDragOffset : m_hScrollDragOffset;
            bool &dragging = bar == rsb ? m_rScrollDragging : vert ? m_vScrollDragging : m_hScrollDragging;
            dragOffset = offset;
            dragging = true;
            scrollBoost();
            setEdgeHover(bar, true);
            bar->setSliderDown(true);
            driveBar(bar, orient, pos, offset);
        };
        const auto endDrag = [&](QScrollBar *bar, bool vert) {
            (bar == rsb ? m_rScrollDragging : vert ? m_vScrollDragging : m_hScrollDragging) = false;
            if (bar) bar->setSliderDown(false);
        };

        switch (et) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease: {
            const auto *me = static_cast<QMouseEvent *>(e);
            const QPointF gp = me->globalPosition();
            if (!m_rbScrolling || et != QEvent::MouseMove)   // pointer is outside the viewport; bars aren't hovered
                updateEdgeHover(gp, me->buttons(), et == QEvent::MouseButtonPress);

            if (et == QEvent::MouseButtonPress || et == QEvent::MouseButtonDblClick) {
                if (me->button() != Qt::LeftButton) break;
                if (sb && sb->isVisible()) {
                    const QPoint p = inBar(sb, gp);
                    if (overVBar(sb, p)) { startDrag(sb, Qt::Vertical, p.y()); return true; }
                }
                if (rsb && rsb->isVisible()) {
                    const QPoint p = inBar(rsb, gp);
                    if (overVBar(rsb, p)) { startDrag(rsb, Qt::Vertical, p.y()); return true; }
                }
                if (hsb && hsb->isVisible()) {
                    const QPoint p = inBar(hsb, gp);
                    if (overHBar(p, true)) { startDrag(hsb, Qt::Horizontal, p.x()); return true; }
                }
            } else if (et == QEvent::MouseMove) {
                if (m_vScrollDragging || m_hScrollDragging || m_rScrollDragging) {
                    if (!(me->buttons() & Qt::LeftButton)) {   // release missed outside
                        endDrag(sb, true); endDrag(hsb, false); endDrag(rsb, true);
                        break;
                    }
                    // Event position, not QCursor::pos(): the latter is clamped/stale at the surface boundary on Wayland.
                    if (m_vScrollDragging && sb)  driveBar(sb,  Qt::Vertical,   inBar(sb,  gp).y(), m_vScrollDragOffset);
                    if (m_hScrollDragging && hsb) driveBar(hsb, Qt::Horizontal, inBar(hsb, gp).x(), m_hScrollDragOffset);
                    if (m_rScrollDragging && rsb) driveBar(rsb, Qt::Vertical,   inBar(rsb, gp).y(), m_rScrollDragOffset);
                    return true;
                }
            } else {   // MouseButtonRelease
                if (m_vScrollDragging || m_hScrollDragging || m_rScrollDragging) {
                    endDrag(sb, true); endDrag(hsb, false); endDrag(rsb, true);
                    updateEdgeHover(gp, me->buttons());
                    return true;
                }
            }
            break;
        }
        case QEvent::Enter:
            updateEdgeHover(static_cast<QSinglePointEvent *>(e)->globalPosition(), Qt::NoButton);
            break;
        case QEvent::Leave:
        case QEvent::WindowDeactivate:
            clearEdgeHover();
            break;
        default: break;
        }
    }

    return QMainWindow::eventFilter(o, e);
}

double MainWindow::rubberSpeedAt(double t) const
{
    const double s = std::max(1.0, double(m_cfg.rubberSpeed));
    if (t < 3.0) return s;                                       // gear 1
    if (t < 8.0) return s * std::max(1.0, m_cfg.rubberGear2);    // gear 2, after 3 s
    return s * std::max(1.0, m_cfg.rubberGear3);                 // gear 3, 5 s after gear 2
}

// Scroll-drag CPU boost (Linux utilization clamping). Asks the scheduler to
// treat the calling (GUI) thread as at least this busy, so schedutil raises the
// CPU clock at once instead of ramping up. Needs no privileges and leaves the
// priority alone. A kernel without uclamp refuses the call, which is harmless.
static void setUiUtilMin(bool boost)
{
#ifdef Q_OS_LINUX
    constexpr uint32_t kBoost = 768;   // out of 1024
    struct {
        uint32_t size, policy; uint64_t flags; int32_t nice; uint32_t priority;
        uint64_t runtime, deadline, period; uint32_t utilMin, utilMax;
    } attr{};
    attr.size = sizeof(attr);
    attr.flags = 0x08 | 0x10 | 0x20;   // keep policy, keep params, set util min
    attr.utilMin = boost ? kBoost : uint32_t(-1);   // -1: back to the default
    if (syscall(SYS_sched_setattr, 0, &attr, 0) != 0 && !boost) {
        attr.utilMin = 0;   // kernels before 5.11 do not accept -1
        syscall(SYS_sched_setattr, 0, &attr, 0);
    }
#else
    Q_UNUSED(boost);
#endif
}

void MainWindow::scrollBoost()
{
    auto *watch = findChild<QTimer *>(QStringLiteral("scrollBoostWatch"));
    if (!watch) {
        watch = new QTimer(this);
        watch->setObjectName(QStringLiteral("scrollBoostWatch"));
        watch->setSingleShot(true);
        watch->setInterval(500);
        // Ends on lack of movement, not on a mouse release, which may never
        // arrive (seen on Wayland).
        connect(watch, &QTimer::timeout, this, []{ setUiUtilMin(false); });
    }
    if (!watch->isActive()) setUiUtilMin(true);
    watch->start();
}

void MainWindow::rubberStart(const QPoint &pos)
{
    if (!m_ed || m_rbScrolling) return;
    m_rbScrolling = true;
    scrollBoost();
    m_rbMouse = pos;
    m_rbMouseDirty = false;
    m_rbAccum = 0;
    m_rbClock.start();
    m_rbLastTickT = 0;
    m_rbNoButtonTicks = 0;
    m_ed->setProperty("gilampSuppressRecolour", true);

    // No fold-block relation highlight for the drag: with marker highlight
    // on, Scintilla keeps re-finding the smallest folding block containing
    // the caret, the enclosing function or similar, as the selection end
    // moves line by line, and repaints its fold markers highlighted. The
    // fold strip itself stays; only the relation colour goes. rubberStop
    // restores it before the release repaint. No getter exists for this
    // setting and setupMargins always enables it, so restoring to enabled
    // is exact.
    sci(SCI_MARKERENABLEHIGHLIGHT, 0);
    m_rbFoldHighlightOff = true;

    // No caret line highlight for the drag either: the tint is
    // painted into the edge band under the selection as each line
    // becomes the caret line, and the ring then carries it along
    // with the line, leaving a dark outline on selected lines in
    // motion. Off before capture, so no highlighted line enters
    // the ring. rubberStop restores it before the release repaint;
    // applyStyles always enables it, so restoring to enabled is exact.
    sci(SCI_SETCARETLINEVISIBLE, 0);
    m_rbCaretLineOff = true;

    rubberFracBegin();

    // Fast path for the common case (one stream selection): SCI_SETCURRENTPOS claims the
    // primary selection on every call, copying the whole selected text each line step, so
    // cost grows with the selection. SCI_SETSELECTIONNCARET moves the same caret without
    // claiming; rubberStop() does one final SETCURRENTPOS to claim it once. Rectangular and
    // line selections need SETCURRENTPOS semantics and whole-line presentation.
    m_rbFastSel = sci(SCI_GETSELECTIONS) == 1
               && sci(SCI_GETSELECTIONMODE) == SC_SEL_STREAM
               && !sci(SCI_SELECTIONISRECTANGLE);
    m_rbLastPos = sci(SCI_GETCURRENTPOS);

    // Background styling beyond the visible area competes for the same frame budget while
    // dragging (worst in the first seconds after opening/jumping). Pause it; visible lines
    // are still styled synchronously as they scroll in.
    m_rbIdleStyling = sci(SCI_GETIDLESTYLING);
    if (m_rbIdleStyling != SC_IDLESTYLING_NONE) sci(SCI_SETIDLESTYLING, SC_IDLESTYLING_NONE);

    rubberApplySelection();   // snap the selection end to the edge line now, don't wait a line interval
    if (m_rbFrac && m_rbFastSel) rubberBufferBegin();
    // No overlay (capture failed, or a selection type whose appearance
    // the edge-band sync cannot present): whole-line for this drag,
    // with the selection re-snapped from midpoint to the edge line.
    if (m_rbFrac && !m_rbBufferActive) {
        rubberFracEnd(false);
        rubberApplySelection();
    }
    rubberCommitFrame(true);
    rubberRenderSchedule();
}

void MainWindow::rubberStop()
{
    if (m_rbRenderTimer) m_rbRenderTimer->stop();
    rubberBufferEnd();   // reveal Scintilla before the final claim/repaint
    if (m_rbCaretLineOff) {
        // Caret line highlight back before the release / back-inside
        // repaint, with the theme colour restored explicitly:
        // restoring visibility alone can bring back the default
        // yellow. Visibility last, so no intermediate state paints.
        if (m_ed) {
            const QColor caretLine = m_theme.caretLineBackground();
            sci(SCI_SETCARETLINEBACK,
                uintptr_t(caretLine.red() | (caretLine.green() << 8)
                          | (caretLine.blue() << 16)));
            sci(SCI_SETCARETLINEBACKALPHA, SC_ALPHA_NOALPHA);
            sci(SCI_SETCARETLINEFRAME, 0);
            sci(SCI_SETCARETLINEVISIBLE, 1);
        }
        m_rbCaretLineOff = false;
    }
    if (!m_rbScrolling) return;
    m_rbScrolling = false;
    m_rbMouseDirty = false;
    if (m_rbFoldHighlightOff) {
        // Relation highlight back before the release / back-inside repaint.
        if (m_ed) sci(SCI_MARKERENABLEHIGHLIGHT, 1);
        m_rbFoldHighlightOff = false;
    }
    const bool wasFrac = m_rbFrac;
    rubberFracEnd(true);      // restore viewport geometry before the final claim/repaint
    if (!m_ed) { m_rbFastSel = false; m_rbLastPos = -1; return; }
    if (m_rbIdleStyling != SC_IDLESTYLING_NONE)
        sci(SCI_SETIDLESTYLING, uintptr_t(m_rbIdleStyling));
    if (m_rbFastSel && m_rbLastPos >= 0)
        sci(SCI_SETCURRENTPOS, uintptr_t(m_rbLastPos));   // claim primary selection once, reset caret state
    // At the document end the caret line sat in the taller viewport's hidden
    // strip; with normal geometry restored it may be below the visible area.
    if (wasFrac && m_rbLastPos >= 0
            && sci(SCI_LINEFROMPOSITION, uintptr_t(m_rbLastPos)) >= sci(SCI_GETLINECOUNT) - 1)
        sci(SCI_SCROLLCARET);
    m_rbFastSel = false;
    m_rbLastPos = -1;
    m_ed->setProperty("gilampSuppressRecolour", false);
    scheduleRecolour(this, m_ed, 0, [this]{ recolourVisible(m_ed, m_lang, m_theme); });
}

// Fractional presentation setup: Scintilla scrolls in whole lines, so
// make the viewport one line taller for the drag and capture it into
// the overlay pixmap (rubberBufferBegin). The overlay sits at any
// pixel offset; the scroll area and raised scrollbars crop the top
// and bottom, so in-between lines move pixel-accurately and the edge
// lines are cropped/revealed a pixel at a time. The viewport itself
// never shifts.
//
// Rendering runs on a precise deadline timer at the configured frame rate
// (default 120 fps), not on vsync frame callbacks: the compositor presents
// at refresh rate and samples this stream, and fresher buffers beat
// vsync-locked increments. If fractional setup or capture fails, the
// same timer drives whole-line steps instead.
void MainWindow::rubberFracBegin()
{
    m_rbFrac = false;
    m_rbExposeRect = QRect();
    m_rbOffsetPx = 0;
    m_rbFrozen = false;
    const int fps = std::clamp(m_cfg.rubberFps, 24, 240);
    m_rbRenderInterval = 1.0 / fps;
    m_rbNextRenderT = m_rbRenderInterval;
    if (!m_ed) return;
    QWidget *vp = m_ed->viewport();
    m_rbLineH = int(sci(SCI_TEXTHEIGHT, 0));
    if (m_rbLineH <= 0) return;
    if (m_rbMouse.y() >= 0) {
        // Already at the regular end position (or the document fits the
        // screen): enlarging the viewport would make Scintilla pull the
        // view back one line and hide the blank remainder under the last
        // line. Stay in whole-line mode; there is nowhere to scroll.
        const intptr_t lineCount = sci(SCI_GETLINECOUNT);
        const intptr_t totalDisplay = lineCount > 0
            ? sci(SCI_VISIBLEFROMDOCLINE, uintptr_t(lineCount - 1))
                  + sci(SCI_WRAPCOUNT, uintptr_t(lineCount - 1))
            : 0;
        if (sci(SCI_GETFIRSTVISIBLELINE) + sci(SCI_LINESONSCREEN) >= totalDisplay)
            return;
    }
    m_rbVpGeom = vp->geometry();
    m_rbFrac = true;
    vp->setGeometry(m_rbVpGeom.x(), m_rbVpGeom.y(),
                    m_rbVpGeom.width(), m_rbVpGeom.height() + m_rbLineH);
    if (QWidget *sb = m_ed->verticalScrollBar()) sb->raise();
    if (QWidget *sb = m_ed->horizontalScrollBar()) sb->raise();
    if (QWidget *corner = m_ed->cornerWidget()) corner->raise();
}

void MainWindow::rubberFracEnd(bool settle)
{
    rubberBufferEnd();
    if (!m_rbFrac) return;
    m_rbFrac = false;
    m_rbExposeRect = QRect();
    m_rbFrozen = false;
    if (!m_ed) { m_rbOffsetPx = 0; return; }
    QWidget *vp = m_ed->viewport();
    vp->setGeometry(m_rbVpGeom);
    // Settle to the nearest whole line, so restoring the geometry snaps
    // by at most half a line instead of up to a whole one. After the
    // geometry restore, so at the document end the settle scroll can
    // reach the regular end position the taller viewport clamped away.
    if (settle && m_rbAccum >= 0.5) sci(SCI_LINESCROLL, 0, 1);
    m_rbOffsetPx = 0;
    m_rbAccum = 0;
    vp->update();
}

// Pixmap presentation: capture the taller viewport once, then present
// the pixmap from an overlay while Scintilla stays synced underneath.
// The pixmap is a ring: whole-line steps advance the overlay shift
// within a 32-line cycle and re-render only the edge band from the
// hidden viewport into the ring rows it wraps onto, so per line step
// the cost is the band plus the exposed strip, independent of tile
// size. The paint mapping (overlay y + origin, modulo buffer height)
// is invariant between cycle resets, which is what keeps the
// backing-store blit correct; a reset every 32 lines is the one full
// overlay repaint left. The caret is captured with the pixmap and
// refreshed by the edge-band renders; brace highlight can go stale
// until the reveal.
bool MainWindow::rubberBufferBegin()
{
    if (!m_ed || !m_rbFrac || m_rbBufferActive) return false;
    QWidget *vp = m_ed->viewport();
    if (vp->width() != m_rbVpGeom.width()
            || vp->height() != m_rbVpGeom.height() + m_rbLineH)
        return false;
    // Paint the whole viewport with the caret line highlight off
    // before capture: turning it off only invalidated the current
    // caret line, and the backing store can already carry tint on
    // lines the caret passed during the inside drag. Without this
    // the grab copies that stale tint into the ring, where it
    // travels with the lines as a dark outline in motion.
    vp->repaint(vp->rect());
    m_rbBuffer = vp->grab(QRect(0, 0, vp->width(), vp->height()));
    if (m_rbBuffer.isNull()) return false;
    m_rbBufferDpr = m_rbBuffer.devicePixelRatioF();
    if (m_rbBufferDpr <= 0) { m_rbBuffer = QPixmap(); return false; }
    m_rbBufferMarginW = 0;
    for (int m = 0; m < 3; ++m) m_rbBufferMarginW += int(sci(SCI_GETMARGINWIDTHN, m));
    if (m_rbOverlay && m_rbOverlay->parentWidget() != m_ed) {
        delete m_rbOverlay;
        m_rbOverlay = nullptr;
    }
    if (!m_rbOverlay) m_rbOverlay = new RubberBufferOverlay(m_ed);
    static_cast<RubberBufferOverlay *>(m_rbOverlay)->source = &m_rbBuffer;
    // Start mid-cycle so both scroll directions have room. The origin
    // makes the captured rows land at the starting shift.
    const int cycle = 32 * m_rbLineH;
    m_rbBufferLineOffsetPx = cycle / 2;
    m_rbBufferOffsetPx = cycle / 2 + m_rbOffsetPx;
    const int bufH = vp->height();
    m_rbBufferOriginPx = (bufH - m_rbBufferOffsetPx % bufH) % bufH;
    static_cast<RubberBufferOverlay *>(m_rbOverlay)->origin = m_rbBufferOriginPx;
    m_rbBufferDirtyFull = true;
    m_rbBufferDirtyRect = QRect();
    m_rbBufferActive = true;   // before show: no Scintilla paint slips under it
    m_rbOverlay->setGeometry(m_rbVpGeom.x(), m_rbVpGeom.y() - m_rbBufferOffsetPx,
                             m_rbVpGeom.width(),
                             m_rbVpGeom.height() + m_rbLineH + cycle);
    m_rbOverlay->show();
    m_rbOverlay->raise();
    if (QWidget *sb = m_ed->verticalScrollBar()) sb->raise();
    if (QWidget *sb = m_ed->horizontalScrollBar()) sb->raise();
    if (QWidget *corner = m_ed->cornerWidget()) corner->raise();
    return true;
}

void MainWindow::rubberBufferEnd()
{
    m_rbBufferActive = false;
    m_rbBufferRendering = false;
    m_rbBufferDirtyFull = false;
    m_rbBufferDirtyRect = QRect();
    m_rbBufferOffsetPx = 0;
    m_rbBufferLineOffsetPx = 0;
    m_rbBufferOriginPx = 0;
    if (m_rbOverlay) m_rbOverlay->hide();
    m_rbBuffer = QPixmap();
}

// Render a viewport rect into the ring rows it maps to at the
// whole-line base shift, splitting across the wrap when the band
// straddles it. The fraction lives in the geometry, not the mapping.
void MainWindow::rubberBufferRenderRect(const QRect &rect)
{
    if (!m_rbBufferActive || !m_ed) return;
    QWidget *vp = m_ed->viewport();
    const QRect clipped = rect.intersected(vp->rect());
    if (clipped.isEmpty()) return;
    const int bufH = vp->height();
    int physY = (m_rbBufferLineOffsetPx + clipped.y() + m_rbBufferOriginPx) % bufH;
    if (physY < 0) physY += bufH;
    const int firstH = std::min(clipped.height(), bufH - physY);
    m_rbBufferRendering = true;
    QPainter painter(&m_rbBuffer);
    vp->render(&painter, QPoint(clipped.x(), physY),
               QRegion(QRect(clipped.x(), clipped.y(), clipped.width(), firstH)),
               QWidget::DrawWindowBackground);
    if (firstH < clipped.height())
        vp->render(&painter, QPoint(clipped.x(), 0),
                   QRegion(QRect(clipped.x(), clipped.y() + firstH,
                                 clipped.width(), clipped.height() - firstH)),
                   QWidget::DrawWindowBackground);
    m_rbBufferRendering = false;
}

// After a whole-line step and/or selection change: advance the ring
// shift by the lines Scintilla actually moved, then re-render the edge
// band into the ring. The band is the incoming lines, the new
// selection edge line and the previous selection edge line (now second
// from the edge), whose partial selection just became full (or the
// reverse). Selection-only changes re-render the two edge lines.
// Leaving the 32-line cycle wraps the shift and compensates the
// origin, so the screen image is unchanged; only that reset repaints
// the whole overlay, because the paint mapping changed under the
// backing-store blit.
void MainWindow::rubberBufferSync(int movedLines, int dir, bool selectionChanged)
{
    if (!m_rbBufferActive || !m_ed) return;
    if (movedLines == 0 && !selectionChanged) return;
    QWidget *vp = m_ed->viewport();
    if (movedLines != 0) {
        m_rbBufferLineOffsetPx += movedLines * m_rbLineH;
        const int cycle = 32 * m_rbLineH;
        int shift = 0;
        while (m_rbBufferLineOffsetPx > cycle) {
            m_rbBufferLineOffsetPx -= cycle;
            shift += cycle;
        }
        while (m_rbBufferLineOffsetPx < 0) {
            m_rbBufferLineOffsetPx += cycle;
            shift -= cycle;
        }
        if (shift != 0) {
            const int bufH = vp->height();
            m_rbBufferOriginPx = (m_rbBufferOriginPx + shift) % bufH;
            if (m_rbBufferOriginPx < 0) m_rbBufferOriginPx += bufH;
            if (m_rbOverlay)
                static_cast<RubberBufferOverlay *>(m_rbOverlay)->origin
                    = m_rbBufferOriginPx;
            m_rbBufferDirtyFull = true;   // cycle reset: mapping changed
        }
    }
    // One extra line beyond the previous selection edge line:
    // the partial-to-full transition line must never be the
    // first line in the render rect. The stuck strips are
    // exactly that line keeping its last-line partial state,
    // while the new last line (inside the band) repaints fine.
    const int bandLines = (movedLines != 0 ? std::abs(movedLines) + 2 : 2) + 1;
    const int bandH = std::min(vp->height(), bandLines * m_rbLineH);
    const bool bottom = movedLines != 0 ? movedLines > 0 : dir > 0;
    int bandY = bottom ? vp->height() - bandH : 0;
    int bandHeight = bandH;
    if (bottom && m_rbLineH > 0) {
        // Align the band top to a line boundary: viewport height
        // is not a multiple of the line height, so a bottom
        // anchored band cuts through the previous selection edge
        // line. In the two-line selection-only band only part of
        // that line was re-rendered when the midpoint rule changed
        // the selection, and the stale rows above the band top
        // travelled up the screen with the line as a dark outline
        // on every selected line.
        bandY = std::max(0, (bandY / m_rbLineH) * m_rbLineH);
        bandHeight = vp->height() - bandY;
    }
    const QRect band(0, bandY, vp->width(), bandHeight);
    rubberBufferRenderRect(band);
    if (!m_rbBufferDirtyFull) {
        const QRect dirtyBand(0, m_rbBufferLineOffsetPx + band.y(),
                              vp->width(), band.height());
        m_rbBufferDirtyRect = m_rbBufferDirtyRect.isEmpty()
            ? dirtyBand : m_rbBufferDirtyRect.united(dirtyBand);
    }
}

void MainWindow::rubberApplySelection()
{
    QWidget *vp = m_ed->viewport();
    const int dir = m_rbMouse.y() < 0 ? -1 : 1;
    // Same clamp as drag points (see clampDragX): right column
    // keeps the boundary clear of the edge, left column stays in
    // the first character's left half so the edge line can
    // select to the line start.
    int margins = 0;
    for (int m = 0; m < 3; ++m) margins += int(sci(SCI_GETMARGINWIDTHN, m));
    int charW = int(sci(SCI_TEXTWIDTH, STYLE_DEFAULT,
                        reinterpret_cast<intptr_t>("M")));
    if (charW <= 0) charW = 8;
    const int xLo = margins + 2;
    const int xHi = std::max(xLo, vp->width() - 2 - charW / 2);
    const int x = std::clamp(m_rbMouse.x(), xLo, xHi);
    // Fractional mode: the visible window is [offset, offset + visibleH) in
    // viewport coords. Midpoint rule: the incoming line is selected once
    // half of it has crossed the edge.
    int y = m_rbFrac
        ? (dir < 0 ? m_rbOffsetPx + m_rbLineH / 2
                   : m_rbOffsetPx + m_rbVpGeom.height() - 1 - m_rbLineH / 2)
        : (dir < 0 ? 0 : std::max(0, vp->height() - 1));
    if (dir > 0 && m_rbLineH > 0) {
        // Document end: in fractional mode the taller viewport counts one more
        // line on screen, so at maximum scroll the last line sits in the
        // hidden strip below the visible window and the midpoint rule picks
        // the line above it. In whole-line mode at the regular end position
        // the bottom edge is the blank remainder under the last line, which
        // would select to the document end regardless of x. Either way, aim
        // at the last line's midpoint; the x column is preserved.
        const intptr_t lineCount = sci(SCI_GETLINECOUNT);
        const intptr_t firstVis = sci(SCI_GETFIRSTVISIBLELINE);
        if (lineCount > 0 && firstVis + sci(SCI_LINESONSCREEN) >= lineCount) {
            const intptr_t lastVis = sci(SCI_VISIBLEFROMDOCLINE, uintptr_t(lineCount - 1));
            const int rel = int(lastVis - firstVis);
            if (rel >= 0) y = rel * m_rbLineH + m_rbLineH / 2;
        }
    }
    const intptr_t pos = sci(SCI_POSITIONFROMPOINT, uintptr_t(x), y);
    if (pos != m_rbLastPos) {
        if (m_rbFastSel) sci(SCI_SETSELECTIONNCARET, 0, pos);   // main selection is the only one (checked at start)
        else sci(SCI_SETCURRENTPOS, uintptr_t(pos));            // keeps the anchor, extends the selection
        m_rbLastPos = pos;
    }
    m_rbMouseDirty = false;
}

// Paint synchronously so each render commits a buffer immediately; the
// compositor samples the stream at refresh rate.
//
// Overlay mode repaints the dirty band plus the strip the overlay move
// exposed (or the whole overlay after capture / a ring cycle reset).
// Whole-line mode
// repaints the viewport when the step dirtied it, else a 1x1 keep-alive.
void MainWindow::rubberCommitFrame(bool full)
{
    if (!m_ed) return;
    if (m_rbBufferActive && m_rbOverlay) {
        // Paint only the visible window of the overlay: offscreen
        // cycle rows are repainted by the expose strip when the move
        // brings them in, so painting them now is wasted work.
        const QRect visible(0, m_rbBufferOffsetPx,
                            m_rbVpGeom.width(), m_rbVpGeom.height());
        if (m_rbBufferDirtyFull) m_rbOverlay->repaint(visible);
        else {
            QRect dirty = m_rbBufferDirtyRect;
            if (!m_rbExposeRect.isEmpty())
                dirty = dirty.isEmpty() ? m_rbExposeRect
                                        : dirty.united(m_rbExposeRect);
            dirty = dirty.intersected(visible);
            if (!dirty.isEmpty()) m_rbOverlay->repaint(dirty);
            else m_rbOverlay->repaint(0, m_rbBufferOffsetPx, 1, 1);
        }
        m_rbBufferDirtyFull = false;
        m_rbBufferDirtyRect = QRect();
        m_rbExposeRect = QRect();
        return;
    }
    QWidget *vp = m_ed->viewport();
    if (full) vp->repaint(vp->rect());
    else vp->repaint(0, 0, 1, 1);
    m_rbExposeRect = QRect();
}

void MainWindow::rubberRenderSchedule()
{
    if (!m_rbScrolling || !m_rbRenderTimer) return;
    const double now = m_rbClock.nsecsElapsed() / 1e9;
    if (m_rbNextRenderT <= now) {
        // Behind schedule, usually paint longer than the frame interval.
        // Render again promptly: adding another interval here made the
        // tick period paint + interval while each tick advanced only one
        // interval, so the scroll ran far under the configured speed.
        // Only a long stall resets the grid, against catch-up bursts.
        if (now - m_rbNextRenderT > 0.25)
            m_rbNextRenderT = now + m_rbRenderInterval;
        else {
            m_rbRenderTimer->start(1);
            return;
        }
    }
    const int ms = int(std::ceil((m_rbNextRenderT - now) * 1000.0));
    m_rbRenderTimer->start(std::max(1, ms));
}

void MainWindow::rubberRenderTick()
{
    if (!m_ed || !m_rbScrolling) return;
    m_rbNextRenderT += m_rbRenderInterval;   // deadline grid: timer jitter does not accumulate
    // Integrate real elapsed time, not the nominal interval: when ticks
    // arrive late the scroll must still cover the configured lines per
    // second. Capped at three intervals so a long stall does not jump.
    const double now = m_rbClock.nsecsElapsed() / 1e9;
    const double dt = std::clamp(now - m_rbLastTickT, 0.0, 3.0 * m_rbRenderInterval);
    m_rbLastTickT = now;
    const bool painted = rubberStep(dt);
    if (m_rbScrolling && !m_rbFrozen) scrollBoost();
    if (m_rbScrolling) {
        rubberCommitFrame(painted);
        rubberRenderSchedule();
    }
}

// Two speeds only: speed 1 (lines/s) until the scroll has run for 3 s, then speed 1 * multiplier.
// Mouse distance and mouse speed are ignored on purpose. Each render integrates the real
// elapsed time since the previous tick (capped in rubberRenderTick), so the configured
// lines per second hold even when paint makes ticks arrive late.
bool MainWindow::rubberStep(double dt)
{
    if (!m_ed || !m_rbScrolling) { rubberStop(); return false; }
    if (!(QGuiApplication::mouseButtons() & Qt::LeftButton)) {
        // Debounce: one tick reading no button used to kill the drag and
        // clear m_rbDown, handing over to Scintilla autoscroll with no
        // recovery. A genuinely missed release still stops within 8 ticks.
        if (++m_rbNoButtonTicks >= 8) { rubberStop(); m_rbDown = false; }
        return false;
    }
    m_rbNoButtonTicks = 0;
    QWidget *vp = m_ed->viewport();
    const QPoint p = m_rbMouse;   // event position, not QCursor::pos() (clamped/stale at the surface edge on Wayland)
    const int visibleH = m_rbFrac ? m_rbVpGeom.height() : vp->height();
    if (p.y() >= 0 && p.y() < visibleH) { rubberStop(); return false; }
    const int dir = p.y() < 0 ? -1 : 1;
    if (m_rbBufferActive) {
        int margins = 0;
        for (int m = 0; m < 3; ++m) margins += int(sci(SCI_GETMARGINWIDTHN, m));
        if (margins != m_rbBufferMarginW
                || std::abs(vp->devicePixelRatioF() - m_rbBufferDpr) > 0.001)
            rubberFracEnd(false);   // captured layout stale: whole-line for the rest of the drag
    }

    const double t = m_rbClock.nsecsElapsed() / 1e9;
    const double from = t - dt;
    double advance = 0;
    if (from < 3.0)              advance += rubberSpeedAt(0.0) * (std::min(t, 3.0) - from);
    if (t > 3.0 && from < 8.0)   advance += rubberSpeedAt(3.0) * (std::min(t, 8.0) - std::max(from, 3.0));
    if (t > 8.0)                 advance += rubberSpeedAt(8.0) * (t - std::max(from, 8.0));
    if (m_rbFrozen && dir == m_rbFrozenDir) advance = 0;
    else m_rbFrozen = false;
    if (m_rbFrac) {
        // Signed fractional scroll position, kept in [0,1): scrolling up
        // crosses zero, which whole-line-scrolls up and leaves the
        // fraction near 1, i.e. the previous line mostly cropped at top.
        m_rbAccum += dir * advance;
    } else m_rbAccum += advance;
    const int whole = m_rbFrac ? int(std::floor(m_rbAccum + 1e-9))
                                : int(m_rbAccum + 1e-9);   // epsilon: a hair under 1.0 must not re-arm a 0 ms timer
    bool needApply = m_rbMouseDirty;
    int movedLines = 0;   // lines Scintilla actually moved, for the pixmap shift
    if (whole != 0) {
        m_rbAccum -= whole;
        const intptr_t before = sci(SCI_GETFIRSTVISIBLELINE);
        sci(SCI_LINESCROLL, 0, m_rbFrac ? whole : dir * whole);
        movedLines = int(sci(SCI_GETFIRSTVISIBLELINE) - before);
        const bool moved = movedLines != 0;
        needApply = needApply || moved;   // at the document end, nothing to redo
        bool atScrollEnd = false;
        if (!moved) {
            if (dir < 0) atScrollEnd = before <= 0;
            else {
                const intptr_t lineCount = sci(SCI_GETLINECOUNT);
                const intptr_t totalDisplay = lineCount > 0
                    ? sci(SCI_VISIBLEFROMDOCLINE, uintptr_t(lineCount - 1))
                          + sci(SCI_WRAPCOUNT, uintptr_t(lineCount - 1))
                    : 0;
                atScrollEnd = before + sci(SCI_LINESONSCREEN) >= totalDisplay;
            }
        }
        if (!moved && !atScrollEnd) {
            // Transient non-move, mid-document: a relayout or clamp ate
            // this line scroll. Keep the fraction and retry next tick
            // instead of leaving fractional mode for the rest of the drag.
            m_rbAccum = std::clamp(m_rbAccum + whole, -0.999, 0.999);
            movedLines = 0;
            needApply = m_rbMouseDirty;
        } else if (!moved && dir > 0 && m_rbFrac) {
            // Bottom end stop of the taller viewport, one line short of
            // the regular end position: the blank remainder under the
            // last line is still hidden in the strip below the visible
            // window. The fraction is near a full line right now, so
            // exiting fractional mode here is pixel-smooth: restore
            // normal geometry and scroll the one extra line. The
            // remainder appears during the drag, as with the scroll tab,
            // and release has nothing left to snap.
            rubberFracEnd(false);
            movedLines = 0;
            sci(SCI_LINESCROLL, 0, 1);
            m_rbFrozen = true;
            m_rbFrozenDir = dir;
            needApply = true;
        } else if (!moved) {
            // End stop: freeze instead of oscillating against it or
            // repainting the whole viewport every line interval.
            m_rbFrozen = true;
            m_rbFrozenDir = dir;
            m_rbAccum = 0;
        }
    }

    bool selectionChanged = false;
    if (m_rbFrac) {
        m_rbOffsetPx = int(std::lround(m_rbAccum * m_rbLineH));
        const intptr_t posBefore = m_rbLastPos;
        rubberApplySelection();   // every render: the midpoint rule decides
        selectionChanged = m_rbLastPos != posBefore;
        rubberBufferSync(movedLines, dir, selectionChanged);
        if (m_rbBufferActive && m_rbOverlay) {
            // Move by the real advance (whole lines plus fraction), so
            // the backing-store blit carries the image and only the
            // exposed strip paints from the ring in rubberCommitFrame.
            // A cycle reset jumps the other way and repaints whole.
            const int targetOffset = m_rbBufferLineOffsetPx + m_rbOffsetPx;
            if (targetOffset != m_rbBufferOffsetPx) {
                const int dy = targetOffset - m_rbBufferOffsetPx;
                m_rbBufferOffsetPx = targetOffset;
                m_rbExposeRect = m_rbBufferDirtyFull ? QRect()
                    : dy > 0 ? QRect(0, targetOffset + visibleH - dy,
                                     vp->width(), dy)
                             : QRect(0, targetOffset, vp->width(), -dy);
                m_rbOverlay->move(m_rbVpGeom.x(),
                                  m_rbVpGeom.y() - targetOffset);
            }
        }
    } else if (needApply) rubberApplySelection();

    return whole != 0 || needApply || selectionChanged;
}

static intptr_t bgr(const QColor &c) { return c.red() | (c.green() << 8) | (c.blue() << 16); }
static intptr_t bgr(unsigned rgb)     { return ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16); }

// ---------------------------------------------------------------- contextual recolour
// The cpp lexer gives every plain identifier SCE_C_IDENTIFIER and every keyword
// SCE_C_WORD, so class names, properties, calls and constants cannot be told
// apart by style alone (that is why Noctis looked flat next to VS Code). This
// pass scans only the visible lines plus a margin, classifies identifiers and
// declaration keywords by local context, and paints them with dedicated custom
// styles (kCtxStyle0..) in the theme's ctx* category colours (Theme.h).
// Custom styles, not INDIC_TEXTFORE indicators: indicators change foreground
// colour only, so italic/bold could never show on recoloured tokens (class
// names, this, ALL_CAPS stayed upright while comments slanted). Strings, comments,
// numbers, types (SCE_C_WORD2) and constants (SCE_C_GLOBALCLASS) are never
// touched: only SCE_C_IDENTIFIER / SCE_C_WORD tokens are considered, which is
// also what keeps identifiers inside strings and comments out.
// Cost is one linear scan of a few KB, scheduled after paint/load/edit/scroll
// and coalesced, so it is never on the startup or typing path. The pass
// relexes the visible range first (SCI_COLOURISE), which resets custom styles
// back to lexer styles, then repaints them, so classification always reads
// plain identifier/keyword style bytes. Outside the visible range tokens keep
// their last classification and are refreshed when scrolled into view. Only
// Every lexer with clean identifier/keyword/operator token styles is
// recoloured; anything else just clears the old indicator paint
// (pre-custom-style versions) once. The non-cpp lexers already split out
// comments/types/self in places, but class uses, properties, calls, ALL_CAPS,
// declaration keywords and (python) self are plain identifier/keyword/builtin
// tokens there too, so the same pass applies with per-lexer token styles.
// Bash, batch, SQL, CMake, CSS and Makefile get limited rules only: their
// identifier tokens also cover arguments, table names, values and
// prerequisites, where the generic class/property rules would misfire.
// JSON, YAML, props, markdown, diff and XML are not recoloured: no clean
// identifier token, or the lexer already splits keys/tags/headings itself.
enum CtxKind { CtxClass, CtxProperty, CtxFunction, CtxConstant, CtxDecl, CtxThis, CtxSupport, CtxType, CtxKindCount };
enum CtxMode { CtxCpp, CtxPython, CtxLua, CtxRust, CtxRuby, CtxPerl, CtxPowerShell, CtxMarkup,
               CtxBash, CtxBatch, CtxSql, CtxCMake, CtxCss, CtxMake };
static constexpr int kCtxStyle0 = 200;      // custom styles 200..207; lexer styles stay below 128, predefined 32..39
static constexpr int kCtxIndicator0 = 24;   // only used to clear indicator paint from older versions

// Colour category and font-style category per contextual kind (Theme.h).
static void ctxCats(const Theme &theme, Languages::Cat cats[CtxKindCount], Languages::Cat fsCats[CtxKindCount])
{
    cats[CtxClass] = theme.ctxClass;       fsCats[CtxClass] = theme.ctxClassFs;
    cats[CtxProperty] = theme.ctxProperty; fsCats[CtxProperty] = theme.ctxPropertyFs;
    cats[CtxFunction] = theme.ctxFunction; fsCats[CtxFunction] = theme.ctxFunctionFs;
    cats[CtxConstant] = theme.ctxConstant; fsCats[CtxConstant] = theme.ctxConstantFs;
    cats[CtxDecl] = theme.ctxDecl;         fsCats[CtxDecl] = theme.ctxDeclFs;
    cats[CtxThis] = theme.ctxThis;         fsCats[CtxThis] = theme.ctxThisFs;
    cats[CtxSupport] = theme.ctxSupport;   fsCats[CtxSupport] = theme.ctxSupportFs;
    cats[CtxType] = theme.ctxType;         fsCats[CtxType] = theme.ctxTypeFs;
}

// Lua fallback italics (Tokyo Night behaviour) for themes with no keyword
// preference of their own: generic Lua keywords italic, local/function
// upright via the contextual pass. Themes that already style Keyword
// (Kanagawa/Tokyo italic, Noctis bold) keep their preference.
static bool luaKeywordItalicFallback(const Theme &theme)
{
    return theme.fontStyle[Languages::Keyword] == 0;
}
// In Lua the Noctis fallback italics do not apply either: class names,
// ALL_CAPS, this/self, support variables and primitive types take their
// colour category's own font style. applyCtx marks a forced fallback by
// borrowing Comment's (or Doc's) italic for an upright category; pin those
// back to the category. Manual italic donors (Noctis Class/Attribute,
// Rose Pine Type support, ...) are theme preferences and stay.
static void luaCtxFs(const Theme &theme, Languages::Cat cats[CtxKindCount],
                     Languages::Cat fsCats[CtxKindCount])
{
    for (int k : {CtxClass, CtxConstant, CtxThis, CtxSupport, CtxType}) {
        if ((fsCats[k] == Languages::Comment || fsCats[k] == Languages::Doc)
                && (theme.fontStyle[fsCats[k]] & Languages::FsItalic)
                && !(theme.fontStyle[cats[k]] & Languages::FsItalic))
            fsCats[k] = cats[k];
    }
}

static bool ctxIsIdentStart(unsigned char c) { return std::isalpha(c) || c == '_' || c == '$' || c >= 0x80; }
static bool ctxIsIdentChar(unsigned char c)  { return std::isalnum(c) || c == '_' || c == '$' || c >= 0x80; }
static bool ctxInList(std::string_view w, const char *list)   // space-separated word list
{
    const std::string_view all(list);
    for (size_t i = 0; i < all.size(); ) {
        size_t j = all.find(' ', i);
        if (j == std::string_view::npos) j = all.size();
        if (all.substr(i, j - i) == w) return true;
        i = j + 1;
    }
    return false;
}
static bool ctxAllCaps(std::string_view w)
{
    if (w.size() < 2) return false;
    bool letter = false;
    for (char c : w) {
        if (c >= 'A' && c <= 'Z') letter = true;
        else if (!((c >= '0' && c <= '9') || c == '_')) return false;
    }
    return letter;
}
static bool ctxCapitalized(std::string_view w) { return !w.empty() && w[0] >= 'A' && w[0] <= 'Z'; }

struct CtxToken {
    intptr_t start = 0, end = 0;   // document positions
    int relStart = 0, relEnd = 0;  // offsets into the scanned text
    int style = 0;
    int role = 0;   // 0 identifier, 1 keyword, 2 builtin (python word2)
    int baseCat = 0;   // Languages::Cat the lexer style already paints, for the skip check
    std::string_view text;
    char prevChar = 0, nextChar = 0;   // previous/next significant char, 0 if none or not an operator
    bool prevArrow = false, prevScope = false, nextScope = false, lineStart = false;
};

static int ctxClassify(const std::vector<CtxToken> &toks, size_t i, const QByteArray &text, CtxMode mode, bool jsLike,
                       const std::vector<std::string_view> &classNames)
{
    const CtxToken &tok = toks[i];
    // $ is an identifier char (JS), so $self/$MAX_NAME/$HOME arrive with sigil.
    // Strip it for classification; the paint range still covers the sigil.
    const auto bare = [](std::string_view s) { return !s.empty() && s[0] == '$' ? s.substr(1) : s; };
    const std::string_view w = bare(tok.text);
    const std::string_view prev = i > 0 ? bare(toks[i - 1].text) : std::string_view();
    const bool prevIsIdent = i > 0 && (tok.prevChar == 0 || ctxIsIdentChar((unsigned char)tok.prevChar));
    const bool nextIsIdent = tok.nextChar != 0 && ctxIsIdentChar((unsigned char)tok.nextChar);

    // Limited-rule lexers: identifier tokens cover too much for generic rules.
    if (mode == CtxBash) {
        if (tok.role == 1)
            return ctxInList(w, "function local export declare readonly typeset") ? CtxDecl : -1;
        if (tok.style == SCE_SH_SCALAR || tok.style == SCE_SH_PARAM)
            return ctxAllCaps(w) ? CtxConstant : -1;   // $HOME, ${PATH}
        if (tok.nextChar == '=')
            return ctxAllCaps(w) ? CtxConstant : -1;   // assignment name, not a command
        if (prevIsIdent && ctxInList(prev, "export local declare readonly typeset"))
            return ctxAllCaps(w) ? CtxConstant : -1;
        if (prevIsIdent && prev == "function") return CtxFunction;
        if (tok.lineStart || tok.prevChar == ';' || tok.prevChar == '|' || tok.prevChar == '&' || tok.prevChar == '('
                || (prevIsIdent && ctxInList(prev, "then do else elif time command exec sudo env xargs nice nohup")))
            return CtxFunction;   // command position; arguments keep Default
        return -1;
    }
    if (mode == CtxBatch) {
        if (tok.role == 1) return -1;
        if (prevIsIdent && ctxInList(prev, "call goto")) return CtxFunction;
        if (tok.nextChar == '=') return ctxAllCaps(w) ? CtxConstant : CtxProperty;
        return -1;
    }
    if (mode == CtxSql) {
        if (tok.role == 1) return -1;   // types already have their own style
        if (prevIsIdent && ctxInList(prev, "from join into update table view index FROM JOIN INTO UPDATE TABLE VIEW INDEX"))
            return CtxClass;   // table/view name
        if (tok.nextChar == '(') return CtxFunction;
        if (tok.prevChar == '.') return CtxProperty;   // table.column
        if (prevIsIdent && ctxInList(prev, "as AS")) return CtxProperty;   // alias
        return -1;
    }
    if (mode == CtxCMake)   // only ${VAR} variable tokens are considered
        return ctxAllCaps(w) ? CtxConstant : CtxProperty;
    if (mode == CtxCss) {
        if (tok.style == SCE_CSS_VARIABLE) return CtxProperty;   // --custom, $scss, @less
        return tok.nextChar == '(' ? CtxFunction : -1;   // rgb(), var(), calc(); other values stay Constant
    }
    if (mode == CtxMake)   // identifier is Property already; only ALL_CAPS variables stand out
        return ctxAllCaps(w) ? CtxConstant : -1;

    if (tok.role == 2) {   // python builtins: self/cls and builtin types are not Builtin-coloured in VS Code
        if (ctxInList(w, "self cls")) return CtxThis;
        if (ctxInList(w, "bool bytes bytearray complex dict float frozenset int list memoryview object range set str tuple type"))
            return CtxClass;
        return -1;
    }
    if (tok.role == 1) {   // keyword token
        if (ctxInList(w, "this super self Self")) return CtxThis;
        if (mode == CtxPython && ctxInList(w, "True False None")) return CtxConstant;
        if (mode == CtxLua && ctxInList(w, "nil true false")) return CtxConstant;
        if (mode == CtxRuby && ctxInList(w, "nil true false")) return CtxConstant;
        if (mode == CtxPerl && w == "undef") return CtxConstant;
        if (mode == CtxPerl && ctxInList(w, "print say open close chomp chop split join push pop shift unshift "
                                            "keys values each exists delete defined bless tied tie scalar wantarray"))
            return CtxFunction;   // builtin functions lex as keywords in perl
        if (mode == CtxMarkup && ctxInList(w, "true false null")) return CtxConstant;
        if (ctxInList(w, "bool char char8_t char16_t char32_t double float int long short signed unsigned void wchar_t "
                         "auto _Bool num dynamic string array object mixed iterable callable never"))
            return CtxType;   // primitive types lexed as keywords; default theme association is Keyword, so no change there
        if (ctxInList(w, "var let const class interface enum struct union namespace typedef typealias "
                         "function func fun trait protocol extension record object val type constructor "
                         "def local fn impl mod final module sub package my our state filter workflow"))
            return CtxDecl;
        return -1;   // control-flow and other keywords keep the Keyword colour
    }
    // identifier token from here on
    // Python/Ruby lexers give class/module names their own style. Including
    // those tokens in the scan lets definitions register in classNames;
    // without them the next included token looked like it followed `class`
    // (Python `class AdminRole: ADMIN, ...` collected ADMIN as the class
    // name). Definition site and references both take the class
    // colour/italic, like C/C++/Lua/Rust; ALL_CAPS stays constant.
    if ((mode == CtxPython && tok.style == SCE_P_CLASSNAME)
            || (mode == CtxRuby && (tok.style == SCE_RB_CLASSNAME || tok.style == SCE_RB_MODULE_NAME))) {
        if (ctxAllCaps(w)) return CtxConstant;
        return CtxClass;
    }
    if (mode == CtxRuby && (tok.style == SCE_RB_INSTANCE_VAR || tok.style == SCE_RB_CLASS_VAR))
        return CtxProperty;   // @name, @@name
    if (mode == CtxRuby && tok.style == SCE_RB_GLOBAL)
        return ctxAllCaps(w) ? CtxConstant : CtxProperty;
    if (mode == CtxPerl && tok.style != SCE_PL_IDENTIFIER) {   // $scalar, @array, %hash
        if (ctxInList(w, "self this")) return CtxThis;
        return ctxAllCaps(w) ? CtxConstant : -1;
    }
    if (mode == CtxPowerShell && tok.style == SCE_POWERSHELL_VARIABLE) {
        if (w == "this") return CtxThis;
        if (ctxInList(w, "true false null")) return CtxConstant;
        if (w == "env") return CtxSupport;
        return ctxAllCaps(w) ? CtxConstant : -1;
    }
    if (mode == CtxMarkup && tok.style == SCE_HPHP_VARIABLE) {
        if (w == "this") return CtxThis;
        return ctxAllCaps(w) ? CtxConstant : -1;
    }
    if (mode == CtxLua && w == "self")
        return CtxThis;   // fit = function(self, ...), like python self/cls
    if (mode == CtxRuby && ctxInList(w, "puts print p require require_relative attr_accessor attr_reader attr_writer "
                                        "include extend prepend lambda proc loop raise frozen"))
        return CtxFunction;   // ruby lexer has no builtin word list, these are plain identifiers
    if (mode == CtxMarkup && ctxInList(w, "true false null undefined NaN Infinity"))
        return CtxConstant;   // embedded JS: not in the HJ keyword list
    if (mode == CtxPowerShell && ctxCapitalized(w)
            && (tok.prevChar == '[' || (tok.prevChar == '.' && (tok.nextChar == ']' || tok.nextChar == ':'))))
        return CtxClass;   // [System.Console], [String]
    if (tok.prevChar != '.' && !tok.prevScope
            && std::find(classNames.begin(), classNames.end(), w) != classNames.end())
        return CtxClass;   // defined as a class/type in the visible range: Person.about(), let p = Person
    if (jsLike && tok.nextChar == '.' && ctxInList(w, "console window document globalThis process require module exports __dirname __filename"))
        return CtxSupport;
    if (prevIsIdent && ctxInList(prev, "class interface enum struct union namespace protocol trait object extension record type new extends implements impl module package"))
        return CtxClass;
    if (prevIsIdent && ctxCapitalized(w) && ctxInList(prev, "instanceof is as on"))
        return CtxClass;
    if (prevIsIdent && ctxInList(prev, "function func fn def sub filter"))
        return CtxFunction;
    if (mode == CtxPerl && tok.nextChar == '=') {   // hash key: name => value
        const std::string_view rest(text.constData() + tok.relEnd,
                                    size_t(std::min<int>(text.size(), tok.relEnd + 8) - tok.relEnd));
        if (rest.find("=>") != std::string_view::npos) return CtxProperty;
    }
    if (w == "constructor" && tok.nextChar == '(' && (tok.lineStart || tok.prevChar == '{' || tok.prevChar == ';' || tok.prevChar == '}'))
        return CtxDecl;
    if (ctxAllCaps(w) && tok.nextChar != '(')
        return CtxConstant;
    if (mode == CtxLua && tok.nextChar == '=' && i + 1 < toks.size() && toks[i + 1].text == "function")
        return CtxFunction;   // fit = function(...) method, local foo = function(...)
    if ((mode == CtxPython || mode == CtxLua) && tok.nextChar == '=' && tok.prevChar == ',' && !tok.lineStart) {
        // Declaration/assignment list, not a table key or kwarg:
        // local active_color, inactive_color = ... / a, b = ...
        int lineStartPos = tok.relStart;
        while (lineStartPos > 0 && text[lineStartPos - 1] != '\n') --lineStartPos;
        const std::string_view line(text.constData() + lineStartPos, size_t(tok.relStart - lineStartPos));
        if (mode == CtxLua) {
            const size_t localPos = line.find("local ");
            if (localPos != std::string_view::npos && line.find('{', localPos) == std::string_view::npos)
                return -1;
        } else if (line.find('(') == std::string_view::npos && line.find('{') == std::string_view::npos) {
            return -1;   // python a, b = ...; kwargs have a call paren on the line
        }
    }
    if ((mode == CtxPython || mode == CtxLua) && tok.nextChar == '='
            && (tok.prevChar == '(' || tok.prevChar == '{' || tok.prevChar == ',' || tok.prevChar == ';' || tok.lineStart))
        return CtxProperty;   // python kwarg / lua table key: name=value
    if ((mode == CtxPython || mode == CtxRust) && ctxCapitalized(w) && tok.nextChar == '('
            && tok.prevChar != '.')
        return CtxClass;   // Person(...) / Some(...): class or variant constructor, not a plain call
    if (tok.prevArrow && ctxCapitalized(w) && (mode == CtxPython || mode == CtxRust))
        return CtxClass;   // trailing return type: def f() -> Person, fn f() -> Person
    if (mode == CtxLua) {
        int q = tok.relEnd;
        while (q < text.size() && (text[q] == ' ' || text[q] == '\t')) ++q;
        if (q < text.size() && (text[q] == '{' || text[q] == '"' || text[q] == '\''))
            return CtxFunction;   // lua call without parens: wibox.widget { ... }, require "foo"
    }
    if (tok.prevArrow || tok.prevChar == '.')
        return tok.nextChar == '(' ? CtxFunction : CtxProperty;
    if (tok.prevScope)
        return tok.nextChar == '(' ? CtxFunction : (ctxCapitalized(w) ? CtxClass : CtxProperty);
    if (tok.nextScope)
        return ctxCapitalized(w) ? CtxClass : CtxSupport;   // Role::ADMIN vs std::string, std::vec::Vec
    if (mode == CtxCpp && !jsLike && w.size() > 1 && w.back() == '_')
        return CtxProperty;   // trailing-underscore member convention: name_, active_, name_(...) initializer
    if (tok.nextChar == '(')
        return CtxFunction;   // call or definition; new/class context was handled above
    if (tok.nextChar == ':' && (tok.prevChar == '{' || tok.prevChar == ',' || tok.lineStart))
        return CtxProperty;   // object key, QML binding, label
    if (ctxCapitalized(w)) {
        if (tok.nextChar == '{' && (tok.lineStart || tok.prevChar == '{' || tok.prevChar == ';' || tok.prevChar == '}'))
            return CtxClass;   // QML/custom component, aggregate type
        if (tok.prevChar == '<' && (tok.nextChar == '>' || tok.nextChar == ','))
            return CtxClass;   // generic/template argument
        if (tok.prevChar == ',' && tok.nextChar == '>')
            return CtxClass;
        if (tok.prevChar == ':' && (tok.nextChar == ';' || tok.nextChar == ',' || tok.nextChar == ')'
                                    || tok.nextChar == '=' || tok.nextChar == '[' || tok.nextChar == '|'
                                    || tok.nextChar == '{'))
            return CtxClass;   // type annotation: let p: Person, function f(): Person {
        if (tok.prevChar == '[' && (tok.nextChar == ']' || tok.nextChar == '('))
            return CtxClass;   // attribute/annotation: [Foo], @Foo handled by prevChar '@' below
        if (tok.prevChar == '@')
            return CtxClass;
        if (tok.prevChar == '}' && tok.nextChar == ';')
            return CtxClass;   // typedef struct { ... } Person;
        if (nextIsIdent && i + 1 < toks.size() && toks[i + 1].role == 0)
            return CtxClass;   // type declaration: Person p;
    }
    if (tok.nextChar == '=' && (tok.lineStart || tok.prevChar == '{' || tok.prevChar == ';' || tok.prevChar == '}'
                                || (prevIsIdent && ctxInList(prev, "const let var val")))) {
        // arrow/function assignment: const greet = () => ..., greet = function() ...
        const int eol = int(text.indexOf('\n', tok.relEnd));
        const std::string_view rest(text.constData() + tok.relEnd,
                                    size_t((eol < 0 ? text.size() : eol) - tok.relEnd));
        if (rest.find("=>") != std::string_view::npos || rest.find("function") != std::string_view::npos)
            return CtxFunction;
    }
    return -1;
}

static void scheduleRecolour(QObject *context, ScintillaEditBase *ed, int delayMs, std::function<void()> run)
{
    if (!context || !ed) return;
    if (ed->property("gilampSuppressRecolour").toBool()) return;   // rubberband drag: recolour once on stop, not 25x/s
    if (ed->property("gilampRecolourPending").toBool()) {
        // Coalesce: the pending run reads current state. Unless it was
        // already flushed before a paint (gilampRecolourSkip): this request
        // arrived after that flush, so the pending run must still happen.
        ed->setProperty("gilampRecolourSkip", false);
        return;
    }
    ed->setProperty("gilampRecolourPending", true);
    ed->setProperty("gilampRecolourSkip", false);
    QTimer::singleShot(delayMs, context, [ed, run = std::move(run)]{
        ed->setProperty("gilampRecolourPending", false);
        if (ed->property("gilampRecolourSkip").toBool()) {
            ed->setProperty("gilampRecolourSkip", false);
            return;   // already recoloured before the paint that showed the edit
        }
        run();
    });
}

static void recolourVisible(ScintillaEditBase *ed, const Languages::Lang *lang, const Theme &theme)
{
    if (!ed) return;
    const auto sci = [ed](unsigned msg, uintptr_t w = 0, intptr_t l = 0) { return ed->send(msg, w, l); };
    const auto clearRange = [&](intptr_t start, intptr_t end) {
        if (end <= start) return;
        for (int k = 0; k < CtxKindCount; ++k) {
            sci(SCI_SETINDICATORCURRENT, uintptr_t(kCtxIndicator0 + k));
            sci(SCI_INDICATORCLEARRANGE, uintptr_t(start), end - start);
        }
    };

    const intptr_t length = sci(SCI_GETLENGTH);
    CtxMode mode = CtxCpp;
    std::vector<int> identStyles = {SCE_C_IDENTIFIER}, wordStyles = {SCE_C_WORD},
                     builtinStyles, operatorStyles = {SCE_C_OPERATOR};
    const auto lexerIs = [lang](const char *name) { return lang && std::strcmp(lang->lexer, name) == 0; };
    if (lexerIs("python")) {
        mode = CtxPython; identStyles = {SCE_P_IDENTIFIER, SCE_P_CLASSNAME}; wordStyles = {SCE_P_WORD};
        builtinStyles = {SCE_P_WORD2}; operatorStyles = {SCE_P_OPERATOR};
    } else if (lexerIs("lua")) {
        mode = CtxLua; identStyles = {SCE_LUA_IDENTIFIER}; wordStyles = {SCE_LUA_WORD, SCE_LUA_WORD4}; operatorStyles = {SCE_LUA_OPERATOR};
    } else if (lexerIs("rust")) {
        mode = CtxRust; identStyles = {SCE_RUST_IDENTIFIER}; wordStyles = {SCE_RUST_WORD}; operatorStyles = {SCE_RUST_OPERATOR};
    } else if (lexerIs("ruby")) {
        mode = CtxRuby; wordStyles = {SCE_RB_WORD}; operatorStyles = {SCE_RB_OPERATOR};
        identStyles = {SCE_RB_IDENTIFIER, SCE_RB_WORD_DEMOTED, SCE_RB_INSTANCE_VAR, SCE_RB_CLASS_VAR, SCE_RB_GLOBAL,
                       SCE_RB_CLASSNAME, SCE_RB_MODULE_NAME};
    } else if (lexerIs("perl")) {
        mode = CtxPerl; wordStyles = {SCE_PL_WORD}; operatorStyles = {SCE_PL_OPERATOR, SCE_PL_PUNCTUATION};
        identStyles = {SCE_PL_IDENTIFIER, SCE_PL_SCALAR, SCE_PL_ARRAY, SCE_PL_HASH, SCE_PL_SYMBOLTABLE};
    } else if (lexerIs("powershell")) {
        mode = CtxPowerShell; wordStyles = {SCE_POWERSHELL_KEYWORD}; operatorStyles = {SCE_POWERSHELL_OPERATOR};
        identStyles = {SCE_POWERSHELL_IDENTIFIER, SCE_POWERSHELL_VARIABLE};
    } else if (lexerIs("hypertext")) {
        // Embedded JS (SCE_HJ_*) and PHP (SCE_HPHP_*) in one file; HTML text and
        // tags use SCE_H_* styles and are never considered.
        mode = CtxMarkup; wordStyles = {SCE_HJ_KEYWORD, SCE_HPHP_WORD};
        operatorStyles = {SCE_HJ_SYMBOLS, SCE_HPHP_OPERATOR};
        identStyles = {SCE_HJ_WORD, SCE_HPHP_DEFAULT, SCE_HPHP_VARIABLE};
    } else if (lexerIs("bash")) {
        mode = CtxBash; wordStyles = {SCE_SH_WORD}; operatorStyles = {SCE_SH_OPERATOR};
        identStyles = {SCE_SH_IDENTIFIER, SCE_SH_SCALAR, SCE_SH_PARAM};
    } else if (lexerIs("batch")) {
        mode = CtxBatch; identStyles = {SCE_BAT_IDENTIFIER}; wordStyles = {SCE_BAT_WORD}; operatorStyles = {SCE_BAT_OPERATOR};
    } else if (lexerIs("sql")) {
        mode = CtxSql; identStyles = {SCE_SQL_IDENTIFIER}; wordStyles = {SCE_SQL_WORD}; operatorStyles = {SCE_SQL_OPERATOR};
    } else if (lexerIs("cmake")) {
        mode = CtxCMake; identStyles = {SCE_CMAKE_VARIABLE, SCE_CMAKE_STRINGVAR}; wordStyles.clear(); operatorStyles.clear();
    } else if (lexerIs("css")) {
        mode = CtxCss; identStyles = {SCE_CSS_VALUE, SCE_CSS_VARIABLE}; wordStyles.clear(); operatorStyles = {SCE_CSS_OPERATOR};
    } else if (lexerIs("makefile")) {
        mode = CtxMake; identStyles = {SCE_MAKE_IDENTIFIER}; wordStyles.clear(); operatorStyles = {SCE_MAKE_OPERATOR};
    } else if (!lexerIs("cpp")) {
        clearRange(0, length);   // json/yaml/props/markdown/diff/xml: no contextual colours
        return;
    }
    const auto inStyles = [](const std::vector<int> &styles, int style) {
        return std::find(styles.begin(), styles.end(), style) != styles.end();
    };
    if (length > 8 * 1024 * 1024) {
        clearRange(0, length);
        return;
    }
    const intptr_t lineCount = sci(SCI_GETLINECOUNT);
    if (lineCount <= 0 || length <= 0) return;

    // Visible document lines plus a margin, so context at the screen edges is
    // already classified when it scrolls in.
    const intptr_t firstVis = sci(SCI_GETFIRSTVISIBLELINE);
    intptr_t linesOn = sci(SCI_LINESONSCREEN);
    if (linesOn <= 0) linesOn = 50;
    const intptr_t firstDoc = sci(SCI_DOCLINEFROMVISIBLE, uintptr_t(firstVis));
    const intptr_t lastDoc = sci(SCI_DOCLINEFROMVISIBLE, uintptr_t(firstVis + linesOn));
    const intptr_t firstLine = std::max<intptr_t>(0, firstDoc - 20);
    const intptr_t lastLine = std::min<intptr_t>(lineCount - 1, lastDoc + 20);
    const intptr_t start = sci(SCI_POSITIONFROMLINE, uintptr_t(firstLine));
    intptr_t end = (lastLine + 1 < lineCount) ? sci(SCI_POSITIONFROMLINE, uintptr_t(lastLine + 1)) : length;
    end = std::min(end, start + 256 * 1024);   // a minified mega-line must not turn this into a whole-file scan
    if (end <= start) return;

    const intptr_t styledBefore = sci(SCI_GETENDSTYLED);   // restored below: this pass must not rewind it
    sci(SCI_COLOURISE, uintptr_t(start), end);   // style bytes must exist before we trust them

    Languages::Cat cats[CtxKindCount], fsCats[CtxKindCount];
    ctxCats(theme, cats, fsCats);
    if (mode == CtxLua) luaCtxFs(theme, cats, fsCats);
    clearRange(start, end);   // old indicator paint, if any; custom styles were reset by SCI_COLOURISE above

    QByteArray text;
    text.reserve(int(end - start));
    for (intptr_t line = firstLine; line <= lastLine; ++line) {
        const intptr_t lineStart = sci(SCI_POSITIONFROMLINE, uintptr_t(line));
        if (lineStart >= end) break;
        const intptr_t lineLen = sci(SCI_LINELENGTH, uintptr_t(line));
        QByteArray buf(int(lineLen) + 1, '\0');
        sci(SCI_GETLINE, uintptr_t(line), reinterpret_cast<intptr_t>(buf.data()));
        text.append(buf.constData(), int(std::min(lineLen, end - lineStart)));
    }
    if (text.isEmpty()) return;
    const char *s = text.constData();
    const int n = text.size();

    std::vector<CtxToken> toks;
    toks.reserve(512);
    for (int i = 0; i < n; ) {
        if (!ctxIsIdentStart((unsigned char)s[i])) { ++i; continue; }
        int j = i + 1;
        while (j < n && ctxIsIdentChar((unsigned char)s[j])) ++j;
        const int style = int(sci(SCI_GETSTYLEAT, uintptr_t(start + i)));
        if (inStyles(identStyles, style) || inStyles(wordStyles, style) || inStyles(builtinStyles, style)) {
            CtxToken tok;
            tok.start = start + i; tok.end = start + j;
            tok.relStart = i; tok.relEnd = j;
            tok.style = style;
            tok.role = inStyles(wordStyles, style) ? 1 : (inStyles(builtinStyles, style) ? 2 : 0);
            tok.baseCat = tok.role == 1 ? Languages::Keyword
                        : tok.role == 2 ? Languages::Builtin : Languages::Default;
            if (style == SCE_CSS_VALUE) tok.baseCat = Languages::Constant;
            if (style == SCE_MAKE_IDENTIFIER) tok.baseCat = Languages::Property;
            if (style == SCE_RB_WORD_DEMOTED) tok.baseCat = Languages::Keyword;
            tok.text = std::string_view(s + i, size_t(j - i));
            int p = i - 1;
            while (p >= 0 && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) --p;
            if (p >= 0) {
                if (ctxIsIdentChar((unsigned char)s[p]))
                    tok.prevChar = s[p];
                else if (inStyles(operatorStyles, int(sci(SCI_GETSTYLEAT, uintptr_t(start + p))))) {
                    tok.prevChar = s[p];
                    if (s[p] == '.' && p > 0 && s[p - 1] == '.') tok.prevChar = '+';   // concat/range/spread .., not member access
                    tok.prevArrow = s[p] == '>' && p > 0 && s[p - 1] == '-';
                    tok.prevScope = s[p] == ':' && p > 0 && s[p - 1] == ':';
                }
            }
            int q = j;
            while (q < n && (s[q] == ' ' || s[q] == '\t' || s[q] == '\r' || s[q] == '\n')) ++q;
            if (q < n) {
                if (ctxIsIdentChar((unsigned char)s[q]))
                    tok.nextChar = s[q];
                else if (inStyles(operatorStyles, int(sci(SCI_GETSTYLEAT, uintptr_t(start + q))))) {
                    tok.nextChar = s[q];
                    if (s[q] == '.' && q + 1 < n && s[q + 1] == '.') tok.nextChar = '+';   // concat/range/spread .., not member access
                    tok.nextScope = s[q] == ':' && q + 1 < n && s[q + 1] == ':';
                }
            }
            tok.lineStart = true;
            for (int k = i - 1; k >= 0 && s[k] != '\n'; --k)
                if (s[k] != ' ' && s[k] != '\t' && s[k] != '\r') { tok.lineStart = false; break; }
            toks.push_back(tok);
        }
        i = j;
    }

    const bool jsLike = std::strcmp(lang->name, "JavaScript") == 0
                     || std::strcmp(lang->name, "QML") == 0
                     || std::strcmp(lang->name, "Groovy") == 0
                     || mode == CtxMarkup;   // embedded JS support objects
    // Class/type names defined in the scanned range, so bare uses (Person.about)
    // colour as classes without colouring every Capitalized variable (John.length).
    std::vector<std::string_view> classNames;
    for (size_t i = 1; i < toks.size(); ++i) {
        if (toks[i].role != 0
                || !ctxInList(toks[i - 1].text, "class interface enum struct union namespace protocol trait object extension record type impl module package"))
            continue;
        // Only whitespace may separate keyword and name: if the lexer gave
        // the real name a style the scan excludes, the next included token
        // must not be collected in its place, in any language.
        bool adjacent = true;
        for (int p = toks[i - 1].relEnd; p < toks[i].relStart; ++p)
            if (s[p] != ' ' && s[p] != '\t' && s[p] != '\r' && s[p] != '\n') adjacent = false;
        if (adjacent) classNames.push_back(toks[i].text);
    }
    if (mode == CtxLua) {
        // Lua has no class keyword: a class is a Capitalized table, defined as
        // `local Session = { ... }` (or via setmetatable), and often declared
        // in a `---@class Session` annotation inside a comment, where the token
        // scan cannot see it. Collect both, so the definition site and plain
        // references (`__index = Session`) take the class colour and italic,
        // not just contextual uses (Session{...}, Session:method()).
        for (size_t i = 0; i < toks.size(); ++i) {
            const CtxToken &tok = toks[i];
            if (tok.role != 0 || !ctxCapitalized(tok.text) || tok.nextChar != '=')
                continue;
            const bool localDecl = i > 0 && toks[i - 1].text == "local";
            if (!localDecl && !tok.lineStart)
                continue;
            const int eol = int(text.indexOf('\n', tok.relEnd));
            const std::string_view rest(text.constData() + tok.relEnd,
                                        size_t((eol < 0 ? text.size() : eol) - tok.relEnd));
            const size_t eq = rest.find('=');
            if (eq == std::string_view::npos) continue;
            size_t p = eq + 1;
            while (p < rest.size() && (rest[p] == ' ' || rest[p] == '\t')) ++p;
            if (p < rest.size() && (rest[p] == '{' || rest.substr(p, 12) == "setmetatable"))
                classNames.push_back(tok.text);
        }
        for (int pos = int(text.indexOf("@class ")); pos >= 0;
             pos = int(text.indexOf("@class ", pos + 7))) {
            int p = pos + 7;
            while (p < n && (s[p] == ' ' || s[p] == '\t')) ++p;
            int q = p;
            while (q < n && ctxIsIdentChar((unsigned char)s[q])) ++q;
            if (q > p) classNames.push_back(std::string_view(s + p, size_t(q - p)));
        }
    }

    struct CtxRange { intptr_t pos, len; int kind; };
    std::vector<CtxRange> ranges;
    for (size_t i = 0; i < toks.size(); ++i) {
        const int kind = ctxClassify(toks, i, text, mode, jsLike, classNames);
        if (kind < 0) continue;
        const Languages::Cat base = Languages::Cat(toks[i].baseCat);
        const int baseFs = (mode == CtxLua && base == Languages::Keyword
                            && luaKeywordItalicFallback(theme))
                               ? Languages::FsItalic : theme.fontStyle[base];
        if (cats[kind] == base && theme.fontStyle[fsCats[kind]] == baseFs)
            continue;   // already that colour and font style; relexing removed any stale paint
        ranges.push_back({toks[i].start, toks[i].end - toks[i].start, kind});
    }
    // Paint in document order, never grouped by kind: SCI_STARTSTYLING rewinds
    // the styled position to its argument, so painting an early token last
    // makes the next paint relex from there and overwrite every custom style
    // after it (second `my` and `print` reverting to keyword pink in Perl).
    for (const auto &r : ranges) {
        sci(SCI_STARTSTYLING, uintptr_t(r.pos), 0);
        sci(SCI_SETSTYLING, uintptr_t(r.len), kCtxStyle0 + r.kind);
    }
    // Mark the whole scanned range as styled: it was colourised above and the
    // custom styles are part of that result, so paint must not relex it.
    // Never move the mark backwards, or everything below the view gets lexed again.
    sci(SCI_STARTSTYLING, uintptr_t(std::max(styledBefore, end)), 0);
}

// Slim, flat scrollbars (Geany-like): no arrow buttons, no outline, a rounded handle coloured from
// the theme (mid, brighter on hover/drag) on a track that matches the editor background.
// Set on the scrollbar widgets themselves, so nothing else in the window is affected.
static QString scrollbarCss(const Theme &t, int hInset = 0, const QColor &track = QColor())   // hInset: left gap of the horizontal bar (the gutter); track: default = editor background
{
    // Used by the horizontal dialog/results bars. The vertical bars are drawn by EditorScrollStyle (ScrollStyle.h) with
    // the same look, because a stylesheet cannot cap a handle's length.
    // Handles run flush to the OUTER edge (right for the vertical bar, bottom for the horizontal one), with the
    // visual gap on the inner side: a gap at the outer edge is dead track at a maximized/fullscreen window's edge.
    return QStringLiteral(
        "QScrollBar:vertical { background: %1; width: 10px; margin: 0; border: none; }"
        "QScrollBar:horizontal { background: %1; height: 6px; margin: 0 0 0 %4px; border: none; }"
        "QScrollBar::handle:vertical { background: %2; border: none; border-radius: 4px; min-height: 28px; margin: 1px 0 1px 2px; }"
        "QScrollBar::handle:horizontal { background: %2; border: none; border-radius: 2px; min-width: 28px; margin: 2px 1px 0 1px; }"
        "QScrollBar::handle:hover, QScrollBar::handle:pressed { background: %3; }"
        "QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }"
        "QScrollBar::add-page, QScrollBar::sub-page { background: none; }")
        .arg((track.isValid() ? track : t.editorBackground).name(), t.mid.name(), t.midlight.name())
        .arg(hInset);
}

// Give the editor's two scrollbars the flat themed look through EditorScrollStyle (colours from the theme, the
// horizontal bar inset by the gutter). The style is created once and lives as a child of the editor; later calls only
// refresh colours/inset and repaint. Handle length limits (width/48, height/27) are inside the style.
static void applyEditorScrollStyle(ScintillaEditBase *ed, const Theme &t, int hInset, const Config &cfg)
{
    EditorScrollStyle *st = nullptr;   // no Q_OBJECT in EditorScrollStyle, so findChild<T>() will not compile; dynamic_cast instead
    for (QObject *child : ed->children())
        if ((st = dynamic_cast<EditorScrollStyle *>(child))) break;
    const bool fresh = !st;
    if (fresh) st = new EditorScrollStyle(nullptr);
    st->setColors(t.editorBackground, t.mid, t.midlight);
    st->setHInset(hInset);
    st->setThicknessDivisors(cfg.vScrollThicknessDivisor, cfg.hScrollThicknessDivisor);
    st->setLengthDivisors(cfg.hScrollMaxLengthDivisor, cfg.vScrollMinLengthDivisor);
    if (fresh) st->setParent(ed);
    for (QScrollBar *bar : { ed->verticalScrollBar(), ed->horizontalScrollBar() }) {
        if (!bar) continue;
        if (fresh) { bar->setStyleSheet(QString()); bar->setStyle(st); }
        bar->updateGeometry();
        bar->update();
    }
    applyScrollCorner(ed, t.editorBackground);   // the square where the two bars meet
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
    applyEditorScrollStyle(m_ed, m_theme, m_hInset, m_cfg);
}

// Italic styles need an italic face. If the chosen editor font has none (Fira Code
// is the usual culprit: regular/bold only), Qt/fontconfig matching quietly returns
// the upright face and SCI_STYLESETITALIC appears to do nothing, while bold works
// because a bold face exists. In that case borrow the closest-width installed
// monospace family that does have an italic, for italic styles only. When the
// chosen font has its own italic this returns it unchanged and nothing changes.
static QString italicFamilyFor(const QString &family, int size)
{
    // applyStyles runs on every theme/language change; scanning font families
    // each time would be wasteful, so cache on (family, size). The scan below is the one slow step of
    // the editor start (every installed family is probed), so its answer is also kept in gilamp.conf
    // ([Cache] italicKey / italicFamily) and reused by the next launch; it is only redone when the font
    // or its size changes, or when the remembered fallback is no longer installed.
    static QString cachedFamily, cachedResult;
    static int cachedSize = -1;
    if (family == cachedFamily && size == cachedSize)
        return cachedResult;
    const auto hasItalic = [](const QString &fam) {
        for (const QString &style : QFontDatabase::styles(fam))
            if (style.contains(QLatin1String("Italic"), Qt::CaseInsensitive)
                    || style.contains(QLatin1String("Oblique"), Qt::CaseInsensitive))
                return true;
        return false;
    };
    const QString diskKey = family + QLatin1Char('|') + QString::number(size);
    QString result = family;
    if (!hasItalic(family) && !hasItalic(QFontInfo(QFont(family)).family())) {
        // second check above resolves aliases like "Monospace"
        const QString remembered = Config::italicCacheFamily(diskKey);
        if (!remembered.isEmpty() && (remembered == family || QFontDatabase::hasFamily(remembered))) {
            result = remembered;                        // same font and size as last run: skip the scan
        } else {
            const QString probe = QStringLiteral("MMMMMMMMMM");
            const double target = QFontMetricsF(QFont(family, size)).horizontalAdvance(probe);
            QString best;
            double bestScore = 1e9;
            for (const QString &fam : QFontDatabase::families()) {
                if (fam == family || !QFontDatabase::isFixedPitch(fam) || !hasItalic(fam))
                    continue;
                double score = std::abs(QFontMetricsF(QFont(fam, size)).horizontalAdvance(probe) - target);
                // prefer families that look like code fonts over e.g. a mono CJK fallback
                if (!fam.contains(QLatin1String("Mono"), Qt::CaseInsensitive)
                        && !fam.contains(QLatin1String("Code"), Qt::CaseInsensitive)
                        && !fam.contains(QLatin1String("Console"), Qt::CaseInsensitive))
                    score += 4.0;
                if (score < bestScore) { bestScore = score; best = fam; }
            }
            if (!best.isEmpty())
                result = best;
            Config::saveItalicCache(diskKey, result);   // remember for the next launch
        }
    }
    cachedFamily = family;
    cachedSize = size;
    cachedResult = result;
    return result;
}

// Selection colours. Every selection state Scintilla
// distinguishes (active, additional, secondary, inactive) uses
// the theme selection colours, so the inactivity switch on
// window focus loss, and the secondary switch on
// primary-selection loss, never change the selection visual.
// Scintilla's defaults would switch an unfocused selection to a
// grey background with syntax foregrounds preserved.
void MainWindow::applySelectionVisual()
{
    if (!m_ed) return;
    static constexpr int kBacks[] = {
        SC_ELEMENT_SELECTION_BACK, SC_ELEMENT_SELECTION_ADDITIONAL_BACK,
        SC_ELEMENT_SELECTION_SECONDARY_BACK, SC_ELEMENT_SELECTION_INACTIVE_BACK,
    };
    static constexpr int kTexts[] = {
        SC_ELEMENT_SELECTION_TEXT, SC_ELEMENT_SELECTION_ADDITIONAL_TEXT,
        SC_ELEMENT_SELECTION_SECONDARY_TEXT, SC_ELEMENT_SELECTION_INACTIVE_TEXT,
    };
    const intptr_t back = bgr(m_theme.selection) | (intptr_t(0xff) << 24);
    const intptr_t fore = bgr(m_theme.selectionText) | (intptr_t(0xff) << 24);
    for (int el : kBacks) sci(SCI_SETELEMENTCOLOUR, uintptr_t(el), back);
    for (int el : kTexts) sci(SCI_SETELEMENTCOLOUR, uintptr_t(el), fore);
    // Fill the selection to the right edge on lines whose EOL is
    // selected. A short selected line whose text is scrolled off
    // the left then still shows as selected across the visible
    // row, instead of looking unselected.
    sci(SCI_SETSELEOLFILLED, 1);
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
    // Monospaced fonts: work out ASCII widths by arithmetic instead of shaping every run,
    // which makes long lines far cheaper to edit. Checked per font, so others are unaffected.
    sci(SCI_STYLESETCHECKMONOSPACED, STYLE_DEFAULT, 1);   // STYLECLEARALL copies it to all styles
    sci(SCI_STYLECLEARALL);

    { const QByteArray gfam = m_cfg.gutterFontFamily.toUtf8();
      sci(SCI_STYLESETFONT, STYLE_LINENUMBER, reinterpret_cast<intptr_t>(gfam.constData()));
      sci(SCI_STYLESETSIZE, STYLE_LINENUMBER, m_cfg.gutterFontSize); }
    // Line number margin
    sci(SCI_STYLESETFORE, STYLE_LINENUMBER, bgr(m_theme.lineNumber));
    sci(SCI_STYLESETBACK, STYLE_LINENUMBER, bgr(m_theme.lineNumberBackground));
    sci(SCI_STYLESETFORE, STYLE_INDENTGUIDE, bgr(m_theme.fold));          // indentation guides: same grey as the fold lines
    sci(SCI_STYLESETBACK, STYLE_INDENTGUIDE, bgr(bg));
    sci(SCI_SETCARETFORE, bgr(m_theme.caret));
    applySelectionVisual();
    // Caret line: the tint is blended into an opaque colour and drawn UNDER the text
    // (SC_ALPHA_NOALPHA). The old translucent overlay was painted over the glyphs and
    // dimmed them; this leaves text colours exactly as they are on other lines.
    // Theme::caretLineBackground() is also the search results panel background.
    sci(SCI_SETCARETLINEBACK, bgr(m_theme.caretLineBackground()));
    sci(SCI_SETCARETLINEVISIBLE, 1);
    sci(SCI_SETCARETLINEBACKALPHA, SC_ALPHA_NOALPHA);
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
    const QString italicFam = italicFamilyFor(m_cfg.fontFamily, m_cfg.fontSize);
    const QByteArray italicFamUtf8 = italicFam.toUtf8();
    if (m_lang) {
        for (int i = 0; i < m_lang->nStyles; ++i) {
            const auto &sm = m_lang->styles[i];
            sci(SCI_STYLESETFORE, sm.style, bgr(m_theme.syntax[sm.cat]));
            // bold/italic come from the theme's per-category font style,
            // unless the style map pins its own (markdown **bold** / *italic*)
            int fs = sm.fs >= 0 ? sm.fs : m_theme.fontStyle[sm.cat];
            if (sm.fs < 0 && sm.cat == Languages::Keyword
                    && std::strcmp(m_lang->lexer, "lua") == 0
                    && luaKeywordItalicFallback(m_theme))
                fs |= Languages::FsItalic;   // Lua fallback, see luaCtxFs
            sci(SCI_STYLESETBOLD, sm.style, (fs & Languages::FsBold) ? 1 : 0);
            sci(SCI_STYLESETITALIC, sm.style, (fs & Languages::FsItalic) ? 1 : 0);
            // STYLECLEARALL above reset every style to the editor font; italic styles
            // may need the fallback family (see italicFamilyFor) to actually slant.
            if ((fs & Languages::FsItalic) && italicFam != m_cfg.fontFamily)
                sci(SCI_STYLESETFONT, sm.style, reinterpret_cast<intptr_t>(italicFamUtf8.constData()));
        }
    }
    // Plain text (TextLexer): each rule borrows the look of a Python token.
    if (!m_lang) {
        const auto set = [this, &italicFam, &italicFamUtf8](int style, Languages::Cat cat, bool fontStyle) {
            sci(SCI_STYLESETFORE, style, bgr(m_theme.syntax[cat]));
            const int fs = fontStyle ? m_theme.fontStyle[cat] : 0;
            sci(SCI_STYLESETBOLD, style, (fs & Languages::FsBold) ? 1 : 0);
            sci(SCI_STYLESETITALIC, style, (fs & Languages::FsItalic) ? 1 : 0);
            if ((fs & Languages::FsItalic) && italicFam != m_cfg.fontFamily)
                sci(SCI_STYLESETFONT, style, reinterpret_cast<intptr_t>(italicFamUtf8.constData()));
        };
        set(TextStyle::Paren, Languages::Keyword, false);     // try / except
        set(TextStyle::Bracket, Languages::Function, false);  // @decorator
        set(TextStyle::Quote, Languages::Doc, true);          // """ docstring """
        set(TextStyle::Comment, Languages::Comment, true);    // # comment
        set(TextStyle::Operator, Languages::Number, false);   // 0.5   (also installed / upgraded packages)
        set(TextStyle::Removed, m_theme.ctxThis, false);      // self   (removed packages)
        set(TextStyle::Host, Languages::Builtin, false);         // max / min   (link host)
    }
    // Contextual-pass custom styles (see recolourVisible): colour from the
    // ctx* category, bold/italic from the ctx*Fs category. STYLECLEARALL above
    // already gave them the editor font, size and background.
    {
        Languages::Cat cats[CtxKindCount], fsCats[CtxKindCount];
        ctxCats(m_theme, cats, fsCats);
        if (m_lang && std::strcmp(m_lang->lexer, "lua") == 0)
            luaCtxFs(m_theme, cats, fsCats);
        for (int k = 0; k < CtxKindCount; ++k) {
            const int style = kCtxStyle0 + k;
            const int fs = m_theme.fontStyle[fsCats[k]];
            sci(SCI_STYLESETFORE, style, bgr(m_theme.syntax[cats[k]]));
            sci(SCI_STYLESETBOLD, style, (fs & Languages::FsBold) ? 1 : 0);
            sci(SCI_STYLESETITALIC, style, (fs & Languages::FsItalic) ? 1 : 0);
            if ((fs & Languages::FsItalic) && italicFam != m_cfg.fontFamily)
                sci(SCI_STYLESETFONT, style, reinterpret_cast<intptr_t>(italicFamUtf8.constData()));
        }
    }
    // Results panel background: the caret-line colour, scrollbar tracks
    // and the splitter strip with the pill and close cross included.
    const QColor panelBackground = m_theme.caretLineBackground();
    const QString sbCss = scrollbarCss(m_theme, 0, panelBackground);
    applyEditorScrollStyle(m_ed, m_theme, m_hInset, m_cfg);
    // Theme accent: its usual orange (Number colour, as the toast), not a fixed
    // orange. Shared by the results drag pill, the unhovered close cross and
    // the query in the results title. Match colour: the theme's standout blue
    // (Link colour), for the matched substring in each result row.
    const QColor accent = m_theme.syntax[Languages::Number];
    const QColor match = m_theme.syntax[Languages::Link];
    if (auto *split = dynamic_cast<PillSplitter *>(m_split))
        split->setHandleStyle(panelBackground, accent, m_cfg.hScrollThicknessDivisor, m_cfg.hScrollMaxLengthDivisor);
    if (m_results) m_results->setChromeStyle(accent, match, panelBackground,
                                             m_theme.highlight, m_theme.highlightedText);
    if (m_results) m_results->setScrollStyle(sbCss, panelBackground, m_theme.mid,
                                             m_theme.midlight, m_cfg.vScrollThicknessDivisor,
                                             2 * m_cfg.vScrollMinLengthDivisor);   // tiny bar: half the minimum tab length
    if (m_fileDlg) m_fileDlg->setScrollStyle(scrollbarCss(m_theme, 0, m_theme.base), m_theme.base,
                                             m_theme.mid, m_theme.midlight,
                                             m_cfg.vScrollThicknessDivisor, m_cfg.vScrollMinLengthDivisor);
    installScrollEdgeGrab();
    applyView();
    updateLineMargin(true);   // font metrics changed
    scheduleRecolour(this, m_ed, 0, [this]{ recolourVisible(m_ed, m_lang, m_theme); });   // theme/language colours changed
}

void MainWindow::applyLexer()
{
    if (!m_ed) return;
    // Per-language indentation (Languages.h: tabWidth / useTabs); plain text and unknown files get 4 spaces.
    sci(SCI_SETUSETABS, (m_lang && m_lang->useTabs) ? 1 : 0);
    sci(SCI_SETTABWIDTH, m_lang ? m_lang->tabWidth : 4);
    sci(SCI_CLEARDOCUMENTSTYLE);                       // drop stale style bytes from a previous language
    // Files without a language get the light text highlighting; huge ones stay plain, like code.
    Scintilla::ILexer5 *lx = m_lang ? CreateLexer(m_lang->lexer)   // static Lexilla, cheap; only called on demand
                           : sci(SCI_GETLENGTH) <= 8 * 1024 * 1024 ? new TextLexer
                           : CreateLexer("null");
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
    scheduleRecolour(this, m_ed, 0, [this]{ recolourVisible(m_ed, m_lang, m_theme); });   // new lexer/document: recolour once it paints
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
    const int foldW = m_lang ? foldWidth() : 0;
    if (int(sci(SCI_GETMARGINWIDTHN, 0)) != needed) sci(SCI_SETMARGINWIDTHN, 0, needed);
    if (int(sci(SCI_GETMARGINWIDTHN, 2)) != foldW) sci(SCI_SETMARGINWIDTHN, 2, foldW);
    syncHScrollInset();
}

void MainWindow::updateTitle()
{
    const QString name = m_path.isEmpty() ? tr("Untitled") : QFileInfo(m_path).absoluteFilePath();
    setWindowTitle(name);
}

static void positionResultsClose(QSplitter *split, SearchResultsPanel *results);   // defined below

// Shared banner look: big bold theme Error colour on a reddened
// window background. Used by the read-only and root banners alike.
void MainWindow::styleBanner(QLabel *banner)
{
    if (!banner) return;
    QFont f(m_cfg.fontFamily);
    f.setPointSize(qMax(12, m_cfg.fontSize * 2));
    f.setBold(true);
    banner->setFont(f);
    QPalette pal = banner->palette();
    const QColor err = m_theme.syntax[Languages::Error];
    pal.setColor(QPalette::WindowText, err);
    QColor bg = m_theme.window;
    bg.setRed(qMin(255, bg.red() + 40));
    bg.setGreen(qMax(0, bg.green() - 10));
    bg.setBlue(qMax(0, bg.blue() - 10));
    pal.setColor(QPalette::Window, bg);
    banner->setPalette(pal);
}

void MainWindow::setExternallyModified(bool on)
{
    m_externallyModified = on;
    // Hide Save completely while read-only (removes it from the File menu and disables Ctrl+S).
    // Root gets no exemption: an externally changed file stays protected.
    if (m_saveAct)
        m_saveAct->setVisible(!on);
    if (m_staleBanner) {
        m_staleBanner->setVisible(on);
        if (on) styleBanner(m_staleBanner);
    }
    // The banner shifts the splitter; keep the close overlay glued to its strip.
    QTimer::singleShot(0, this, [this]{ positionResultsClose(m_split, m_results); });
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
    // Re-watching swallows our own pending fileChanged (the old watch
    // is removed before Qt delivers it), so the ignore flag must not
    // survive this: left armed, it eats the next external save.
    m_ignoreNextChange = false;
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

// The results close cross overlays the splitter strip, right edge, button top on the strip
// top, so the cross top lines up with the pill top (strip top + 2) and the pill stays
// centred. Button width matches the painted vertical handle thickness below it. The
// overlay's parent is the splitter's parent (central), never the splitter itself: a
// QSplitter adopts child widgets as panes. Called on resize, drag, show, hide, banner.
static void positionResultsClose(QSplitter *split, SearchResultsPanel *results)
{
    if (!split || !results) return;
    QWidget *host = split->parentWidget();
    if (!host) return;
    PanelCloseButton *close = nullptr;   // no Q_OBJECT in PanelCloseButton: dynamic_cast, not findChild<T>()
    for (QObject *child : host->children())
        if ((close = dynamic_cast<PanelCloseButton *>(child))) break;
    if (!close) return;   // not detached yet
    QSplitterHandle *handle = split->handle(1);
    if (!handle) return;
    close->setVisible(!results->isHidden());
    if (results->isHidden()) return;
    QScrollBar *bar = results->verticalScrollBar();
    if (bar && bar->isVisible() && bar->width() > 4 && bar->width() < 80)
    {
        const int thick = qMax(2, bar->width() - 2);   // painted handle = track - 2 px gap
        close->setFixedSize(thick, thick + 2);
    }
    close->move(split->x() + split->width() - close->width(), split->y() + handle->y());
    close->raise();
}

void MainWindow::resizeEvent(QResizeEvent *e)
{
    QMainWindow::resizeEvent(e);
    if (m_toast && m_toast->isVisible())
        positionToast();
    positionResultsClose(m_split, m_results);
    QTimer::singleShot(0, this, [this]{ positionResultsClose(m_split, m_results); });   // after layout settles
}

// Edge scrollbar grab, support code (the grab itself is in eventFilter(), on the raw window events):
// on Sway/qtile the rightmost column / bottom row of the screen is reported as just outside the
// surface, so the bars never receive those presses. We judge by geometry and drive the thumb ourselves.
// The override arrow held while the pointer is geometrically over a
// scrollbar (see updateEdgeHover). Guarded so set/restore pair up
// exactly; the WaitCursor in search/replace stacks on top and
// restores back to this, which is what we want.
void MainWindow::setScrollCursorOverride(bool on)
{
    if (on == m_scrollCursorOverride) return;
    m_scrollCursorOverride = on;
    if (on) QApplication::setOverrideCursor(Qt::ArrowCursor);
    else    QApplication::restoreOverrideCursor();
}

// Deferred re-check after a resize/activation: a retile under a
// stationary pointer may deliver no move/enter, leaving Qt's cursor
// state describing wherever the bar used to be.
void MainWindow::refreshScrollCursor()
{
    if (!m_ed) { setScrollCursorOverride(false); return; }
    const QPoint gp = QCursor::pos();
    bool over = false;
    if (QScrollBar *vsb = m_ed->verticalScrollBar(); vsb && vsb->isVisible()) {
        const QPoint p = vsb->mapFromGlobal(gp);
        over = p.x() >= 0 && p.x() < vsb->width() + 2 && p.y() >= 0 && p.y() < vsb->height();
    }
    if (!over) {
        if (QScrollBar *hsb = m_ed->horizontalScrollBar(); hsb && hsb->isVisible()) {
            const QPoint p = hsb->mapFromGlobal(gp);
            over = p.y() >= 0 && p.y() < hsb->height() + 2 && p.x() >= 0 && p.x() < hsb->width();
        }
    }
    if (!over && m_results) {
        if (QScrollBar *rsb = m_results->verticalScrollBar(); rsb && rsb->isVisible()) {
            const QPoint p = rsb->mapFromGlobal(gp);
            over = p.x() >= 0 && p.x() < rsb->width() + 2 && p.y() >= 0 && p.y() < rsb->height();
        }
    }
    const Qt::MouseButtons buttons = QGuiApplication::mouseButtons();
    const bool edgeDrag = (m_vScrollDragging || m_hScrollDragging || m_rScrollDragging) && (buttons & Qt::LeftButton);
    setScrollCursorOverride(edgeDrag || (over && buttons == Qt::NoButton));
}

void MainWindow::installScrollEdgeGrab()
{
    if (!m_ed) return;
    QScrollBar *vsb = m_ed->verticalScrollBar();
    if (!vsb) return;
    // Explicit arrow on the scroll area and both bars, so they never
    // inherit a stray I-beam; the viewport keeps Scintilla's own
    // dynamic text/margin cursors.
    m_ed->setCursor(Qt::ArrowCursor);
    vsb->setCursor(Qt::ArrowCursor);
    // The bars' own filters only watch for Resize (a re-tile under a stationary pointer); pointer handling is on the window.
    vsb->removeEventFilter(this);   // idempotent: applyStyles can run again on theme change
    vsb->installEventFilter(this);
    vsb->setMouseTracking(true);
    if (QScrollBar *hsb = m_ed->horizontalScrollBar()) {
        hsb->setCursor(Qt::ArrowCursor);
        hsb->removeEventFilter(this);
        hsb->installEventFilter(this);
        hsb->setMouseTracking(true);
    }
    if (QScrollBar *rsb = m_results ? m_results->verticalScrollBar() : nullptr) {
        rsb->setCursor(Qt::ArrowCursor);
        rsb->removeEventFilter(this);
        rsb->installEventFilter(this);
        rsb->setMouseTracking(true);
    }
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
    scheduleRecolour(this, m_ed, 0, [this]{ recolourVisible(m_ed, m_lang, m_theme); });   // plain text now: no contextual paint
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
    dlg->setScrollStyle(scrollbarCss(m_theme, 0, m_theme.base), m_theme.base, m_theme.mid,
                        m_theme.midlight, m_cfg.vScrollThicknessDivisor, m_cfg.vScrollMinLengthDivisor);
    dlg->setStart(FilePicker::defaultStartDir());          // ~/Downloads if present, else home
    // No raise()/activateWindow(): the WM decides focus.
    connect(dlg, &FilePicker::picked, this, [this](const QString &f){ openPath(f); });
    connect(dlg, &QObject::destroyed, this, [this]{ m_fileDlg = nullptr; });
    dlg->show();
}

// Non-modal error popup: QMessageBox::critical() is a blocking exec() call,
// so it grabs focus exactly like the dialogs this file now avoids.
// Text only, like showNotice: no Critical icon, and no stock-icon
// standard button (setStandardButtons pulls the theme icon into OK).
static void showCritical(QWidget *parent, const QString &title, const QString &text)
{
    auto *box = new QMessageBox(parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::NonModal);
    box->setIcon(QMessageBox::NoIcon);
    box->setWindowTitle(title);
    box->setText(text);
    auto *ok = box->addButton(QMessageBox::tr("OK"), QMessageBox::AcceptRole);
    box->setDefaultButton(ok);
    box->setEscapeButton(ok);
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
    scheduleRecolour(this, m_ed, 0, [this]{ recolourVisible(m_ed, m_lang, m_theme); });   // after the swap paints: visible range only, never on the load path
    QTimer::singleShot(50, this, [this, id = job->id]{ warmFonts(0, id); });
}

// Load fallback fonts in idle slices, so the first scroll does not stall on them.
void MainWindow::warmFonts(intptr_t line, quint64 id)
{
    if (!m_ed || id != m_loadSeq) return;                 // another file since
    const intptr_t count = std::min<intptr_t>(sci(SCI_GETLINECOUNT), 2000);
    for (; line < count; ++line) {
        const intptr_t len = sci(SCI_LINELENGTH, line);
        if (len <= 0 || len > 1000) continue;
        std::string text(size_t(len) + 1, '\0');
        sci(SCI_GETLINE, line, reinterpret_cast<intptr_t>(text.data()));
        if (std::all_of(text.begin(), text.end(),
                        [](char c){ return static_cast<unsigned char>(c) < 0x80; }))
            continue;
        for (int style = 0; style <= 5; ++style)          // the props lexer's styles
            sci(SCI_TEXTWIDTH, style, reinterpret_cast<intptr_t>(text.c_str()));
        QTimer::singleShot(0, this, [this, line, id]{ warmFonts(line + 1, id); });
        return;                                           // let input and paint run
    }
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
    scheduleRecolour(this, m_ed, 0, [this]{ recolourVisible(m_ed, m_lang, m_theme); });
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
    dlg->setScrollStyle(scrollbarCss(m_theme, 0, m_theme.base), m_theme.base, m_theme.mid,
                        m_theme.midlight, m_cfg.vScrollThicknessDivisor, m_cfg.vScrollMinLengthDivisor);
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
    if (!f.open(QIODevice::WriteOnly)) {
        m_ignoreNextChange = false;
        showCritical(this, tr("GiLamp"), tr("Cannot save %1:\n%2").arg(path, f.errorString()));
        return false;
    }
    // Root must not steal the file: QSaveFile's temp file is root-owned,
    // and commit() renames it over the original. Copy the original owner,
    // group and mode onto the temp file first, so the rename lands with
    // the original metadata and no root-owned window in between.
    // fchown before fchmod: chown can clear setuid/setgid bits.
    if (::geteuid() == 0) {
        struct stat st;
        if (::stat(QFile::encodeName(path).constData(), &st) == 0 &&
            (::fchown(f.handle(), st.st_uid, st.st_gid) != 0 ||
             ::fchmod(f.handle(), st.st_mode & 07777) != 0)) {
            const QString err = QString::fromLocal8Bit(std::strerror(errno));
            f.cancelWriting();
            m_ignoreNextChange = false;
            showCritical(this, tr("GiLamp"),
                         tr("Cannot save %1:\nCould not preserve its original owner and permissions: %2")
                             .arg(path, err));
            return false;
        }
    }
    if (f.write(buf.constData(), len) != len || !f.commit()) {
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
    dlg->setScrollStyle(m_theme.window, m_theme.mid, m_theme.midlight,   // track = dialog background
                        m_cfg.vScrollThicknessDivisor, m_cfg.vScrollMinLengthDivisor);
    dlg->setHeadingColor(m_theme.headingAccent());
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowModality(Qt::NonModal);
    auto applyPrefs = [this, dlg]{
        dlg->apply(m_cfg);
        if (!m_cfg.save())
            showCritical(this, tr("GiLamp"),
                         tr("Cannot save preferences to %1.").arg(Config::path()));
        applyTheme();
        applyStyles();
        dlg->setHeadingColor(m_theme.headingAccent());
        dlg->setScrollStyle(m_theme.window, m_theme.mid, m_theme.midlight,
                            m_cfg.vScrollThicknessDivisor, m_cfg.vScrollMinLengthDivisor);
        applyMenuFont();
        applySearchFont();
    };
    connect(dlg, &PreferencesDialog::applyRequested, this, applyPrefs);   // Apply: same work, dialog stays open
    connect(dlg, &QDialog::accepted, this, applyPrefs);
    dlg->show();   // NOT open(): QDialog::open() is modal by definition and overrides NonModal
}

void MainWindow::showCredits()
{
    // Attribution panel text: Scintilla/Lexilla notice + theme creators.
    // None of the built-in themes are gilamp's own work (see the text).
    static const char kCreditsText[] = R"CREDITS(
Credits
=======

Editor component
----------------

gilamp's editing component and syntax lexers are Scintilla and Lexilla,
created by Neil Hodgson.

License for Lexilla, Scintilla, and SciTE

Copyright 1998-2021 by Neil Hodgson <neilh@scintilla.org>

All Rights Reserved

Permission to use, copy, modify, and distribute this software and its
documentation for any purpose and without fee is hereby granted,
provided that the above copyright notice appear in all copies and that
both that copyright notice and this permission notice appear in
supporting documentation.

NEIL HODGSON DISCLAIMS ALL WARRANTIES WITH REGARD TO THIS
SOFTWARE, INCLUDING ALL IMPLIED WARRANTIES OF MERCHANTABILITY
AND FITNESS, IN NO EVENT SHALL NEIL HODGSON BE LIABLE FOR ANY
SPECIAL, INDIRECT OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS,
WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER
TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE
OR PERFORMANCE OF THIS SOFTWARE.

Colour themes
-------------

None of the built-in colour themes were created by the author of gilamp.
Each theme's palette and design are the work of its original creator(s)
below, adapted here for gilamp's syntax categories. The themes remain
the copyright of their respective creators and are used under the
licences noted. Theme names belong to their respective projects; no
endorsement by any of them is implied.

Tokyo Night Storm, Tokyo Night, Tokyo Night Moon, Tokyo Night Light
    Enkia (Tokyo Night for Visual Studio Code, MIT) and
    Folke Lemaitre (tokyonight.nvim, Apache-2.0; Moon palette and
    italic rules)
    https://github.com/enkia/tokyo-night-vscode-theme
    https://github.com/folke/tokyonight.nvim

Catppuccin Latte, Catppuccin Frappe, Catppuccin Macchiato, Catppuccin Mocha
    The Catppuccin project and its contributors (originally created
    by Pocco81); palette and Visual Studio Code port by Catppuccin, MIT
    https://github.com/catppuccin/catppuccin
    https://github.com/catppuccin/vscode

Ayu Dark, Ayu Mirage, Ayu Light
    Ike Kurghinyan (ayu for Visual Studio Code); original Ayu theme
    by dempfi, ayu-colors palette by Konstantin Pschera, MIT
    https://github.com/ayu-theme/vscode-ayu

Bluloco Dark
    Umut Topuzoğlu (uloco), LGPL-3.0
    https://github.com/uloco/theme-bluloco-dark

Cobalt2
    Wes Bos, MIT
    https://github.com/wesbos/cobalt2-vscode

Dracula
    Zeno Rocha and the Dracula Theme contributors, MIT
    https://github.com/dracula/dracula-theme

Everforest
    Sainnhe Park (sainnhe) and contributors, MIT
    https://github.com/sainnhe/everforest

GitHub Dark
    GitHub's Primer team, MIT
    https://github.com/primer/github-vscode-theme

Gruvbox
    Pavel Pertsev (morhetz), MIT/X11
    https://github.com/morhetz/gruvbox

Kanagawa
    Tommaso Laurenzi (rebelot), MIT
    https://github.com/rebelot/kanagawa.nvim

Monokai
    Monokai and Monokai Pro colour schemes created by
    Wimer Hazenberg (Monokai); community-edition adaptation via
    Kate's Monokai-Pro-CE theme, after Subtheme's Monokai Pro
    adaptation (MIT). Monokai Pro colours are copyright Monokai.
    https://monokai.pro

Nightfox
    EdenEast, MIT
    https://github.com/EdenEast/nightfox.nvim

Noctis, Noctis Azureus, Noctis Bordo, Noctis Hibernus, Noctis Lilac,
Noctis Lux, Noctis Minimus, Noctis Obscuro, Noctis Sereno, Noctis Uva,
Noctis Viola
    Liviu Schera and contributors, MIT
    https://github.com/liviuschera/noctis

Nord
    Sven Greb and Arctic Ice Studio, MIT
    https://github.com/nordtheme/nord

One Dark Pro
    Binaryify, MIT; based on Atom's One Dark theme
    https://github.com/Binaryify/OneDark-Pro

One Monokai
    Joshua Azemoh (azemoh), MIT
    https://github.com/azemoh/vscode-one-monokai

Rose Pine
    The Rosé Pine project (mvllow) and contributors, MIT
    https://github.com/rose-pine/rose-pine-theme

Full licence texts for the themes above are available from their
respective project pages linked here.
)CREDITS";
    // Same no-grab policy as preferences(): heap dialog, non-modal, show().
    auto *dlg = new QDialog(this);
    dlg->setWindowTitle(tr("Credits"));
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowModality(Qt::NonModal);
    auto *lay = new QVBoxLayout(dlg);
    auto *text = new QPlainTextEdit(QString::fromUtf8(kCreditsText), dlg);
    text->setReadOnly(true);
    text->setLineWrapMode(QPlainTextEdit::NoWrap);
    text->setFont(QFont(m_cfg.fontFamily, m_cfg.fontSize));
    // Same vertical bar as the editor/dialogs: EditorScrollStyle + edge grab
    // (track = base, the text area background, like the file picker list).
    applyVerticalScrollStyle(dlg, text->verticalScrollBar(), m_theme.base, m_theme.mid,
                             m_theme.midlight, m_cfg.vScrollThicknessDivisor,
                             m_cfg.vScrollMinLengthDivisor);
    installVerticalScrollEdgeGrab(dlg, { text->verticalScrollBar() });
    text->horizontalScrollBar()->setStyleSheet(scrollbarCss(m_theme, 0, m_theme.base));
    lay->addWidget(text);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    if (auto *closeBtn = buttons->button(QDialogButtonBox::Close)) {
        closeBtn->setIcon(QIcon());   // text only: no themed X
        closeBtn->setText(tr("Close"));
    }
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::close);
    lay->addWidget(buttons);
    dlg->resize(780, 660);
    dlg->show();   // NOT exec()/open(): no local event loop, no focus grab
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
        const QString raw = QString::fromUtf8(buf.constData());
        QString text = raw.trimmed();
        if (text.size() > kMaxChars) text = text.left(kMaxChars) + QChar(0x2026);
        SearchHit h;
        h.line = int(line); h.col = int(s - ls); h.len = int(e - s); h.text = text;
        // Match range within the trimmed display text, for colouring in the
        // panel: byte offsets to characters, minus the trimmed leading space,
        // clamped to what is actually shown (truncation ellipsis excluded).
        {
            int leading = 0;
            while (leading < raw.size() && raw.at(leading).isSpace()) ++leading;
            const int lineBytes = int(buf.size()) - 1;
            const int colBytes = qBound(0, h.col, lineBytes);
            const int lenBytes = qBound(0, h.len, lineBytes - colBytes);
            h.textCol = QString::fromUtf8(buf.constData(), colBytes).size() - leading;
            h.textLen = QString::fromUtf8(buf.constData() + colBytes, lenBytes).size();
            if (h.textCol < 0) { h.textLen += h.textCol; h.textCol = 0; }
            const int shown = qMin(int(text.size()), kMaxChars);
            if (h.textCol >= shown || h.textLen <= 0) { h.textCol = -1; h.textLen = 0; }
            else h.textLen = qMin(h.textLen, shown - h.textCol);
        }
        hits.append(h);

        if (line + 1 >= lineCount) break;                    // one row per line: jump to the next line
        pos = std::max(e, sci(SCI_POSITIONFROMLINE, line + 1));
    }
    QApplication::restoreOverrideCursor();

    if (!bad) recordSearch(o.text, selectionOnly, hits, truncated);
    ensureResults();
    m_results->setResults(o.text, hits, truncated, bad, selectionOnly ? tr(" (in selection)") : QString());
    showResultsBar(m_cfg.searchHeightPct);   // every search recalculates height for the new result count
}

void MainWindow::applySearchFont()
{
    if (!m_results) return;
    QFont f(m_cfg.searchFontFamily);
    f.setPointSize(m_cfg.searchFontSize);
    m_results->setResultFont(f);
    // A new font size changes the row height: with the panel open, drop any manual drag and size it
    // to its content again (capped at Max Height), or the last rows get cut off. Once now, once after
    // the list has re-laid-out with the new font.
    if (m_results->isVisible()) {
        showResultsBar(m_cfg.searchHeightPct);
        QTimer::singleShot(0, this, [this]{ if (m_results && m_results->isVisible()) showResultsBar(m_cfg.searchHeightPct); });
    }
}

void MainWindow::toggleSearchPanel()
{
    if (!m_ed) return;   // actions no-op until the editor exists, like the rest of the menus
    if (m_searchPanel) { hideResults(); m_ed->setFocus(); }
    else { ensureResults(); showResultsBar(m_cfg.searchHeightPct); }   // empty panel shows "No search results yet."
}

void MainWindow::hideResults()
{
    m_searchPanel = false;
    if (m_results) m_results->hide();
    positionResultsClose(m_split, m_results);
    applyView();   // keep the View menu diamond truthful
}

void MainWindow::ensureResults()
{
    if (m_results) return;
    m_results = new SearchResultsPanel(m_split);
    m_results->hide();
    m_split->addWidget(m_results);
    m_split->setStretchFactor(1, 0);
    m_results->detachCloseButton(m_split->parentWidget());   // overlay on central, cross top level with pill top
    connect(m_split, &QSplitter::splitterMoved, this,
            [this]{ positionResultsClose(m_split, m_results); });
    connect(m_results, &SearchResultsPanel::closeRequested, this, [this]{ hideResults(); if (m_ed) m_ed->setFocus(); });
    connect(m_results, &SearchResultsPanel::resultChosen, this, [this](int line, int col, int n){
        if (!m_ed || line >= sci(SCI_GETLINECOUNT)) return;   // that line no longer exists: do nothing
        const intptr_t ls = sci(SCI_POSITIONFROMLINE, line), le = sci(SCI_GETLINEENDPOSITION, line);
        const intptr_t s = std::min<intptr_t>(ls + col, le);   // clamp: old history entries may point past the edited line
        selectMatch(s, std::min<intptr_t>(s + n, le));
        m_ed->setFocus();
    });
    applySearchFont();
    const QColor panelBackground = m_theme.caretLineBackground();   // as in applyStyles
    m_results->setScrollStyle(scrollbarCss(m_theme, 0, panelBackground), panelBackground, m_theme.mid,
                              m_theme.midlight, m_cfg.vScrollThicknessDivisor,
                              2 * m_cfg.vScrollMinLengthDivisor);   // tiny bar: half the minimum tab length
    m_results->setChromeStyle(m_theme.syntax[Languages::Number], m_theme.syntax[Languages::Link],
                              panelBackground, m_theme.highlight, m_theme.highlightedText);
    installScrollEdgeGrab();   // panel is created lazily, after applyStyles last ran
}

void MainWindow::showResultsBar(int percent)
{
    if (!m_results) return;
    m_searchPanel = true;
    applyView();   // keep the View menu diamond truthful
    m_results->show();
    const int h = m_split->height();
    const int maxBar = h * percent / 100;   // Preferences: Max Height after search (a guideline: the panel snaps to whole rows)
    // Recalculate on every search, even if the panel is already open or was
    // dragged to another height: match the new result count, near maxBar but never cutting a row in half.
    const int bar = qMin(h - m_split->handleWidth(), m_results->contentHeight(maxBar));   // only the splitter itself is a hard limit
    // Pane sizes plus the handle strip between them make up the splitter
    // height: the editor pane gives up the handle width too, otherwise the
    // panel comes up that much short (half the title line with no rows).
    m_split->setSizes({ qMax(0, h - m_split->handleWidth() - bar), bar });
    positionResultsClose(m_split, m_results);
    QTimer::singleShot(0, this, [this]{
        positionResultsClose(m_split, m_results);   // handle geometry settles
        // The panel is laid out now: if a row is still cut at the bottom (the prediction above is only a
        // calculation), nudge the height by the missing / extra pixels, once.
        if (!m_results || !m_results->isVisible()) return;
        const int delta = m_results->wholeRowCorrection();
        if (delta == 0) return;
        const int total = m_split->height() - m_split->handleWidth();
        const int bar = qBound(1, m_results->height() + delta, total);
        m_split->setSizes({ qMax(0, total - bar), bar });
        positionResultsClose(m_split, m_results);
    });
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
    scheduleRecolour(this, m_ed, 40, [this]{ recolourVisible(m_ed, m_lang, m_theme); });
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
        showResultsBar(m_cfg.searchHeightPct);
    } else {
        // Brief orange toast instead of the results bar for a successful replace.
        showToast(count == 1 ? tr("Replaced 1 String") : tr("Replaced %1 Strings").arg(count));
    }
    if (m_ed) m_ed->setFocus();
    scheduleRecolour(this, m_ed, 40, [this]{ recolourVisible(m_ed, m_lang, m_theme); });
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
        connect(act, &QAction::triggered, this, [this, msg]{ sci(msg); scheduleRecolour(this, m_ed, 40, [this]{ recolourVisible(m_ed, m_lang, m_theme); }); });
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
    showResultsBar(m_cfg.searchHeightPct);   // recalculate height for this result count too
}

// View menu: the state lives in bools and is shown by swapping the label text (U+25C7 off / U+25C6 on).
// Nothing here is saved: wrapping and the search panel are off, indentation guides on, at every start.
void MainWindow::applyView()
{
    const auto mark = [](bool on){ return QString(QChar(on ? 0x25C6 : 0x25C7)); };
    if (m_wrapAct)    m_wrapAct->setText(tr("Line Wrapping %1").arg(mark(m_wrap)));
    if (m_guideAct) m_guideAct->setText(tr("Indentation Guides %1").arg(mark(m_guides)));
    if (m_searchPanelAct) m_searchPanelAct->setText(tr("Toggle Search Panel %1").arg(mark(m_searchPanel)));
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
    scheduleRecolour(this, m_ed, 40, [this]{ recolourVisible(m_ed, m_lang, m_theme); });
}

// Edit menu entry point: mode 0 comment, 1 uncomment, 2 toggle (Geany's Ctrl+E).
void MainWindow::editComment(int mode)
{
    if (mode == 2) mode = allSelectedCommented() ? 1 : 0;
    const QString why = commentProblem(mode == 0);
    if (!why.isEmpty()) { showNotice(this, why); return; }
    commentLines(mode == 0);
}

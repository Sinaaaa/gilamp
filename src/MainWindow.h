#pragma once
#include <QElapsedTimer>
#include <functional>
#include <memory>
#include <vector>
#include <QMainWindow>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include "Config.h"
#include "Theme.h"
#include "SearchHistory.h"   // brings in Search.h (SearchHit)
#include <QVector>

class ScintillaEditBase;
class QSplitter;
class QTimer;
class QLabel;
class QWidget;
class QFileSystemWatcher;
class QAction;
class QMenu;
class QContextMenuEvent;
class QShowEvent;
class SearchDialog;
class ReplaceDialog;
struct SearchOptions;
class SearchResultsPanel;
namespace Languages { struct Lang; struct CommentStyle; }
struct LoadJob;   // background file load (MainWindow.cpp)

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString &initialFile = QString());
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void showEvent(QShowEvent *e) override;       // arms the "build the editor once the window is really on screen" step
    void resizeEvent(QResizeEvent *e) override;   // NEW: keep the floating toast positioned on resize

private:
    intptr_t sci(unsigned msg, uintptr_t w = 0, intptr_t l = 0) const;

    void initEditor();
    void startLoad(const QString &path, bool initial);   // read + build the document on a worker thread
    void finishLoad(std::shared_ptr<LoadJob> job);        // GUI thread: swap the finished document in (or discard a stale one)
    void cancelLoad();                                    // supersede every load in flight (open/new while loading)
    void startEditorInit();   // runs once: forces the first paint, then builds the editor
    void applyStyles();
    void applyLexer();
    void warmFonts(intptr_t line, quint64 id);
    void setLanguageFor(const QString &path, qint64 size = 0);
    void updateLineMargin(bool force = false);
    int  foldWidth() const;
    void applyMenuFont();
    void applyTheme();
    void setupMargins();
    int  numberWidthNeeded() const;
    // Async, non-focus-grabbing prompts: callback runs after the user answers.
    // Never exec(), never raise()/activateWindow()/setFocus() on a dialog.
    void promptMaybeSave(std::function<void(bool)> done);
    void saveAsWithCallback(std::function<void(bool)> done);
    void doNewFile();
    void doOpenFile();
    void newFile();
    void openFile();
    bool openPath(const QString &path);       // async: starts a threaded load
    bool openPathSync(const QString &path);   // blocking fallback (no Scintilla loader available)
    void save();
    void saveAs();
    bool saveTo(const QString &path);
    void preferences();
    void showCredits();   // Help > Credits attribution popup
    void updateTitle();
    void showFind();
    void findStep(bool forward);
    void findInDocument();
    void findInSelection();
    void searchToResults(bool selectionOnly);
    void recordSearch(const QString &query, bool inSelection, const QVector<SearchHit> &hits, bool truncated);
    void fillFileHistory(QMenu *m);
    void fillSearchHistory(QMenu *m);
    void showHistoricalSearch(const QString &query, bool inSelection, const QString &file);
    void applyView();
    void applyWrapDefault(const QString &path);
    void openRecent(const QString &path);
    void showEditorMenu(QContextMenuEvent *ev);
    // comment / uncomment (right-click menu + Edit menu)
    void selectedLines(intptr_t &first, intptr_t &last) const;
    bool lineBlank(intptr_t line) const;
    bool textAt(intptr_t pos, const char *s) const;
    intptr_t lastNonWsEnd(intptr_t line) const;
    bool blockLineCommented(intptr_t line, const Languages::CommentStyle &cs) const;
    bool multiLineBlockCommented(intptr_t l1, intptr_t l2, const Languages::CommentStyle &cs, intptr_t *firstLine = nullptr, intptr_t *lastLine = nullptr) const;
    bool allSelectedCommented() const;
    QString commentProblem(bool comment) const;   // "" = possible, otherwise the reason it is not
    void commentLines(bool comment);
    void editComment(int mode);                    // 0 comment, 1 uncomment, 2 toggle: shows the reason when not possible
    void selectMatch(intptr_t start, intptr_t end);
    bool findWith(const SearchOptions &o, bool forward);
    void showReplace();
    void replaceOne();
    void replaceAll(bool selectionOnly);
    void ensureResults();
    void showResultsBar(int percent);   // always resize to contents, capped at percent of window
    void applySearchFont();
    void hideResults();
    void toggleSearchPanel();   // View menu / Ctrl+B: show or hide the search results panel
    void syncHScrollInset();
    void installScrollEdgeGrab(); // expand handle hit-test to full bar width (stylesheet leaves a dead outer column)
    void setScrollCursorOverride(bool on); // arrow override while pointer is geometrically over a scrollbar
    void refreshScrollCursor();            // deferred geometry re-check after resize/activation
    void rubberStart(const QPoint &pos);
    void rubberStop();
    void scrollBoost();   // CPU clock hint while a scroll drag is active
    void rubberApplySelection();        // selection end onto the edge line, under the mouse x
    bool rubberStep(double dt);         // integrate one render interval + scroll + apply; true if it painted
    void rubberCommitFrame(bool full);  // synchronous paint: overlay dirty region, full viewport, or 1x1
    void rubberFracBegin();            // taller viewport for fractional overlay presentation
    void rubberFracEnd(bool settle);   // restore viewport geometry, settle to nearest line
    bool rubberBufferBegin();           // capture viewport into the overlay pixmap
    void rubberBufferEnd();             // hide overlay, reveal Scintilla
    void rubberBufferRenderRect(const QRect &rect); // hidden viewport strip into the pixmap
    void rubberBufferSync(int movedLines, int dir, bool selectionChanged);
    void rubberRenderTick();            // deadline-timer render at the configured frame rate
    void rubberRenderSchedule();        // arm the render deadline timer
    double rubberSpeedAt(double t) const;
    void applySelectionVisual();         // theme selection colours in every focus state
    void styleBanner(QLabel *banner);   // shared look: read-only and root banners
    void setExternallyModified(bool on);
    void watchCurrentPath();
    void onFileChanged(const QString &path);
    void showToast(const QString &text);   // brief orange banner (save / replace count), 500 ms, floating overlay
    void positionToast();                  // NEW: place the floating toast over the top of the editor

    ScintillaEditBase *m_ed = nullptr;
    const Languages::Lang *m_lang = nullptr;
    int     m_lastNeeded = -1;
    static constexpr int kFoldWidth = 16;
    QTimer *m_rbRenderTimer = nullptr; // precise deadline timer for renders
    QElapsedTimer m_rbClock;
    bool   m_rbDown = false;
    bool   m_rbScrolling = false;
    double m_rbAccum = 0;              // fractional lines carried over
    QPoint m_rbMouse;                  // last pointer pos in viewport coords (may be outside vertically)
    bool   m_rbMouseDirty = false;     // pointer x changed since the selection end was applied
    bool   m_rbFastSel = false;        // single stream selection: extend via SETSELECTIONNCARET (see rubberStart)
    intptr_t m_rbLastPos = -1;         // last caret pos applied while rubberbanding
    intptr_t m_rbIdleStyling = 0;      // idle-styling mode paused during the drag, restored on stop
    bool   m_rbFoldHighlightOff = false; // fold-block relation highlight off for the drag, restored on stop
    bool   m_rbCaretLineOff = false;     // caret line highlight off for the drag, restored on stop
    bool   m_rbFrac = false;          // fractional overlay presentation active
    int    m_rbLineH = 0;              // line height in pixels, for the offset
    int    m_rbOffsetPx = 0;           // current overlay shift up, in pixels
    QRect  m_rbVpGeom;                 // normal viewport geometry; fractional viewport is one line taller
    bool   m_rbFrozen = false;    // at the document end: fraction frozen, no oscillation
    int    m_rbFrozenDir = 0;
    double m_rbRenderInterval = 1.0 / 120;   // seconds between renders (configured frame rate)
    double m_rbNextRenderT = 0;              // next render deadline (s, clock-relative)
    double m_rbLastTickT = 0;                // previous render tick (s, clock-relative), for real dt
    int    m_rbNoButtonTicks = 0;            // consecutive ticks reading no left button (debounce)
    QRect  m_rbExposeRect;             // strip exposed by the last overlay move
    QWidget *m_rbOverlay = nullptr;    // pixmap overlay presented instead of Scintilla
    QPixmap m_rbBuffer;                // captured taller viewport, presented as a ring
    bool   m_rbBufferActive = false;   // overlay is up; viewport paints are swallowed
    bool   m_rbBufferRendering = false; // strip render in progress: let that paint through
    bool   m_rbBufferDirtyFull = false; // capture / cycle reset: overlay needs a full repaint
    QRect  m_rbBufferDirtyRect;        // edge band re-rendered into the ring, overlay coords
    int    m_rbBufferMarginW = -1;     // total margin width at capture; change drops to whole-line
    qreal  m_rbBufferDpr = 1.0;        // pixmap device pixel ratio at capture
    int    m_rbBufferOffsetPx = 0;     // overlay shift within the 32-line ring cycle, fraction included
    int    m_rbBufferLineOffsetPx = 0; // whole-line part of the ring shift
    int    m_rbBufferOriginPx = 0;     // pixmap row = (overlay y + origin) % buffer height
    int    m_hInset = 0;
    bool   m_vScrollDragging = false;  // edge-grab: we are driving the vertical bar ourselves
    int    m_vScrollDragOffset = 0;    // mouse y minus handle top at press
    bool   m_hScrollDragging = false;  // same, horizontal bar / bottom edge
    int    m_hScrollDragOffset = 0;    // mouse x minus handle left at press
    bool   m_rScrollDragging = false;  // same, Ctrl+B results list vertical bar
    int    m_rScrollDragOffset = 0;    // mouse y minus handle top at press
    bool   m_scrollCursorOverride = false; // true while our arrow override cursor is on the stack
    QSplitter *m_split = nullptr;
    SearchDialog *m_findDlg = nullptr;
    ReplaceDialog *m_replDlg = nullptr;
    SearchResultsPanel *m_results = nullptr;
    Config  m_cfg;
    Theme   m_theme;
    QString m_path;
    QString m_initialFile;
    QFileSystemWatcher *m_watcher = nullptr;
    class QMessageBox *m_savePrompt = nullptr;
    class FilePicker *m_fileDlg = nullptr;
    bool m_closeConfirmed = false;
    bool m_promptOpen = false;
    std::vector<std::function<void(bool)>> m_pendingPromptCallbacks; // callers queued while a prompt is open: never drop a Quit
    QLabel *m_staleBanner = nullptr;   // persistent "Read Only Mode!"
    QLabel *m_rootBanner = nullptr;    // persistent "Editing as Root!", under the stale banner
    QLabel *m_toast = nullptr;         // brief "File Saved" / "Replaced N strings"
    QTimer *m_toastTimer = nullptr;    // NEW: single-shot 500 ms timer, restarted on every showToast()
    QAction *m_saveAct = nullptr;
    QAction *m_wrapAct = nullptr, *m_guideAct = nullptr, *m_searchPanelAct = nullptr;   // View menu: the text carries the state (◇ off / ◆ on)
    bool    m_wrap = false;          // not saved: off again on every start (except plain .txt files, see applyWrapDefault)
    bool    m_wrapUserSet = false;   // true once the View menu toggled it: then the choice sticks for the session
    bool    m_guides = true;       // not saved: on again on every start
    bool    m_searchPanel = false; // not saved: off again on every start; synced by showResultsBar/hideResults
    QMenu *m_fileHistMenu = nullptr, *m_searchHistMenu = nullptr;
    bool    m_externallyModified = false;
    bool    m_runningAsRoot = false;   // effective UID 0, decided once at startup
    bool    m_initArmed = false, m_initStarted = false;
    std::vector<std::shared_ptr<LoadJob>> m_jobs;   // background loads still running (usually 0 or 1)
    quint64 m_loadSeq = 0;                          // "which load is current": only the job whose id == m_loadSeq may swap in
    bool    m_loading = false;                      // current load not swapped in yet: the shown document is read-only, saves are refused
    bool    m_ignoreNextChange = false;
};

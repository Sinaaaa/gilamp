#pragma once
#include <QElapsedTimer>
#include <QMainWindow>
#include "Config.h"
#include "Theme.h"

class ScintillaEditBase;
class MarginGrip;
class QSplitter;
class QTimer;
class QLabel;
class QFileSystemWatcher;
class QAction;
class SearchDialog;
class ReplaceDialog;
struct SearchOptions;
class SearchResultsPanel;
namespace Languages { struct Lang; }

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString &initialFile = QString());

protected:
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    intptr_t sci(unsigned msg, uintptr_t w = 0, intptr_t l = 0) const;

    void initEditor();          // runs right after the window is first shown
    void applyStyles();         // font, colours, line numbers, language colours
    void applyLexer();          // (re)create the Lexilla lexer for m_lang
    void setLanguageFor(const QString &path, qint64 size = 0);
    void updateLineMargin(bool force = false);
    int  foldWidth() const;
    void applyGutterDefaultWidth();
    void applyMenuFont();
    void applyTheme();
    void setupMargins();        // line numbers (0), fold strip (2)
    void positionGrip();
    int  numberWidthNeeded() const;
    bool maybeSave();
    void newFile();
    void openFile();
    bool openPath(const QString &path);
    bool save();
    bool saveAs();
    bool saveTo(const QString &path);
    void preferences();
    void updateTitle();
    void showFind();                 // Ctrl+F: open the (lazily created) find dialog
    void findStep(bool forward);     // Next / Previous, wraps around
    void findInDocument();           // fill the bottom results bar
    void selectMatch(intptr_t start, intptr_t end);
    bool findWith(const SearchOptions &o, bool forward);
    void showReplace();              // Ctrl+H
    void replaceOne();               // replace current match, then find next
    void replaceAll(bool selectionOnly);
    void ensureResults();
    void showResultsBar(int percent, bool onlyIfHidden);
    void applySearchFont();
    void hideResults();
    void syncHScrollInset();         // bottom scrollbar starts where the gutter ends
    void rubberStop();
    void rubberTick();
    void setExternallyModified(bool on);
    void watchCurrentPath();
    void onFileChanged(const QString &path);

    ScintillaEditBase *m_ed = nullptr;
    const Languages::Lang *m_lang = nullptr;
    int     m_lastNeeded = -1;
    bool    m_gutterHidden = false;   // line numbers + fold strip hidden together
    static constexpr int kFoldWidth = 16;
    int     m_userMarginPx = 0;
    int     m_userFoldPx = 16;
    int     m_preHideFoldPx = 16;
    int     m_pendingEdgeX = -1;
    bool    m_hasPendingEdge = false;
    int     m_lastGutterFontSize = 10;
    bool    m_userMarginSet = false; // true once the user has ever dragged (overrides automatic width)
    bool    m_draggingGrip = false;  // while true, positionGrip() must not move the grip
    int     m_preHideMarginPx = 0;   // width to restore on double-click / drag-out of hidden state
    MarginGrip *m_grip = nullptr;
    // rubberband (drag-select) auto-scroll
    QTimer *m_rbTimer = nullptr;
    QElapsedTimer m_rbClock;
    bool   m_rbDown = false;          // left button pressed in the text area
    bool   m_rbScrolling = false;     // mouse is beyond the top/bottom edge and we are scrolling
    double m_rbAccum = 0, m_rbLastT = 0;
    int    m_hInset = 0;              // current left inset (px) of the horizontal scrollbar
    QSplitter *m_split = nullptr;                 // editor on top, results bar below (hidden until used)
    SearchDialog *m_findDlg = nullptr;
    ReplaceDialog *m_replDlg = nullptr;
    SearchResultsPanel *m_results = nullptr;
    Config  m_cfg;
    Theme   m_theme;
    QString m_path;
    QString m_initialFile;
    QFileSystemWatcher *m_watcher = nullptr;
    QLabel *m_staleBanner = nullptr;
    QAction *m_saveAct = nullptr;
    bool    m_externallyModified = false;
    bool    m_ignoreNextChange = false;   // suppress the notification from our own save
};

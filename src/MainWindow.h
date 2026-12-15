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

    void initEditor();
    void applyStyles();
    void applyLexer();
    void setLanguageFor(const QString &path, qint64 size = 0);
    void updateLineMargin(bool force = false);
    int  foldWidth() const;
    void applyGutterDefaultWidth();
    void applyMenuFont();
    void applyTheme();
    void setupMargins();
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
    void showFind();
    void findStep(bool forward);
    void findInDocument();
    void selectMatch(intptr_t start, intptr_t end);
    bool findWith(const SearchOptions &o, bool forward);
    void showReplace();
    void replaceOne();
    void replaceAll(bool selectionOnly);
    void ensureResults();
    void showResultsBar(int percent, bool onlyIfHidden);
    void applySearchFont();
    void hideResults();
    void syncHScrollInset();
    void rubberStop();
    void rubberTick();
    void setExternallyModified(bool on);
    void watchCurrentPath();
    void onFileChanged(const QString &path);
    void showToast(const QString &text);   // brief orange banner (save / replace count)

    ScintillaEditBase *m_ed = nullptr;
    const Languages::Lang *m_lang = nullptr;
    int     m_lastNeeded = -1;
    bool    m_gutterHidden = false;
    static constexpr int kFoldWidth = 16;
    int     m_userMarginPx = 0;
    int     m_userFoldPx = 16;
    int     m_preHideFoldPx = 16;
    int     m_pendingEdgeX = -1;
    bool    m_hasPendingEdge = false;
    int     m_lastGutterFontSize = 10;
    bool    m_userMarginSet = false;
    bool    m_draggingGrip = false;
    int     m_preHideMarginPx = 0;
    MarginGrip *m_grip = nullptr;
    QTimer *m_rbTimer = nullptr;
    QElapsedTimer m_rbClock;
    bool   m_rbDown = false;
    bool   m_rbScrolling = false;
    double m_rbAccum = 0, m_rbLastT = 0;
    int    m_hInset = 0;
    QSplitter *m_split = nullptr;
    SearchDialog *m_findDlg = nullptr;
    ReplaceDialog *m_replDlg = nullptr;
    SearchResultsPanel *m_results = nullptr;
    Config  m_cfg;
    Theme   m_theme;
    QString m_path;
    QString m_initialFile;
    QFileSystemWatcher *m_watcher = nullptr;
    QLabel *m_staleBanner = nullptr;   // persistent "Read Only Mode!"
    QLabel *m_toast = nullptr;         // brief "File Saved" / "Replaced N strings"
    QAction *m_saveAct = nullptr;
    bool    m_externallyModified = false;
    bool    m_ignoreNextChange = false;
};

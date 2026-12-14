#pragma once
#include <QMainWindow>
#include "Config.h"

class ScintillaEditBase;
class MarginGrip;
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

    ScintillaEditBase *m_ed = nullptr;
    const Languages::Lang *m_lang = nullptr;
    int     m_lastNeeded = -1;
    bool    m_gutterHidden = false;   // line numbers + fold strip hidden together
    static constexpr int kFoldWidth = 16;   // fold-strip width at the baseline gutter font size 10
    int foldWidth() const;   // baseline fold width, scaled by gutter font size: 16 * size / 10
    int     m_userMarginPx = 0;   // line-number margin width chosen by dragging, session-only (never saved)
    int     m_userFoldPx = 16;    // fold-strip width chosen by dragging; < baseline = cropped into, like butter
    int     m_preHideFoldPx = 16;  // fold width to restore on double-click / drag-out of hidden state
    int     m_pendingEdgeX = -1;  // total gutter edge stored during a drag, applied only on release (-1 = none)
    bool    m_hasPendingEdge = false;
    int     m_lastGutterFontSize = 10;  // to scale dragged widths proportionally when the gutter font size changes
    bool    m_userMarginSet = false; // true once the user has ever dragged (overrides automatic width)
    bool    m_draggingGrip = false;  // while true, positionGrip() must not move the grip
    int     m_preHideMarginPx = 0;   // width to restore on double-click / drag-out of hidden state
    MarginGrip *m_grip = nullptr;
    Config  m_cfg;
    QString m_path;
    QString m_initialFile;
};

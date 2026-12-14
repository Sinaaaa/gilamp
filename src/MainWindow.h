#pragma once
#include <QMainWindow>
#include "Config.h"

class ScintillaEditBase;
namespace Languages { struct Lang; }

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString &initialFile = QString());

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    intptr_t sci(unsigned msg, uintptr_t w = 0, intptr_t l = 0) const;

    void initEditor();          // runs right after the window is first shown
    void applyStyles();         // font, colours, line numbers, language colours
    void applyLexer();          // (re)create the Lexilla lexer for m_lang
    void setLanguageFor(const QString &path, qint64 size = 0);
    void updateLineMargin(bool force = false);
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
    int     m_marginDigits = 0;
    Config  m_cfg;
    QString m_path;
    QString m_initialFile;
};

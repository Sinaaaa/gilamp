#pragma once
#include <QMainWindow>
#include "Config.h"

class ScintillaEditBase;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString &initialFile = QString());

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    intptr_t sci(unsigned msg, uintptr_t w = 0, intptr_t l = 0) const;

    void initEditor();          // runs right after the window is first shown
    void applyFont();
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
    Config  m_cfg;
    QString m_path;
    QString m_initialFile;
};

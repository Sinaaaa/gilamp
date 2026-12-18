#pragma once
#include <QAbstractButton>
#include <QCheckBox>
#include <QColor>
#include <QDialog>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QVector>
#include "ScrollStyle.h"

struct SearchOptions {
    QString text;
    bool regex = false, matchCase = false, wholeWord = false, wordStart = false, escapes = false;
};

struct SearchHit { int line = 0; int col = 0; int len = 0; QString text; };   // line 0-based, col/len in bytes

// Compact, non-modal find dialog. Enter in any field == "In Document" (the default button).
// In Document closes the dialog; Next / Previous keep it open; Close just hides it.
class SearchDialog : public QDialog {
    Q_OBJECT
public:
    explicit SearchDialog(QWidget *parent) : QDialog(parent)
    {
        setWindowTitle(tr("Find"));
        m_edit = new QLineEdit(this);
        m_edit->setClearButtonEnabled(true);
        m_regex   = new QCheckBox(tr("Use regular expressions"), this);
        m_escapes = new QCheckBox(tr("Use escape sequences"), this);
        m_start   = new QCheckBox(tr("Match from start of word"), this);
        m_case    = new QCheckBox(tr("Case sensitive"), this);
        m_whole   = new QCheckBox(tr("Match only a whole word"), this);
        connect(m_regex, &QCheckBox::toggled, this, [this](bool on){ m_escapes->setEnabled(!on); });

        auto *close = new QPushButton(tr("Close"), this);
        auto *prev  = new QPushButton(tr("Previous"), this);
        auto *next  = new QPushButton(tr("Next"), this);
        auto *sel   = new QPushButton(tr("In Selection"), this);
        auto *all   = new QPushButton(tr("In Document"), this);
        for (auto *b : { close, prev, next, sel }) b->setAutoDefault(false);
        all->setDefault(true);                       // Enter -> In Document
        connect(close, &QPushButton::clicked, this, &QDialog::hide);
        connect(prev,  &QPushButton::clicked, this, [this]{ if (!m_edit->text().isEmpty()) emit findPrevious(); });
        connect(next,  &QPushButton::clicked, this, [this]{ if (!m_edit->text().isEmpty()) emit findNext(); });
        // Unlike In Document, the dialog is NOT hidden here: MainWindow hides it once it knows there is a
        // selection (with nothing selected it beeps and the dialog stays open).
        connect(sel,   &QPushButton::clicked, this, [this]{ if (!m_edit->text().isEmpty()) emit findInSelection(); });
        connect(all,   &QPushButton::clicked, this, [this]{
            if (m_edit->text().isEmpty()) return;
            hide();
            emit findInDocument();
        });

        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(4);
        buttons->addStretch();
        for (auto *b : { close, prev, next, sel, all }) buttons->addWidget(b);

        auto *grid = new QGridLayout;
        grid->setHorizontalSpacing(16); grid->setVerticalSpacing(2);
        grid->addWidget(m_regex, 0, 0);   grid->addWidget(m_case,  0, 1);
        grid->addWidget(m_escapes, 1, 0); grid->addWidget(m_whole, 1, 1);
        grid->addWidget(m_start, 2, 0);

        auto *row = new QHBoxLayout;
        row->addWidget(new QLabel(tr("Search for:"), this));
        row->addWidget(m_edit, 1);

        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(8, 8, 8, 8); lay->setSpacing(6);
        lay->addLayout(row); lay->addLayout(grid); lay->addLayout(buttons);
        setSizeGripEnabled(false);
        setMinimumWidth(420);
    }
    SearchOptions options() const
    {
        SearchOptions o;
        o.text = m_edit->text(); o.regex = m_regex->isChecked(); o.matchCase = m_case->isChecked();
        o.wholeWord = m_whole->isChecked(); o.wordStart = m_start->isChecked();
        o.escapes = m_escapes->isChecked() && !o.regex;
        return o;
    }
    void focusSearch(const QString &seed)
    {
        if (!seed.isEmpty()) m_edit->setText(seed);
        m_edit->selectAll();
        m_edit->setFocus();
    }
signals:
    void findNext();
    void findPrevious();
    void findInSelection();
    void findInDocument();
private:
    QLineEdit *m_edit;
    QCheckBox *m_regex, *m_escapes, *m_start, *m_case, *m_whole;
};

// Close cross for the results bar, drawn as two strokes, not a font glyph: the multiplication
// sign's ink is about half its point size (barely visible at search font 9), hinting rounds it
// off centre at small sizes, and it clips unevenly once it outgrows the button. Strokes are
// centred geometrically. Fixed size, no scaling: 11 px diameter, the size the old
// search-font-minus-one formula produced at 15, which looked right.
// Hover/press background is the menu-title highlight, colours from setChromeStyle().
class PanelCloseButton : public QAbstractButton {
public:
    explicit PanelCloseButton(QWidget *parent) : QAbstractButton(parent) { setMouseTracking(true); }
    void setColors(const QColor &fg, const QColor &highlight, const QColor &highlightedText)
    {
        m_fg = fg; m_highlight = highlight; m_highlightedText = highlightedText;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool hot = underMouse() || isDown();
        if (hot) p.fillRect(rect(), m_highlight);
        const qreal r = 5.5;   // 11 px diameter, always
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(hot ? m_highlightedText : m_fg, 1.87, Qt::SolidLine, Qt::RoundCap));
        const QPointF c(width() / 2.0, height() / 2.0);
        p.drawLine(c + QPointF(-r, -r), c + QPointF(r, r));
        p.drawLine(c + QPointF(-r, r), c + QPointF(r, -r));
    }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }

private:
    QColor m_fg = Qt::white, m_highlight = Qt::gray, m_highlightedText = Qt::white;
};

// Bottom results bar: only ever created after the first "In Document" search.
// One row per matching line, "line: text"; a tiny cross in the top-right corner closes it.
class SearchResultsPanel : public QWidget {
    Q_OBJECT
public:
    explicit SearchResultsPanel(QWidget *parent) : QWidget(parent)
    {
        m_title = new QLabel(this);
        m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // long titles never widen the window
        m_close = new PanelCloseButton(this);
        m_close->setFixedSize(16, 16);
        m_close->setToolTip(tr("Close search results"));
        m_list = new QListWidget(this);
        m_list->setFrameShape(QFrame::NoFrame);
        m_list->setUniformItemSizes(true);
        m_list->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        m_list->setTextElideMode(Qt::ElideNone);

        auto *head = new QHBoxLayout;
        head->setContentsMargins(6, 1, 0, 1); head->setSpacing(4);   // close cross hugs the right edge
        head->addWidget(m_title, 1); head->addWidget(m_close, 0, Qt::AlignTop);
        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0); lay->setSpacing(0);
        lay->setSizeConstraint(QLayout::SetNoConstraint);     // layout must not impose a minimum height
        lay->addLayout(head); lay->addWidget(m_list, 1);

        connect(m_close, &QAbstractButton::clicked, this, &SearchResultsPanel::closeRequested);
        const auto fire = [this](QListWidgetItem *it){
            if (it) emit resultChosen(it->data(Qt::UserRole).toInt(), it->data(Qt::UserRole + 1).toInt(),
                                      it->data(Qt::UserRole + 2).toInt());
        };
        connect(m_list, &QListWidget::itemClicked, this, fire);
        connect(m_list, &QListWidget::itemActivated, this, fire);
    }
    // No minimum height: the splitter handle can squeeze the bar down to a sliver.
    QSize minimumSizeHint() const override { return QSize(0, 0); }
    QScrollBar *verticalScrollBar() const { return m_list->verticalScrollBar(); }
    // Vertical bar: editor style, theme colours, vertical thickness/min-length divisors from
    // Preferences. Horizontal bar keeps the slim CSS.
    void setScrollStyle(const QString &css, const QColor &track, const QColor &handle,
                        const QColor &hot, int vThicknessDivisor, int vMinLengthDivisor)
    {
        m_list->horizontalScrollBar()->setStyleSheet(css);
        applyVerticalScrollStyle(this, m_list->verticalScrollBar(), track, handle, hot,
                                 vThicknessDivisor, vMinLengthDivisor);
    }
    // Close cross hover, same effect as the menu titles: highlight background, highlighted
    // text, square corners. Transparent and window-text coloured normally.
    void setChromeStyle(const QColor &fg, const QColor &highlight, const QColor &highlightedText)
    {
        m_close->setColors(fg, highlight, highlightedText);
    }
    void setResultFont(const QFont &f) { m_title->setFont(f); m_list->setFont(f); }
    void setResults(const QString &query, const QVector<SearchHit> &hits, bool truncated, bool badRegex,
                    const QString &note = QString())   // note: e.g. " (in selection)" appended to the title
    {
        m_list->setUpdatesEnabled(false);
        m_list->clear();
        if (badRegex)         m_title->setText(tr("Invalid regular expression"));
        else if (hits.isEmpty()) m_title->setText(tr("\"%1\": no matches").arg(query) + note);
        else m_title->setText(tr("\"%1\": %2 lines%3").arg(query).arg(hits.size())
                                  .arg(truncated ? tr(" (list truncated)") : QString()) + note);
        const int width = hits.isEmpty() ? 1 : QString::number(hits.last().line + 1).size();
        for (const SearchHit &h : hits) {
            auto *it = new QListWidgetItem(QString::number(h.line + 1).rightJustified(width) + QStringLiteral(": ") + h.text);
            it->setData(Qt::UserRole, h.line); it->setData(Qt::UserRole + 1, h.col); it->setData(Qt::UserRole + 2, h.len);
            m_list->addItem(it);
        }
        m_list->setUpdatesEnabled(true);
    }
    void setMessage(const QString &title, const QString &line)   // used by replace: no hit list, just a summary
    {
        m_list->clear();
        m_title->setText(title);
        m_list->addItem(line);
        m_list->item(0)->setFlags(Qt::ItemIsEnabled);              // not clickable
    }
signals:
    void resultChosen(int line, int col, int len);
    void closeRequested();
private:
    QLabel *m_title; PanelCloseButton *m_close; QListWidget *m_list;
};

// Compact find & replace dialog (Ctrl+H).
// Enter with both fields filled == replace in whole document; Enter in the search box with an
// empty replace field just moves to the replace field. No default button on purpose: QLineEdit
// would otherwise fire both returnPressed and the default button.
class ReplaceDialog : public QDialog {
    Q_OBJECT
public:
    explicit ReplaceDialog(QWidget *parent) : QDialog(parent)
    {
        setWindowTitle(tr("Replace"));
        m_find = new QLineEdit(this); m_find->setClearButtonEnabled(true);
        m_repl = new QLineEdit(this); m_repl->setClearButtonEnabled(true);
        m_regex   = new QCheckBox(tr("Use regular expressions"), this);
        m_case    = new QCheckBox(tr("Case sensitive"), this);
        m_escapes = new QCheckBox(tr("Use escape sequences"), this);
        connect(m_regex, &QCheckBox::toggled, this, [this](bool on){ m_escapes->setEnabled(!on); });

        auto *close = new QPushButton(tr("Close"), this);
        auto *find  = new QPushButton(tr("Find"), this);
        auto *repl  = new QPushButton(tr("Replace"), this);
        auto *sel   = new QPushButton(tr("In Selection"), this);
        auto *all   = new QPushButton(tr("In Document"), this);
        for (auto *b : { close, find, repl, sel, all }) b->setAutoDefault(false);
        connect(close, &QPushButton::clicked, this, &QDialog::hide);
        connect(find, &QPushButton::clicked, this, [this]{ if (!m_find->text().isEmpty()) emit findNext(); });
        connect(repl, &QPushButton::clicked, this, [this]{ if (!m_find->text().isEmpty()) emit replaceOne(); });
        connect(sel,  &QPushButton::clicked, this, [this]{ if (!m_find->text().isEmpty()) emit replaceInSelection(); });
        connect(all,  &QPushButton::clicked, this, [this]{ if (!m_find->text().isEmpty()) emit replaceInDocument(); });
        connect(m_find, &QLineEdit::returnPressed, this, [this]{ enterPressed(true); });
        connect(m_repl, &QLineEdit::returnPressed, this, [this]{ enterPressed(false); });

        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(4);
        buttons->addStretch();
        for (auto *b : { close, find, repl, sel, all }) buttons->addWidget(b);

        auto *grid = new QGridLayout;
        grid->setHorizontalSpacing(16); grid->setVerticalSpacing(2);
        grid->addWidget(m_regex, 0, 0);   grid->addWidget(m_case, 0, 1);
        grid->addWidget(m_escapes, 1, 0);

        auto *fields = new QGridLayout;
        fields->setHorizontalSpacing(6); fields->setVerticalSpacing(4);
        fields->addWidget(new QLabel(tr("Search for:"), this), 0, 0);   fields->addWidget(m_find, 0, 1);
        fields->addWidget(new QLabel(tr("Replace with:"), this), 1, 0); fields->addWidget(m_repl, 1, 1);
        fields->setColumnStretch(1, 1);

        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(8, 8, 8, 8); lay->setSpacing(6);
        lay->addLayout(fields); lay->addLayout(grid); lay->addLayout(buttons);
        setSizeGripEnabled(false);
        setMinimumWidth(500);
    }
    SearchOptions options() const
    {
        SearchOptions o;
        o.text = m_find->text(); o.regex = m_regex->isChecked(); o.matchCase = m_case->isChecked();
        o.escapes = m_escapes->isChecked() && !o.regex;
        return o;
    }
    QString replacement() const { return m_repl->text(); }
    void focusSearch(const QString &seed)
    {
        if (!seed.isEmpty()) m_find->setText(seed);
        m_find->selectAll();
        m_find->setFocus();
    }
signals:
    void findNext();
    void replaceOne();
    void replaceInSelection();
    void replaceInDocument();
private:
    void enterPressed(bool fromFind)
    {
        if (!m_find->text().isEmpty() && !m_repl->text().isEmpty()) emit replaceInDocument();
        else if (fromFind && !m_find->text().isEmpty()) m_repl->setFocus();
    }
    QLineEdit *m_find, *m_repl;
    QCheckBox *m_regex, *m_case, *m_escapes;
};

#pragma once
#include <QCheckBox>
#include <QDialog>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVector>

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
        auto *all   = new QPushButton(tr("In Document"), this);
        for (auto *b : { close, prev, next }) b->setAutoDefault(false);
        all->setDefault(true);                       // Enter -> In Document
        connect(close, &QPushButton::clicked, this, &QDialog::hide);
        connect(prev,  &QPushButton::clicked, this, [this]{ if (!m_edit->text().isEmpty()) emit findPrevious(); });
        connect(next,  &QPushButton::clicked, this, [this]{ if (!m_edit->text().isEmpty()) emit findNext(); });
        connect(all,   &QPushButton::clicked, this, [this]{
            if (m_edit->text().isEmpty()) return;
            hide();
            emit findInDocument();
        });

        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(4);
        buttons->addStretch();
        for (auto *b : { close, prev, next, all }) buttons->addWidget(b);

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
    void findInDocument();
private:
    QLineEdit *m_edit;
    QCheckBox *m_regex, *m_escapes, *m_start, *m_case, *m_whole;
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
        m_close = new QToolButton(this);
        m_close->setText(QStringLiteral("\u00d7"));
        m_close->setAutoRaise(true);
        m_close->setFixedSize(16, 16);
        m_close->setToolTip(tr("Close search results"));
        m_list = new QListWidget(this);
        m_list->setFrameShape(QFrame::NoFrame);
        m_list->setUniformItemSizes(true);
        m_list->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        m_list->setTextElideMode(Qt::ElideNone);

        auto *head = new QHBoxLayout;
        head->setContentsMargins(6, 1, 2, 1); head->setSpacing(4);
        head->addWidget(m_title, 1); head->addWidget(m_close, 0, Qt::AlignTop);
        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0); lay->setSpacing(0);
        lay->addLayout(head); lay->addWidget(m_list, 1);

        connect(m_close, &QToolButton::clicked, this, &SearchResultsPanel::closeRequested);
        const auto fire = [this](QListWidgetItem *it){
            if (it) emit resultChosen(it->data(Qt::UserRole).toInt(), it->data(Qt::UserRole + 1).toInt(),
                                      it->data(Qt::UserRole + 2).toInt());
        };
        connect(m_list, &QListWidget::itemClicked, this, fire);
        connect(m_list, &QListWidget::itemActivated, this, fire);
    }
    void setResultFont(const QFont &f) { m_title->setFont(f); m_list->setFont(f); }
    void setResults(const QString &query, const QVector<SearchHit> &hits, bool truncated, bool badRegex)
    {
        m_list->setUpdatesEnabled(false);
        m_list->clear();
        if (badRegex)         m_title->setText(tr("Invalid regular expression"));
        else if (hits.isEmpty()) m_title->setText(tr("\"%1\": no matches").arg(query));
        else m_title->setText(tr("\"%1\": %2 lines%3").arg(query).arg(hits.size())
                                  .arg(truncated ? tr(" (list truncated)") : QString()));
        const int width = hits.isEmpty() ? 1 : QString::number(hits.last().line + 1).size();
        for (const SearchHit &h : hits) {
            auto *it = new QListWidgetItem(QString::number(h.line + 1).rightJustified(width) + QStringLiteral(": ") + h.text);
            it->setData(Qt::UserRole, h.line); it->setData(Qt::UserRole + 1, h.col); it->setData(Qt::UserRole + 2, h.len);
            m_list->addItem(it);
        }
        m_list->setUpdatesEnabled(true);
    }
signals:
    void resultChosen(int line, int col, int len);
    void closeRequested();
private:
    QLabel *m_title; QToolButton *m_close; QListWidget *m_list;
};

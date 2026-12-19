#pragma once
#include <QAbstractButton>
#include <QCheckBox>
#include <QColor>
#include <QDialog>
#include <QFont>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <QVector>
#include "ScrollStyle.h"

struct SearchOptions {
    QString text;
    bool regex = false, matchCase = false, wholeWord = false, wordStart = false, escapes = false;
};

// line 0-based, col/len in bytes in the original line; textCol/textLen are the
// match range in characters within the trimmed display text (-1/0: not visible).
struct SearchHit { int line = 0; int col = 0; int len = 0; QString text; int textCol = -1; int textLen = 0; };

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
// centred geometrically. The button overlays the splitter strip (see detachCloseButton),
// top on the strip top, width matching the painted thickness of the results vertical
// scroll handle so its hover column lines up over that handle, height thickness + 2 so
// the hover background has 2 px above and below the cross. The cross
// scales to the width, cap top landing on the pill top, strip top + 2.
// Unhovered cross is the theme accent (its usual orange, see MainWindow);
// hover/press background is the menu-title highlight, colours from setChromeStyle().
class PanelCloseButton : public QAbstractButton {
public:
    explicit PanelCloseButton(QWidget *parent) : QAbstractButton(parent) { setMouseTracking(true); }
    void setColors(const QColor &accent, const QColor &highlight, const QColor &highlightedText)
    {
        m_accent = accent; m_highlight = highlight; m_highlightedText = highlightedText;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool hot = underMouse() || isDown();
        if (hot) p.fillRect(rect(), m_highlight);
        const qreal extent = qMax(3.0, width() - 2.0);   // cap to cap, 1 px side margins
        const qreal stroke = qMax(1.5, extent * 0.20);   // thicker strokes; r below keeps the same outer extent
        const qreal r = (extent - stroke) / 2.0;
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(hot ? m_highlightedText : m_accent, stroke, Qt::SolidLine, Qt::RoundCap));
        const QPointF c(width() / 2.0, 2.0 + extent / 2.0);   // cap top = button top + 2 = pill top
        p.drawLine(c + QPointF(-r, -r), c + QPointF(r, r));
        p.drawLine(c + QPointF(-r, r), c + QPointF(r, -r));
    }
    void enterEvent(QEnterEvent *) override { update(); }
    void leaveEvent(QEvent *) override { update(); }

private:
    QColor m_accent = Qt::white, m_highlight = Qt::gray, m_highlightedText = Qt::white;
};

// Result rows: default painting for background/selection/focus, then the row
// text drawn in segments so the matched substring (item data UserRole+3/+4:
// start/length in the displayed text) takes the theme's standout blue. On a
// selected row the match keeps the highlighted-text colour, blue on the
// highlight background would be unreadable. The placeholder row (marked
// UserRole+5) takes the theme accent instead of the normal text colour.
class SearchResultDelegate : public QStyledItemDelegate {
public:
    explicit SearchResultDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}
    void setMatchColor(const QColor &c) { m_match = c; }
    void setAccentColor(const QColor &c) { m_accent = c; }
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem o(option);
        initStyleOption(&o, index);
        const QString text = o.text;
        const int start = index.data(Qt::UserRole + 3).toInt();
        const int len = index.data(Qt::UserRole + 4).toInt();
        const bool selected = o.state.testFlag(QStyle::State_Selected);
        const bool placeholder = index.data(Qt::UserRole + 5).toBool();
        const QColor base = placeholder && !selected
            ? m_accent
            : o.palette.color(selected ? QPalette::HighlightedText : QPalette::Text);
        // Background/selection/focus only: keep the text for layout and the
        // focus rect, but paint it transparent; segments are drawn below.
        o.palette.setColor(QPalette::Text, Qt::transparent);
        o.palette.setColor(QPalette::HighlightedText, Qt::transparent);
        const QWidget *w = o.widget;
        QStyle *style = w ? w->style() : nullptr;
        if (style) style->drawControl(QStyle::CE_ItemViewItem, &o, p, w);
        const QRect textRect = style ? style->subElementRect(QStyle::SE_ItemViewItemText, &o, w) : o.rect;
        p->save();
        p->setClipRect(option.rect);
        p->setFont(o.font);
        const QFontMetrics fm(o.font);
        const int baseline = textRect.y() + (textRect.height() + fm.ascent() - fm.descent()) / 2;
        const auto draw = [&](const QString &s, int x, const QColor &c) {
            if (!s.isEmpty()) { p->setPen(c); p->drawText(x, baseline, s); }
            return x + fm.horizontalAdvance(s);
        };
        if (start < 0 || len <= 0 || start >= text.size()) {
            draw(text, textRect.x(), base);
        } else {
            const int n = qMin(len, int(text.size()) - start);
            int x = draw(text.left(start), textRect.x(), base);
            x = draw(text.mid(start, n), x, selected ? base : m_match);
            draw(text.mid(start + n), x, base);
        }
        p->restore();
    }
private:
    QColor m_match = Qt::white;   // fallback only; set from the theme before the panel shows
    QColor m_accent = Qt::white;  // ditto: placeholder row colour
};

// Bottom results bar: only ever created after the first "In Document" search.
// One row per matching line, "line: text"; a tiny cross in the top-right corner closes it.
class SearchResultsPanel : public QWidget {
    Q_OBJECT
public:
    explicit SearchResultsPanel(QWidget *parent) : QWidget(parent)
    {
        setAutoFillBackground(true);   // Window role set in setChromeStyle()
        m_title = new QLabel(this);
        m_title->setAutoFillBackground(true);
        m_title->setTextFormat(Qt::RichText);   // query coloured in renderTitle(), rest plain
        m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // long titles never widen the window
        m_close = new PanelCloseButton(this);
        m_close->setFixedSize(8, 10);   // exact size set in setScrollStyle, no tooltip
        m_list = new QListWidget(this);
        m_list->setFrameShape(QFrame::NoFrame);
        m_list->setUniformItemSizes(true);
        m_list->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        m_list->setTextElideMode(Qt::ElideNone);
        m_delegate = new SearchResultDelegate(m_list);
        m_list->setItemDelegate(m_delegate);
        m_list->setAutoFillBackground(true);
        m_list->viewport()->setAutoFillBackground(true);

        m_head = new QHBoxLayout;
        m_head->setContentsMargins(6, 1, 0, 1); m_head->setSpacing(4);
        m_head->addWidget(m_title, 1); m_head->addWidget(m_close, 0, Qt::AlignTop);
        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0); lay->setSpacing(0);
        lay->setSizeConstraint(QLayout::SetNoConstraint);     // layout must not impose a minimum height
        lay->addLayout(m_head); lay->addWidget(m_list, 1);

        auto *empty = new QListWidgetItem(tr(" No search results yet."), m_list);
        empty->setFlags(Qt::ItemIsEnabled);   // placeholder until the first search, not clickable
        empty->setData(Qt::UserRole + 5, true);   // delegate paints it in the theme accent
        connect(m_close, &QAbstractButton::clicked, this, &SearchResultsPanel::closeRequested);
        const auto fire = [this](QListWidgetItem *it){
            if (it && it->data(Qt::UserRole).isValid())   // placeholder/message rows carry no hit
                emit resultChosen(it->data(Qt::UserRole).toInt(), it->data(Qt::UserRole + 1).toInt(),
                                  it->data(Qt::UserRole + 2).toInt());
        };
        connect(m_list, &QListWidget::itemClicked, this, fire);
        connect(m_list, &QListWidget::itemActivated, this, fire);
    }
    // No minimum height: the splitter handle can squeeze the bar down to a sliver.
    QSize minimumSizeHint() const override { return QSize(0, 0); }
    QScrollBar *verticalScrollBar() const { return m_list->verticalScrollBar(); }
    // Panel height for the current result count. `cap` (Preferences: Max Height after search) is a
    // GUIDELINE, not a limit to the pixel: when every row fits under it, the height fits the title plus
    // every row exactly (no rows after a no-matches search, so just the title line). When the rows do not
    // all fit, the height snaps to the WHOLE number of rows nearest to the cap (at least one), so no row is
    // ever cut in half at the bottom; it can end up up to half a row over the cap.
    // The horizontal bar is 6 px in scrollbarCss(): reserve it when rows overflow sideways, otherwise it
    // would sit over the last row. Measure the new rows directly: the bar range can still describe the
    // previous search. sizeHintForColumn() walks every row, so lists beyond kSidewaysCheckRows are assumed
    // to overflow sideways (a 6 px gap at worst, never a clipped row).
    int contentHeight(int cap) const
    {
        constexpr int kSidewaysCheckRows = 2000;
        int rowH = m_list->count() ? m_list->sizeHintForRow(0) : 0;
        if (rowH <= 0) rowH = m_list->fontMetrics().height() + 2;
        // No title before the first search: count no title line, otherwise
        // the placeholder panel gets a blank line above its one row.
        const int titleH = (m_titleHasQuery || !m_plainTitle.isEmpty())
            ? qMax(m_title->sizeHint().height(), m_title->fontMetrics().height()) : 0;
        const int base = titleH + m_head->contentsMargins().top() + m_head->contentsMargins().bottom()
                       + 2 * m_list->frameWidth();           // everything except the rows
        const int rows = m_list->count();
        if (rows == 0) return base;
        // Widest row vs. the list width. Once the rows overflow the cap, a vertical bar takes its width off
        // the viewport, so a row that only just fits the full width still needs the horizontal bar then.
        const auto wider = [&](int availW) {
            return rows > kSidewaysCheckRows || m_list->sizeHintForColumn(0) > availW;
        };
        const int listW = m_list->width() - 2 * m_list->frameWidth();
        const bool sidewaysFull = wider(listW);
        const int allFull = base + rows * rowH + (sidewaysFull ? 6 : 0);
        if (allFull <= cap) return allFull;                   // everything fits under the guideline
        QScrollBar *vb = m_list->verticalScrollBar();
        const int vbW = vb->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, vb);
        const int extra = (sidewaysFull || wider(listW - vbW)) ? 6 : 0;
        const int n = qMax(1, qRound(double(cap - base - extra) / rowH));   // nearest whole row count
        return n >= rows ? base + rows * rowH + extra : base + n * rowH + extra;
    }
    // Safety net after the panel has been laid out at its new height: measure what is really on screen
    // (row stride, viewport height) and return the pixels to add (+) or remove (-) so that no row is cut
    // at the bottom, whatever made the prediction in contentHeight() a little off (font metrics, scroll
    // bar sizes, styles). 0 when the rows already fit exactly or all of them are visible.
    int wholeRowCorrection() const
    {
        if (layout()) layout()->activate();
        const int rows = m_list->count();
        if (rows == 0 || !m_list->isVisible()) return 0;
        QAbstractItemModel *m = m_list->model();
        const QRect r0 = m_list->visualRect(m->index(0, 0));
        const int stride = rows > 1 ? m_list->visualRect(m->index(1, 0)).y() - r0.y() : r0.height();
        const int vp = m_list->viewport()->height();
        if (stride <= 0 || rows * stride <= vp) return 0;      // everything is visible
        const int rem = vp % stride;
        if (rem == 0) return 0;
        return rem < stride / 2 + 1 ? -rem : stride - rem;    // cut row: drop the sliver or show the whole row
    }
    // Vertical bar: editor style, theme colours, vertical thickness/min-length divisors from
    // Preferences. Horizontal bar keeps the slim CSS.
    void setScrollStyle(const QString &css, const QColor &track, const QColor &handle,
                        const QColor &hot, int vThicknessDivisor, int vMinLengthDivisor)
    {
        m_list->horizontalScrollBar()->setStyleSheet(css);
        applyVerticalScrollStyle(this, m_list->verticalScrollBar(), track, handle, hot,
                                 vThicknessDivisor, vMinLengthDivisor);
        // Close button width = painted vertical handle thickness, same formula as the style,
        // so its hover column lines up over the handle below. Height +2: equal hover margins.
        const QScreen *s = screen() ? screen() : QGuiApplication::primaryScreen();
        const int thick = s ? qMax(2, qRound(qreal(s->geometry().width())
                                             / qBound(60, vThicknessDivisor, 1080))) : 8;
        m_close->setFixedSize(thick, thick + 2);
        if (QWidget *par = m_close->parentWidget(); par && m_close->isVisible())
            m_close->move(par->width() - thick, m_close->y());
    }
    // Close cross: transparent with accent-coloured strokes normally; hover, same
    // effect as the menu titles: highlight background, highlighted text, square corners.
    // The accent also colours the query in the title and the placeholder
    // row; match is the theme blue for the matched substring in each row.
    // Background is the editor caret-line colour and covers the entire
    // panel: header, title, rows and empty list area (the scrollbar tracks
    // take it through setScrollStyle()). Re-render on a theme change.
    void setChromeStyle(const QColor &accent, const QColor &match, const QColor &background,
                        const QColor &highlight, const QColor &highlightedText)
    {
        m_accent = accent;
        m_delegate->setAccentColor(accent);
        m_delegate->setMatchColor(match);
        m_close->setColors(accent, highlight, highlightedText);
        // Background roles only: every other role keeps resolving from the
        // application palette, so text colours follow the next theme.
        const auto backgroundPalette = [&background] {
            QPalette pal;
            pal.setColor(QPalette::Window, background);
            pal.setColor(QPalette::Base, background);
            pal.setColor(QPalette::AlternateBase, background);
            return pal;
        };
        setPalette(backgroundPalette());
        m_title->setPalette(backgroundPalette());
        m_list->setPalette(backgroundPalette());
        m_list->viewport()->setPalette(backgroundPalette());
        renderTitle();
        update();
        m_list->viewport()->update();
    }
    // Take the close button out of the header and reparent it as an overlay (the splitter's
    // parent, never the splitter itself: a QSplitter adopts child widgets as panes),
    // so its top can sit on the splitter strip top, cross top level with the pill top.
    // MainWindow positions and shows/hides it from there.
    QWidget *detachCloseButton(QWidget *parent)
    {
        m_head->removeWidget(m_close);
        m_close->setParent(parent);
        m_close->hide();
        return m_close;
    }
    void setResultFont(const QFont &f) { m_title->setFont(f); m_list->setFont(f); }
    void setResults(const QString &query, const QVector<SearchHit> &hits, bool truncated, bool badRegex,
                    const QString &note = QString())   // note: e.g. " (in selection)" appended to the title
    {
        m_list->setUpdatesEnabled(false);
        m_list->clear();
        // No rows: hide the list entirely. Left visible, its minimum height
        // makes the layout squeeze the title line to about half at the
        // title-only panel height, cropping its bottom.
        m_list->setVisible(!hits.isEmpty());
        if (badRegex) {
            m_titleHasQuery = false;
            m_plainTitle = tr("Invalid regular expression");
        } else {
            // No matches: title line only, no placeholder row under it. The
            // title stays as it is until the next search replaces it.
            m_titleHasQuery = true;
            m_titleQuery = query;
            m_titleTail = hits.isEmpty() ? tr(": no matches") + note
                                         : tr(": %1 lines%2").arg(hits.size())
                                               .arg(truncated ? tr(" (list truncated)") : QString()) + note;
        }
        renderTitle();
        const int width = hits.isEmpty() ? 1 : QString::number(hits.last().line + 1).size();
        for (const SearchHit &h : hits) {
            const QString prefix = QString::number(h.line + 1).rightJustified(width) + QStringLiteral(": ");
            auto *it = new QListWidgetItem(prefix + h.text);
            it->setData(Qt::UserRole, h.line); it->setData(Qt::UserRole + 1, h.col); it->setData(Qt::UserRole + 2, h.len);
            it->setData(Qt::UserRole + 3, h.textCol >= 0 ? int(prefix.size()) + h.textCol : -1);
            it->setData(Qt::UserRole + 4, h.textCol >= 0 ? h.textLen : 0);
            m_list->addItem(it);
        }
        m_list->setUpdatesEnabled(true);
    }
    void setMessage(const QString &title, const QString &line)   // used by replace: no hit list, just a summary
    {
        m_list->clear();
        m_list->show();   // may have been hidden by a no-matches search
        m_titleHasQuery = false;
        m_plainTitle = title;
        renderTitle();
        m_list->addItem(line);
        m_list->item(0)->setFlags(Qt::ItemIsEnabled);              // not clickable
    }
private:
    // Title is rich text only so the query can take the accent colour; the
    // query and tail are escaped, so a query containing < or & shows literally.
    void renderTitle()
    {
        // Hidden while there is no title, so the layout reserves no blank
        // line above the "No search results yet." placeholder row.
        m_title->setVisible(m_titleHasQuery || !m_plainTitle.isEmpty());
        if (!m_titleHasQuery) {
            m_title->setText(m_plainTitle.toHtmlEscaped());
            return;
        }
        m_title->setText(QStringLiteral("\"<span style=\"color:") + m_accent.name()
                         + QStringLiteral("\">") + m_titleQuery.toHtmlEscaped()
                         + QStringLiteral("</span>\"") + m_titleTail.toHtmlEscaped());
    }
signals:
    void resultChosen(int line, int col, int len);
    void closeRequested();
private:
    QLabel *m_title; PanelCloseButton *m_close; QListWidget *m_list; QHBoxLayout *m_head;
    SearchResultDelegate *m_delegate;
    QColor m_accent = Qt::white;   // fallback only; set from the theme before the panel shows
    QString m_plainTitle, m_titleQuery, m_titleTail;
    bool m_titleHasQuery = false;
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

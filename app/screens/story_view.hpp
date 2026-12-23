// The story, as the Play screen shows it (app/DESIGN.md, section 8): one long page of plain text.
// It is given the entries of the story and knows nothing of the session they come from.
#pragma once
#include <QList>
#include <QSet>
#include <QTextBrowser>
#include <functional>
#include <utility>

#include "core/table.hpp"

class QTextCursor;

namespace app {

class StoryView : public QTextBrowser {
    Q_OBJECT
public:
    explicit StoryView(QWidget* parent = nullptr);

    // Draws `story`, whose entries before `from` are as they were when it was last drawn. A view
    // that stood at its end stands there again; one that was scrolled up stays where it is.
    void show_story(const QList<Entry>& story, qsizetype from = 0);

    // Small, so that a layout gives the view the room that is left and does not make room for it.
    QSize sizeHint() const override;

    // Nothing in the story is ever loaded, whatever its text looks like.
    QVariant loadResource(int type, const QUrl& name) override;

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    // A dice line: the number of its entry, and its number among the actions of that entry. (Its
    // number among the items would change when the whole narration takes the place of the pieces.)
    using DiceLine = std::pair<qsizetype, qsizetype>;

    void open_or_close(const QUrl& link);
    void draw(qsizetype from);
    void write_entry(QTextCursor& cursor, qsizetype number);
    void in_place(const std::function<void()>& change);
    void to_end();

    QList<Entry> story_;
    QList<int> begins_;      // where in the document each entry that was drawn begins
    QSet<DiceLine> open_;    // the dice lines whose arguments and result are shown
    bool follows_ = true;    // the view stands at its end, and is to stay there
    bool drawing_ = false;   // what the scroll bar does now is not the user's doing
};

}  // namespace app

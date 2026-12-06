#ifndef MILESTONER_UI_ROW_BUTTON_H
#define MILESTONER_UI_ROW_BUTTON_H

#include <QToolButton>

#include <functional>

class QAbstractItemView;

namespace milestoner::ui {

// The "×" of a row: one button laid over the viewport of a view. It shows itself on
// the row under the mouse, otherwise on the view's current row, and hides when the
// row filter does not allow that row.
class RowButton : public QToolButton
{
    Q_OBJECT

public:
    // A "×" laid over the viewport of `view`, in `column`, at its left or right edge.
    RowButton(QAbstractItemView *view, int column, Qt::AlignmentFlag edge, const QString &toolTip);

    void setRowFilter(std::function<bool(int row)> filter);   // rows that may show it; default: all
    int row() const;                                          // -1 while hidden

signals:
    void rowClicked(int row);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void place();

    QAbstractItemView *m_view;
    int m_column;
    Qt::AlignmentFlag m_edge;
    std::function<bool(int row)> m_filter;
    int m_hoveredRow = -1;   // the row under the mouse; -1: none
    int m_row = -1;
};

} // namespace milestoner::ui

#endif // MILESTONER_UI_ROW_BUTTON_H

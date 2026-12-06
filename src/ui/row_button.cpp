#include "ui/row_button.h"

#include <QAbstractItemView>
#include <QEvent>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTableView>

#include <utility>

namespace milestoner::ui {

RowButton::RowButton(QAbstractItemView *view, int column, Qt::AlignmentFlag edge,
                     const QString &toolTip)
    : QToolButton(view->viewport())
    , m_view(view)
    , m_column(column)
    , m_edge(edge)
{
    setText(QStringLiteral("×"));
    setToolTip(toolTip);
    setFocusPolicy(Qt::NoFocus);
    setAutoRaise(true);
    hide();

    view->viewport()->setMouseTracking(true);
    view->viewport()->installEventFilter(this);

    const QAbstractItemModel *model = view->model();
    connect(model, &QAbstractItemModel::rowsInserted, this, &RowButton::place);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &RowButton::place);
    connect(model, &QAbstractItemModel::rowsMoved, this, &RowButton::place);
    connect(model, &QAbstractItemModel::modelReset, this, &RowButton::place);
    connect(model, &QAbstractItemModel::dataChanged, this, &RowButton::place);
    connect(view->selectionModel(), &QItemSelectionModel::currentRowChanged,
            this, &RowButton::place);
    connect(view->verticalScrollBar(), &QScrollBar::valueChanged, this, &RowButton::place);
    // In a table the cell moves when a column changes its width.
    if (const QTableView *table = qobject_cast<const QTableView *>(view)) {
        connect(table->horizontalHeader(), &QHeaderView::sectionResized, this, &RowButton::place);
    }

    connect(this, &QToolButton::clicked, this, [this]() { emit rowClicked(m_row); });
}

void RowButton::setRowFilter(std::function<bool(int row)> filter)
{
    m_filter = std::move(filter);
    place();
}

int RowButton::row() const
{
    return m_row;
}

bool RowButton::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view->viewport()) {
        switch (event->type()) {
        case QEvent::MouseMove:
            m_hoveredRow =
                m_view->indexAt(static_cast<QMouseEvent *>(event)->position().toPoint()).row();
            place();
            break;
        case QEvent::Leave:
            // Moving onto the button itself keeps it where it is.
            if (!underMouse()) {
                m_hoveredRow = -1;
                place();
            }
            break;
        case QEvent::Resize:
            place();
            break;
        default:
            break;
        }
    }
    return false;   // the event is never consumed
}

// Puts the button on the row under the mouse, otherwise on the current row; hides it
// when there is no such row or the filter does not allow it.
void RowButton::place()
{
    const QAbstractItemModel *model = m_view->model();
    const bool hovered = m_hoveredRow >= 0 && m_hoveredRow < model->rowCount();
    const int row = hovered ? m_hoveredRow : m_view->currentIndex().row();
    if (row < 0 || row >= model->rowCount() || (m_filter && !m_filter(row))) {
        m_row = -1;
        hide();
        return;
    }

    const QRect cell = m_view->visualRect(model->index(row, m_column));
    const QSize hint = sizeHint();
    const QSize size(hint.width(), qMin(hint.height(), cell.height()));
    const int x = m_edge == Qt::AlignLeft ? cell.left() : cell.right() - size.width() + 1;
    const int y = cell.top() + (cell.height() - size.height()) / 2;
    setGeometry(QRect(QPoint(x, y), size));
    m_row = row;
    show();
    raise();
}

} // namespace milestoner::ui

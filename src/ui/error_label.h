#ifndef MILESTONER_UI_ERROR_LABEL_H
#define MILESTONER_UI_ERROR_LABEL_H

#include <QLabel>

namespace milestoner::ui {

// The place of a window where a refusal is shown. The text disappears at the next
// mouse button press on any widget of the same window.
class ErrorLabel : public QLabel
{
public:
    explicit ErrorLabel(QWidget *parent);

    void showError(const QString &text);    // an empty text removes it

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
};

} // namespace milestoner::ui

#endif // MILESTONER_UI_ERROR_LABEL_H

#include "buttondelegate.h"
#include <QApplication>
#include <QMouseEvent>

ButtonDelegate::ButtonDelegate(QObject *parent)
    : QStyledItemDelegate(parent) {}

void ButtonDelegate::paint(QPainter *painter,
                           const QStyleOptionViewItem &option,
                           const QModelIndex &index) const
{
    Q_UNUSED(index);
    QStyleOptionButton button;
    button.rect = option.rect.adjusted(4, 4, -4, -4);
    button.text = "安装";
    button.state = QStyle::State_Enabled;
    if (option.state & QStyle::State_MouseOver)
        button.state |= QStyle::State_MouseOver;
    QApplication::style()->drawControl(QStyle::CE_PushButton, &button, painter);
}

bool ButtonDelegate::editorEvent(QEvent *event,
                                 QAbstractItemModel *model,
                                 const QStyleOptionViewItem &option,
                                 const QModelIndex &index)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
        if (option.rect.adjusted(4, 4, -4, -4).contains(mouseEvent->pos())) {
            emit buttonClicked(index.row());
            return true;
        }
    }
    return QStyledItemDelegate::editorEvent(event, model, option, index);
}

QSize ButtonDelegate::sizeHint(const QStyleOptionViewItem &option,
                               const QModelIndex &index) const
{
    Q_UNUSED(index);
    return QSize(80, 30);
}

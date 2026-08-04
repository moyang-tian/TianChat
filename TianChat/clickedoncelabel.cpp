#include "clickedoncelabel.h"

// QLabel 负责显示文本，本类只把左键释放转换为一次 clicked(QString) 通知。
ClickedOnceLabel::ClickedOnceLabel(QWidget *parent):QLabel(parent)
{
    setCursor(Qt::PointingHandCursor);
}


void ClickedOnceLabel::mouseReleaseEvent(QMouseEvent *event)
{
    // 左键释放直接发送当前文字；非左键事件沿用 QLabel 的默认处理。
    if (event->button() == Qt::LeftButton) {
        emit clicked(this->text());
        return;
    }
    // 调用基类的mousePressEvent以保证正常的事件处理
    QLabel::mousePressEvent(event);
}


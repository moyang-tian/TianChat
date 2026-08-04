#include "ClickableLabel.h"
#include <QMouseEvent>
#include <QPainter>
// QLabel 负责原始图片显示，本类补充手形光标、鼠标跟踪和点击/覆盖层状态。
ClickableLabel::ClickableLabel(QWidget* parent)
    : QLabel(parent)
    , m_showOverlay(false)
    , m_hovered(false)
{
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
}

void ClickableLabel::mousePressEvent(QMouseEvent* event)
{
    // 只把左键转换为 clicked()；其他鼠标按钮仍交给 QLabel 的默认处理。
    if (event->button() == Qt::LeftButton) {
        emit clicked();
    }
    QLabel::mousePressEvent(event);
}

void ClickableLabel::enterEvent(QEnterEvent* event)
{
    // 悬停状态只影响覆盖层透明度，不改变 QLabel 保存的图片。
    m_hovered = true;
    update();
    QLabel::enterEvent(event);
}

void ClickableLabel::leaveEvent(QEvent* event)
{
    // 离开后恢复普通遮罩透明度，并请求一次重绘。
    m_hovered = false;
    update();
    QLabel::leaveEvent(event);
}

void ClickableLabel::paintEvent(QPaintEvent* event)
{
    // 先调用 QLabel 绘制原图，再在同一画布上绘制可选的遮罩和居中图标。
    QLabel::paintEvent(event);

    if (m_showOverlay && !m_overlayIcon.isNull()) {
        QPainter painter(this);

        // 绘制半透明遮罩
        if (m_hovered) {
            painter.fillRect(rect(), QColor(0, 0, 0, 100));
        }
        else {
            painter.fillRect(rect(), QColor(0, 0, 0, 60));
        }

        // 绘制图标
        int iconSize = qMin(width(), height()) / 3; // 图标大小为图片的1/3
        QRect iconRect(
            (width() - iconSize) / 2,
            (height() - iconSize) / 2,
            iconSize,
            iconSize
        );

        m_overlayIcon.paint(&painter, iconRect);
    }
}

void ClickableLabel::setIconOverlay(const QIcon& icon)
{
    // 仅替换覆盖图标；是否绘制由 m_showOverlay 控制。
    m_overlayIcon = icon;
    update();
}

void ClickableLabel::showIconOverlay(bool show)
{
    // 修改覆盖层开关后立即刷新，避免调用者还要手动触发 update()。
    m_showOverlay = show;
    update();
}

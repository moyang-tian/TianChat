#pragma once
#include <QLabel>
#include <QWidget>
#include <QIcon>

/**
 * @brief 支持点击和中心覆盖图标的图片标签。
 *
 * ClickableLabel 继承 QLabel，保留 QLabel 原有的图片显示能力，同时把左键
 * 按下转换为 clicked() 信号。设置覆盖图标后，paintEvent() 会在原图片上方
 * 绘制半透明遮罩和居中图标；鼠标悬停时遮罩更深，用于提示该标签可操作。
 */
class ClickableLabel :public QLabel
{
    Q_OBJECT
public:
    /**
     * @brief 创建可点击标签。
     * @param parent Qt 父控件指针，可为 nullptr。
     * @return 无返回值。构造后使用手形光标并启用鼠标跟踪。
     */
    explicit ClickableLabel(QWidget* parent = nullptr);

    /**
     * @brief 设置图片上方显示的覆盖图标。
     * @param icon 要绘制的图标。
     * @return 无返回值。设置后请求重绘。
     */
    void setIconOverlay(const QIcon& icon);

    /**
     * @brief 控制是否显示覆盖图标和半透明遮罩。
     * @param show true 显示，false 隐藏。
     * @return 无返回值。设置后请求重绘。
     */
    void showIconOverlay(bool show);
protected:
    /**
     * @brief 处理鼠标按下事件。
     * @param event Qt 鼠标事件。
     * @return 无返回值。左键按下发出 clicked()，随后继续调用 QLabel 实现。
     */
    void mousePressEvent(QMouseEvent* event) override;

    /**
     * @brief 标记鼠标进入标签并刷新覆盖层。
     * @param event Qt 进入事件。
     * @return 无返回值。
     */
    void enterEvent(QEnterEvent* event) override;

    /**
     * @brief 标记鼠标离开标签并刷新覆盖层。
     * @param event Qt 离开事件。
     * @return 无返回值。
     */
    void leaveEvent(QEvent* event) override;

    /**
     * @brief 先绘制 QLabel 原图，再绘制覆盖遮罩和图标。
     * @param event Qt 绘制事件。
     * @return 无返回值。
     */
    void paintEvent(QPaintEvent* event) override;

signals:
    /**
     * @brief 左键按下后的点击通知。
     * @return 无返回值；由 Qt 信号连接的槽函数响应。
     */
    void clicked();

private:
    QIcon m_overlayIcon;
    bool m_showOverlay;
    bool m_hovered;
};


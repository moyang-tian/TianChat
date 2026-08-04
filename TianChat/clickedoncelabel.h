#ifndef CLICKEDONCELABEL_H
#define CLICKEDONCELABEL_H
#include <QLabel>
#include <QMouseEvent>

/**
 * @brief 只关心左键释放事件的可点击标签。
 *
 * ClickedOnceLabel 继承 QLabel，不维护选中状态；左键释放时直接把标签文字
 * 通过 clicked(QString) 信号发送给外部，适合“点击一次执行动作”的提示文本。
 */
class ClickedOnceLabel:public QLabel
{
    Q_OBJECT
public:
    /**
     * @brief 创建一次性点击标签。
     * @param parent Qt 父控件指针，可为 nullptr。
     * @return 无返回值。构造后使用手形光标。
     */
    ClickedOnceLabel(QWidget *parent=nullptr);

    /**
     * @brief 处理鼠标释放事件。
     * @param ev Qt 鼠标事件。
     * @return 无返回值。左键释放发出标签文字，其他按钮交给 QLabel。
     */
    virtual void mouseReleaseEvent(QMouseEvent *ev) override;

signals:
    /**
     * @brief 左键释放后的点击通知。
     * @param text 当前标签文字。
     * @return 无返回值；由连接的槽函数处理。
     */
    void clicked(QString );
};

#endif // CLICKEDONCELABEL_H

#ifndef CLICKEDLABEL_H
#define CLICKEDLABEL_H
#include <QLabel>
#include "global.h"

/** @brief 带 Normal/Selected 状态并通过 Qt 样式表切换外观的可点击标签。 */
class ClickedLabel:public QLabel
{
    Q_OBJECT
public:
    /**
     * @brief 创建状态型可点击标签。
     * @param parent Qt 父控件指针。
     * @return 无返回值。构造后使用手形光标，初始状态为 Normal。
     */
    ClickedLabel(QWidget* parent);

    /**
     * @brief 处理鼠标按下并切换 Normal/Selected 状态。
     * @param ev Qt 鼠标事件。
     * @return 无返回值。左键会更新按下样式，其他按钮交给 QLabel。
     */
    virtual void mousePressEvent(QMouseEvent *ev) override;

    /**
     * @brief 处理鼠标释放并发出点击信号。
     * @param ev Qt 鼠标事件。
     * @return 无返回值。左键释放会应用悬停样式并发出 clicked 信号。
     */
    virtual void mouseReleaseEvent(QMouseEvent *ev) override;

    /**
     * @brief 根据当前选中状态应用悬停样式。
     * @param event Qt 进入事件。
     * @return 无返回值。
     */
    virtual void enterEvent(QEnterEvent* event) override;

    /**
     * @brief 根据当前选中状态恢复普通样式。
     * @param event Qt 离开事件。
     * @return 无返回值。
     */
    virtual void leaveEvent(QEvent* event) override;

    /**
     * @brief 配置 Normal 和 Selected 状态下的三套样式名称。
     * @param normal 普通状态样式名。
     * @param hover 普通状态悬停样式名。
     * @param press 普通状态按下样式名。
     * @param select 选中状态样式名。
     * @param select_hover 选中状态悬停样式名。
     * @param select_press 选中状态按下样式名。
     * @return 无返回值。设置后立即应用 normal 样式。
     */
    void SetState(QString normal="", QString hover="", QString press="",
                  QString select="", QString select_hover="", QString select_press="");

    /**
     * @brief 查询当前标签状态。
     * @return 当前 ClickLbState 值。
     */
    ClickLbState GetCurState();

    /**
     * @brief 设置当前标签状态并同步样式。
     * @param state 目标状态，只支持 Normal 或 Selected。
     * @return 当前实现固定返回 true，表示状态设置流程已完成。
     */
    bool SetCurState(ClickLbState state);

    /**
     * @brief 将标签恢复为 Normal 状态。
     * @return 无返回值。应用 _normal 样式并重新处理控件样式。
     */
    void ResetNormalState();
protected:

private:
    QString _normal;
    QString _normal_hover;
    QString _normal_press;

    QString _selected;
    QString _selected_hover;
    QString _selected_press;

    ClickLbState _curstate;
signals:
    /**
     * @brief 左键释放后的点击通知。
     * @param text 标签当前显示的文字。
     * @param state 点击后标签的状态。
     * @return 无返回值；由连接的槽函数处理。
     */
    void clicked(QString, ClickLbState);

};

#endif // CLICKEDLABEL_H

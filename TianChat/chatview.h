#ifndef CHATVIEW_H
#define CHATVIEW_H
#include <QScrollArea>
#include <QVBoxLayout>
#include <QTimer>

/**
 * @brief 聊天消息列表容器。
 *
 * ChatView 继承 QWidget，内部组合 QScrollArea 和垂直布局，用来按顺序承载
 * 多个聊天气泡控件。它隐藏默认滚动条，只在鼠标进入滚动区域且内容确实
 * 超出可视范围时显示滚动条，并在新消息追加后自动滚动到列表底部。
 */
class ChatView : public QWidget
{
    Q_OBJECT
public:
    /**
     * @brief 创建聊天消息列表容器。
     * @param parent Qt 父控件指针，可为 nullptr。
     * @return 无返回值。构造后内部滚动区域和消息布局已经初始化。
     */
    ChatView(QWidget *parent = Q_NULLPTR);

    /**
     * @brief 将一个消息控件追加到列表末尾。
     * @param item 待加入的消息气泡或其他 QWidget。
     * @return 无返回值。追加后设置自动滚到底部的标记。
     */
    void appendChatItem(QWidget *item);

    /**
     * @brief 预留的头部插入接口。
     * @param item 待加入的消息控件。
     * @return 无返回值。当前实现为空，不会改变列表。
     */
    void prependChatItem(QWidget *item);

    /**
     * @brief 预留的中间插入接口。
     * @param before 要插入到其前面的控件。
     * @param item 待插入的消息控件。
     * @return 无返回值。当前实现为空，不会改变列表。
     */
    void insertChatItem(QWidget *before, QWidget *item);

    /**
     * @brief 删除当前列表中的所有消息控件。
     * @return 无返回值。保留布局末尾用于撑开空间的占位控件。
     */
    void removeAllItem();
protected:
    /**
     * @brief 处理滚动区域的进入和离开事件。
     * @param o 产生事件的对象。
     * @param e Qt 事件对象。
     * @return 返回 QWidget::eventFilter() 的处理结果。
     */
    bool eventFilter(QObject *o, QEvent *e) override;
    /**
     * @brief 绘制控件自身的 Qt 样式背景。
     * @param event Qt 绘制事件；当前实现只使用控件自身状态绘制。
     * @return 无返回值。
     */
    void paintEvent(QPaintEvent *event) override;
private slots:
    /**
     * @brief 响应滚动条范围变化，并在新增消息后滚到底部。
     * @param min 滚动条最小值，由 Qt rangeChanged 信号提供。
     * @param max 滚动条最大值，由 Qt rangeChanged 信号提供。
     * @return 无返回值。当前实现只使用滚动条当前 maximum 值。
     */
    void onVScrollBarMoved(int min, int max);

private:
    /**
     * @brief 初始化滚动条样式的预留函数。
     * @return 无返回值。当前样式代码保留为注释，函数本身不改变样式。
     */
    void initStyleSheet();
private:
    //QWidget *m_pCenterWidget;
    // 消息列表使用的垂直布局指针；当前实现主要通过滚动区域内部布局访问它。
    QVBoxLayout *m_pVl;
    // 承载消息内容并提供滚动能力的区域。
    QScrollArea *m_pScrollArea;
    // 追加消息后暂时置 true，用于等待滚动条 rangeChanged 信号并自动定位到底部。
    bool isAppended;

};

#endif // CHATVIEW_H

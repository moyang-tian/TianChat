#ifndef GROUPTIPITEM_H
#define GROUPTIPITEM_H

#include <QWidget>
#include "listitembase.h"

namespace Ui {
class GroupTipItem;
}

/**
 * @brief 联系人/列表中的分组提示项。
 *
 * GroupTipItem 继承 ListItemBase，使用 .ui 文件中的 QLabel 显示一段分组提示
 * 文本。它不是聊天消息气泡，而是列表布局中的说明行，并通过 ListItemType
 * 标记为 GROUP_TIP_ITEM。
 */
class GroupTipItem : public ListItemBase
{
    Q_OBJECT

public:
    /**
     * @brief 创建分组提示项并加载 Qt Designer 界面。
     * @param parent Qt 父控件指针，可为 nullptr。
     * @return 无返回值。构造后设置列表项类型为 GROUP_TIP_ITEM。
     */
    explicit GroupTipItem(QWidget *parent = nullptr);

    /**
     * @brief 销毁分组提示项并释放生成的 UI 对象。
     * @return 无返回值。
     */
    ~GroupTipItem();

    /**
     * @brief 提供该列表项的布局建议尺寸。
     * @return 固定返回 250x25 的 QSize。
     */
    QSize sizeHint() const override;

    /**
     * @brief 设置分组提示文字。
     * @param str 要显示在内部 QLabel 中的文本。
     * @return 无返回值。调用后 QLabel 显示新文本。
     */
    void SetGroupTip(QString str);
private:
    QString _tip;
    Ui::GroupTipItem *ui;
};

#endif // GROUPTIPITEM_H

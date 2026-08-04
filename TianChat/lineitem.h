#ifndef LINEITEM_H
#define LINEITEM_H

#include <QWidget>
#include "listitembase.h"

namespace Ui {
class LineItem;
}

/**
 * @brief 列表中的分隔线项。
 *
 * LineItem 继承 ListItemBase，通过 lineitem.ui 提供一条视觉分隔线。它不保存
 * 业务数据，只在列表布局中占据固定高度，并标记为 LINE_ITEM 类型。
 */
class LineItem : public ListItemBase
{
    Q_OBJECT

public:
    /**
     * @brief 创建分隔线项并加载 Designer 界面。
     * @param parent Qt 父控件指针，可为 nullptr。
     * @return 无返回值。构造后设置列表项类型为 LINE_ITEM。
     */
    explicit LineItem(QWidget *parent = nullptr);

    /**
     * @brief 销毁分隔线项并释放生成的 UI 对象。
     * @return 无返回值。
     */
    ~LineItem();

    /**
     * @brief 提供分隔线项的布局建议尺寸。
     * @return 固定返回 250x5 的 QSize。
     */
    QSize sizeHint() const override;
private:
    Ui::LineItem *ui;
};

#endif // LINEITEM_H

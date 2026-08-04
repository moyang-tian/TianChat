#ifndef INVALIDITEM_H
#define INVALIDITEM_H
#include <QWidget>
#include "listitembase.h"

/**
 * @brief 列表中的无效/空白占位项。
 *
 * InvalidItem 继承 ListItemBase，不承载实际内容，只通过较小的 sizeHint
 * 为列表提供间隔或无效项占位，并把类型标记为 INVALID_ITEM。
 */
class InvalidItem : public ListItemBase
{
    Q_OBJECT
public:
    /**
     * @brief 创建无效占位项。
     * @param parent Qt 父控件指针，可为 nullptr。
     * @return 无返回值。构造后设置列表项类型为 INVALID_ITEM。
     */
    explicit InvalidItem(QWidget *parent = nullptr);

    /**
     * @brief 提供占位项的布局建议尺寸。
     * @return 固定返回 250x10 的 QSize。
     */
    QSize sizeHint() const override {
        return QSize(250,10); // 返回自定义的尺寸
    }
signals:

public slots:
};

#endif // INVALIDITEM_H

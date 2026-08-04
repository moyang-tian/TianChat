#include "invaliditem.h"

// 该项没有额外 UI，只初始化基类并登记 INVALID_ITEM 类型。
InvalidItem::InvalidItem(QWidget *parent) : ListItemBase(parent)
{
    SetItemType(ListItemType::INVALID_ITEM);
}

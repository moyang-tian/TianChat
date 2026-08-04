#include "lineitem.h"
#include "ui_lineitem.h"

// 创建分隔线 UI，并把列表项类型登记为 LINE_ITEM。
LineItem::LineItem(QWidget *parent) :
    ListItemBase(parent),
    ui(new Ui::LineItem)
{
    ui->setupUi(this);
    SetItemType(ListItemType::LINE_ITEM);
}

LineItem::~LineItem()
{
    // 释放由构造函数创建的 Designer UI 对象。
    delete ui;
}

QSize LineItem::sizeHint() const
{
   // 分隔线保持很小的固定高度，避免影响相邻列表项的布局。
   return QSize(250,5); // 返回自定义的尺寸
}

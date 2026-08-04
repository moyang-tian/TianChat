#include "grouptipitem.h"
#include "ui_grouptipitem.h"

// 创建基类列表项和 Designer 生成的 UI，并标记该项的具体类型。
GroupTipItem::GroupTipItem(QWidget *parent) :ListItemBase (parent),_tip(""),
    ui(new Ui::GroupTipItem)
{
    ui->setupUi(this);
    SetItemType(ListItemType::GROUP_TIP_ITEM);
}

GroupTipItem::~GroupTipItem()
{
    // ui 由构造函数创建，析构时释放以避免 Designer 界面对象泄漏。
    delete ui;
}


QSize GroupTipItem::sizeHint() const
{
    // 分组提示需要固定的窄行高度，供外层列表布局计算排列尺寸。
    return QSize(250, 25); // 返回自定义的尺寸
}

void GroupTipItem::SetGroupTip(QString str)
{
    // 只更新界面标签；_tip 成员当前不参与显示逻辑。
    ui->label->setText(str);
}



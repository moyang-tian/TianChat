#include "clickedlabel.h"
#include <QMouseEvent>
// QLabel 负责文字/图片显示，本类额外维护选中状态并通过动态属性驱动样式表。
ClickedLabel::ClickedLabel(QWidget* parent):QLabel (parent),_curstate(ClickLbState::Normal)
{
    setCursor(Qt::PointingHandCursor);
}


// 处理鼠标点击事件
void ClickedLabel::mousePressEvent(QMouseEvent* event)  {
    // 左键按下先在 Normal 与 Selected 间切换，并立即应用对应的 press 样式；
    // 释放事件再负责发出 clicked 信号。
    if (event->button() == Qt::LeftButton) {
        if(_curstate == ClickLbState::Normal){
            // qDebug()<<"PressEvent , change to selected press: "<< _selected_press;
            _curstate = ClickLbState::Selected;
            setProperty("state",_selected_press);
            repolish(this);
            update();

        }else{
              // qDebug()<<"PressEvent , change to normal press: "<< _normal_press;
            _curstate = ClickLbState::Normal;
            setProperty("state",_normal_press);
            repolish(this);
            update();
        }
        return;
    }
    // 调用基类的mousePressEvent以保证正常的事件处理
    QLabel::mousePressEvent(event);
}

void ClickedLabel::mouseReleaseEvent(QMouseEvent *event)
{
    // 左键释放时根据当前状态切换到 hover 样式，再把文字和状态通知给调用者。
    if (event->button() == Qt::LeftButton) {
        if(_curstate == ClickLbState::Normal){
             // qDebug()<<"ReleaseEvent , change to normal hover: "<< _normal_hover;
            setProperty("state",_normal_hover);
            repolish(this);
            update();

        }else{
             //  qDebug()<<"ReleaseEvent , change to select hover: "<< _selected_hover;
            setProperty("state",_selected_hover);
            repolish(this);
            update();
        }
        emit clicked(this->text(), _curstate);
        return;
    }
    // 调用基类的mousePressEvent以保证正常的事件处理
    QLabel::mousePressEvent(event);
}

// 处理鼠标悬停进入事件
void ClickedLabel::enterEvent(QEnterEvent* event) {
    // 鼠标进入时按当前状态选择普通悬停或选中悬停样式。
    // 在这里处理鼠标悬停进入的逻辑
    if(_curstate == ClickLbState::Normal){
        // qDebug()<<"enter , change to normal hover: "<< _normal_hover;
        setProperty("state",_normal_hover);
        repolish(this);
        update();

    }else{
        // qDebug()<<"enter , change to selected hover: "<< _selected_hover;
        setProperty("state",_selected_hover);
        repolish(this);
        update();
    }

    QLabel::enterEvent(event);
}

// 处理鼠标悬停离开事件
void ClickedLabel::leaveEvent(QEvent* event){
    // 鼠标离开时按当前状态恢复普通或选中样式。
    // 在这里处理鼠标悬停离开的逻辑
    if(_curstate == ClickLbState::Normal){
        // qDebug()<<"leave , change to normal : "<< _normal;
        setProperty("state",_normal);
        repolish(this);
        update();

    }else{
        // qDebug()<<"leave , change to normal hover: "<< _selected;
        setProperty("state",_selected);
        repolish(this);
        update();
    }
    QLabel::leaveEvent(event);
}

void ClickedLabel::SetState(QString normal, QString hover, QString press,
                            QString select, QString select_hover, QString select_press)
{
    // 六个字符串分别对应两种状态下的 normal/hover/press 样式属性值。
    _normal = normal;
    _normal_hover = hover;
    _normal_press = press;

    _selected = select;
    _selected_hover = select_hover;
    _selected_press = select_press;

    setProperty("state",normal);
    repolish(this);
}

ClickLbState ClickedLabel::GetCurState(){
    // 只读取当前状态，不改变控件样式或状态机。
    return _curstate;
}

bool ClickedLabel::SetCurState(ClickLbState state)
{
    // 外部主动切换状态时同步更新动态属性；这里保持原有固定 true 返回行为。
    _curstate = state;
    if (_curstate == ClickLbState::Normal) {
		setProperty("state", _normal);
		repolish(this);
    }
    else if (_curstate == ClickLbState::Selected) {
		setProperty("state", _selected);
		repolish(this);
    }

    return true;
}

void ClickedLabel::ResetNormalState()
{
    // 清除选中状态并恢复普通样式，供列表切换或重置时调用。
    _curstate = ClickLbState::Normal;
    setProperty("state", _normal);
    repolish(this);
}



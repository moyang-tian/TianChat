#include "filebubble.h"

#include <QLabel>
#include <QTimer>

#define PIC_MAX_WIDTH 160
#define PIC_MAX_HEIGHT 90

// 初始化图片、状态图标、进度条和点击信号；图片显示尺寸限制为 160x90。
FileBubble::FileBubble(const QPixmap &picture, ChatRole role, int total, QWidget *parent)
    :BubbleFrame(role, parent), m_state(TransferState::None), m_total_size(total)
{
    // 加载图标（使用Qt内置图标或自定义图标）
    m_pauseIcon = style()->standardIcon(QStyle::SP_MediaPause);
    m_playIcon = style()->standardIcon(QStyle::SP_MediaPlay);
    m_downloadIcon = style()->standardIcon(QStyle::SP_ArrowDown);

    // 创建容器
    QWidget* container = new QWidget();
    m_vLayout = new QVBoxLayout(container);
    m_vLayout->setContentsMargins(0, 0, 0, 0);
    m_vLayout->setSpacing(5);


    // 创建可点击的图片标签
    m_picLabel = new ClickableLabel();
    m_picLabel->setScaledContents(true);
    QPixmap pix = picture.scaled(QSize(PIC_MAX_WIDTH, PIC_MAX_HEIGHT),
                                 Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_pixmapSize = pix.size();
    m_picLabel->setPixmap(pix);
    m_picLabel->setFixedSize(pix.size());

    connect(m_picLabel, &ClickableLabel::clicked,
            this, &FileBubble::onFileClicked);

    // 创建进度条
    m_progressBar = new QProgressBar();
    m_progressBar->setFixedWidth(pix.width());
    m_progressBar->setFixedHeight(10);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setTextVisible(true);
    setState(TransferState::None);

    // 样式美化
    m_progressBar->setStyleSheet(
        "QProgressBar {"
        "   border: 1px solid #ccc;"
        "   border-radius: 3px;"
        "   text-align: center;"
        "   background-color: #f0f0f0;"
        "   font-size: 10px;"
        "}"
        "QProgressBar::chunk {"
        "   background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, "
        "       stop:0 #4CAF50, stop:1 #45a049);"
        "   border-radius: 2px;"
        "}"
        );

    m_vLayout->addWidget(m_picLabel);
    m_vLayout->addWidget(m_progressBar);
    this->setWidget(container);
    adjustSize();
}

void FileBubble::adjustSize()
{
    // 以图片尺寸和 BubbleFrame 外边距为基础；进度条可见时额外加上其高度和间距。
    int left_margin = this->layout()->contentsMargins().left();
    int right_margin = this->layout()->contentsMargins().right();
    int v_margin = this->layout()->contentsMargins().bottom();

    int width = m_pixmapSize.width() + left_margin + right_margin;
    int height = m_pixmapSize.height() + v_margin * 2;

    if (m_progressBar->isHidden() == false) {
        height += m_progressBar->height() + m_vLayout->spacing();
    }

    setFixedSize(width, height);
}

void FileBubble::setProgress(int value, int total_value)
{
    // total_value 变化时更新本地总量，再把已传输字节换算为百分比显示。
    if (m_total_size != total_value) {
        m_total_size = total_value;
    }
    float percent = (value / (m_total_size*1.0))*100;
    m_progressBar->setValue(percent);
    if (percent >= 100) {
        setState(TransferState::Completed);
    }
}

void FileBubble::showProgress(bool show)
{
    // 进度条显隐会改变气泡高度，因此每次切换后都重新计算固定尺寸。
    if (show) {
        m_progressBar->show();
    }
    else {
        m_progressBar->hide();
    }

    adjustSize();
}

void FileBubble::resumeState() {
    // 根据 MsgInfo 记录的方向恢复正在上传或下载的状态，并刷新覆盖图标。
    if (_msg_info->_transfer_type == TransferType::Download) {
        _msg_info->_transfer_state = TransferState::Downloading;
        m_state = TransferState::Downloading;
        updateIconOverlay();
        return;
    }

    if (_msg_info->_transfer_type == TransferType::Upload) {
        _msg_info->_transfer_state = TransferState::Uploading;
        m_state = TransferState::Uploading;
        updateIconOverlay();
        return;
    }
}

void FileBubble::setState(TransferState state)
{
    // 状态同时写入控件和 MsgInfo；不同状态决定进度条显隐及覆盖图标，
    // Completed 状态会延迟 1 秒隐藏进度条以便用户看到完成结果。
    m_state = state;
    if (_msg_info) {
        _msg_info->_transfer_state = state;
    }

    // 根据状态显示/隐藏进度条
    switch (state) {
    case TransferState::Downloading:
    case TransferState::Uploading:
    case TransferState::Paused:
        showProgress(true);
        break;
    case TransferState::Completed:
        // 完成后延迟隐藏进度条
        QTimer::singleShot(1000, this, [this]() {
            showProgress(false);
        });
        break;
    case TransferState::None:
    case TransferState::Failed:
        showProgress(false);
        break;
    }

    updateIconOverlay();
}

void FileBubble::setMsgInfo(std::shared_ptr<MsgInfo> msg)
{
    // 先绑定共享元数据并恢复进度，再按其已有状态同步气泡；这支持切换会话后恢复显示。
    _msg_info = msg;
    setProgress(_msg_info->_current_size, _msg_info->_total_size);
    if (_msg_info->_transfer_state == TransferState::Uploading) {
        setState(TransferState::Uploading);
        return;
    }

    if (_msg_info->_transfer_state == TransferState::Downloading) {
        setState(TransferState::Downloading);
        return;
    }
    //解决切换bug
    if (_msg_info->_transfer_state == TransferState::Completed) {
        setState(TransferState::Completed);
        return;
    }

    if (_msg_info->_transfer_state == TransferState::Paused) {
        setState(TransferState::Paused);
        return;
    }

    if (_msg_info->_transfer_state == TransferState::Failed) {
        setState(TransferState::Failed);
        return;
    }
}

void FileBubble::setDownloadFinish(std::shared_ptr<MsgInfo> msg) {
    m_progressBar->setValue(100);
    setState(TransferState::Completed);
    auto picture = msg->_preview_pix;
    QPixmap pix = picture.scaled(QSize(PIC_MAX_WIDTH, PIC_MAX_HEIGHT),
                                 Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_pixmapSize = pix.size();
    m_picLabel->setPixmap(pix);
    m_picLabel->setFixedSize(pix.size());
    adjustSize();
    updateIconOverlay();
}

void FileBubble::setPreviewPixmap(const QPixmap& picture)
{
    QPixmap pix = picture.scaled(QSize(PIC_MAX_WIDTH, PIC_MAX_HEIGHT),
                                 Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_pixmapSize = pix.size();
    m_picLabel->setPixmap(pix);
    m_picLabel->setFixedSize(pix.size());
    m_progressBar->setFixedWidth(pix.width());
    adjustSize();
}

void FileBubble::onFileClicked()
{
    // 点击行为由状态决定：传输中暂停，暂停后继续，失败时请求重试，其他状态暂不处理。
    if (_msg_info == nullptr) {
        return;
    }
    switch (m_state) {
    case TransferState::Downloading:
    case TransferState::Uploading:
        // 暂停
        setState(TransferState::Paused);
        emit pauseRequested(_msg_info->_unique_name, _msg_info->_transfer_type);
        break;

    case TransferState::Paused:
        // 继续
        resumeState(); //
        emit resumeRequested(_msg_info->_unique_name, _msg_info->_transfer_type);
        break;

    case TransferState::Failed:
        // 重试
        emit resumeRequested(_msg_info->_unique_name, _msg_info->_transfer_type);
        break;

    default:
        // 其他状态可以实现查看大图等功能
        break;
    }
}

void FileBubble::updateIconOverlay()
{
    // 覆盖图标只表达当前可执行动作，不改变图片本身；None/Completed 等状态隐藏覆盖层。
    switch (m_state) {
    case TransferState::Downloading:
    case TransferState::Uploading:
        m_picLabel->setIconOverlay(m_pauseIcon);
        m_picLabel->showIconOverlay(true);
        break;

    case TransferState::Paused:
        m_picLabel->setIconOverlay(m_playIcon);
        m_picLabel->showIconOverlay(true);
        break;

    case TransferState::Failed:
        m_picLabel->setIconOverlay(m_downloadIcon); // 或重试图标
        m_picLabel->showIconOverlay(true);
        break;

    default:
        m_picLabel->showIconOverlay(false);
        break;
    }
}

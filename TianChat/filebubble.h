#ifndef FILEBUBBLE_H
#define FILEBUBBLE_H

#include "BubbleFrame.h"
#include <QHBoxLayout>
#include <QPixmap>
#include "ClickableLabel.h"
#include <QProgressBar>
#include "global.h"

class QLabel;

class FileBubble:public BubbleFrame
{
    Q_OBJECT
public:
    /**
     * @brief 创建文件气泡。
     * @param picture 要显示的原始图片。
     * @param role 当前消息的聊天角色，用于初始化 BubbleFrame。
     * @param total 文件或图片总字节数，用于计算进度。
     * @param parent Qt 父控件指针，可为 nullptr。
     * @return 无返回值。创建图片标签、进度条、布局和默认状态图标。
     */
    FileBubble(const QPixmap& picture, ChatRole role,int total, QWidget* parent = nullptr);

    /**
     * @brief 更新传输进度。
     * @param value 当前已传输字节数。
     * @param total_value 本次传输使用的总字节数。
     * @return 无返回值。更新进度条；达到 100% 时切换为 Completed。
     */
    void setProgress(int value, int total_value);

    /**
     * @brief 显示或隐藏进度条并重新计算气泡尺寸。
     * @param show true 显示，false 隐藏。
     * @return 无返回值。
     */
    void showProgress(bool show);

    /**
     * @brief 设置当前传输状态并同步 UI。
     * @param state 新的 TransferState。
     * @return 无返回值。状态写入本控件和 MsgInfo，并更新进度条、失败文字及覆盖图标。
     */
    void setState(TransferState state);

    /**
     * @brief 按 MsgInfo 中保存的传输类型恢复上传或下载状态。
     * @return 无返回值。Download 恢复为 Downloading，Upload 恢复为 Uploading。
     */
    void resumeState();

    /**
     * @brief 绑定消息元数据并恢复其进度和状态。
     * @param msg 图片消息的共享元数据指针。
     * @return 无返回值。根据 msg 当前状态同步气泡显示。
     */
    void setMsgInfo(std::shared_ptr<MsgInfo> msg);

    /**
     * @brief 查询当前传输状态。
     * @return 当前 PictureBubble 保存的 TransferState。
     */
    TransferState state() const { return m_state; }

    /**
     * @brief 标记下载完成并替换为下载后的图片。
     * @param msg 已完成的消息元数据；当前实现仅接收该参数，实际路径由 file_path 提供。
     * @param file_path 下载到本地的图片路径。
     * @return 无返回值。进度变为 100%，状态变为 Completed，并刷新图片尺寸。
     */
    void setDownloadFinish(std::shared_ptr<MsgInfo> msg);

    // 更新文件元数据对应的预览图，但不改变传输状态。
    void setPreviewPixmap(const QPixmap& picture);

protected:
    void populateContextMenu(QMenu &menu) override;

signals:
    /**
     * @brief 请求暂停当前传输。
     * @param unique_name 文件唯一名称。
     * @param transfer_type 上传或下载类型。
     */
    void pauseRequested(QString unique_name, TransferType transfer_type);

    /**
     * @brief 请求继续或重试当前传输。
     * @param unique_name 文件唯一名称。
     * @param transfer_type 上传或下载类型。
     */
    void resumeRequested(QString unique_name, TransferType transfer_type);

    /**
     * @brief 请求取消当前传输。
     * @param unique_name 文件唯一名称。
     * @param transfer_type 上传或下载类型。
     */
    void cancelRequested(QString unique_name, TransferType transfer_type);

private slots:
    /**
     * @brief 响应图片标签点击，根据状态发出暂停、继续或重试请求。
     * @return 无返回值。
     */
    void onFileClicked();

private:
    // 上传消息使用原路径，下载和历史消息使用目录加唯一文件名。
    QString localFilePath() const;
    bool canOpenLocalFile() const;
    void openLocalTarget(bool openFolder);
    void saveAs();

    /**
     * @brief 根据当前传输状态设置图片覆盖图标。
     * @return 无返回值。传输中显示暂停，暂停显示播放，失败显示下载图标。
     */
    void updateIconOverlay();

    /**
     * @brief 根据图片、进度条及失败文字是否可见重新计算气泡固定尺寸。
     * @return 无返回值。
     */
    void adjustSize();


private:
    // 显示系统文件图标并接收点击操作的标签。
    ClickableLabel* m_picLabel;
    // 传输中的进度显示控件。
    QProgressBar* m_progressBar;
    // 仅在传输失败时显示；其他状态隐藏，不占用布局高度。
    QLabel* m_statusLabel;
    // 当前 UI 状态，同时会同步到 _msg_info->_transfer_state。
    TransferState m_state;

    QIcon m_pauseIcon;
    QIcon m_playIcon;
    QIcon m_downloadIcon;
    // 图片缩放后的固定尺寸，用于计算气泡大小。
    QSize m_pixmapSize;
    QVBoxLayout* m_vLayout;
    int m_total_size;
    // 与该气泡关联的消息和文件传输元数据。
    std::shared_ptr<MsgInfo> _msg_info;
};

#endif // FILEBUBBLE_H

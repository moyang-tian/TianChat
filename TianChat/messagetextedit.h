#ifndef MESSAGETEXTEDIT_H
#define MESSAGETEXTEDIT_H

#include <QObject>
#include <QTextEdit>
#include <QMouseEvent>
#include <QApplication>
#include <QDrag>
#include <QMimeData>
#include <QMimeType>
#include <QFileInfo>
#include <QFileIconProvider>
#include <QPainter>
#include <QVector>
#include "global.h"


/**
 * @brief 聊天消息编辑框，负责把用户输入组织成可发送的消息列表。
 *
 * MessageTextEdit 继承自 Qt 的 QTextEdit，因此既可以编辑普通文本，也可以
 * 使用 QTextDocument 保存图片或文件预览等富文本内容。本类在此基础上增加
 * 了聊天输入框需要的行为：普通 Enter 触发 send()，Shift+Enter 保留为换行，
 * 并接收拖入的本地文件。
 *
 * 拖入文件后，图片会被缩放并作为图片预览插入文档，普通文件则会使用系统
 * 文件图标、文件名和大小生成预览图再插入文档。每个预览对应一个 MsgInfo，
 * 用于保存消息类型、路径、预览图、唯一文件名、大小和 MD5 等后续发送所需
 * 的元数据。getMsgList() 最后按照文档中占位符出现的位置，把文本和这些
 * 文件消息重新组合成有序消息列表。
 */
class MessageTextEdit : public QTextEdit
{
    Q_OBJECT
public:
    /**
     * @brief 创建消息编辑框。
     * @param parent Qt 父窗口指针；传入 nullptr 表示没有父窗口。
     * @return 无返回值。构造完成后得到一个高度限制为 60 的 QTextEdit。
     */
    explicit MessageTextEdit(QWidget *parent = nullptr);

    /**
     * @brief 销毁消息编辑框并释放其 QObject/QTextEdit 资源。
     * @return 无返回值。
     */
    ~MessageTextEdit();

    /**
     * @brief 读取当前编辑内容并重建消息列表。
     * @return 按用户输入顺序排列的文本、图片和文件 MsgInfo 列表。
     *
     * _img_or_file_list 只保存已经插入到文档中的图片/文件元数据；
     * _total_msg_list 则是本次调用根据纯文本和占位符重新拼出的完整结果。
     * 调用完成后会清空编辑框和 _img_or_file_list，但返回的共享指针仍可由
     * 调用者继续使用。
     */
    QVector<std::shared_ptr<MsgInfo>> getMsgList();

    /**
     * @brief 把一组外部 URL 按图片或普通文件插入编辑框。
     * @param urls 待处理的本地文件 URL 列表。
     * @return 无返回值。目录或超过大小限制的项目会被提示并跳过。
     */
    void insertFileFromUrl(const QStringList &urls);
signals:
    /**
     * @brief 用户按下未带 Shift 的 Enter/Return 后请求发送消息。
     * @return 无返回值；这是 Qt 信号，由连接到它的槽函数处理发送动作。
     */
    void send();

protected:
    /**
     * @brief 处理拖拽进入编辑框的事件。
     * @param event Qt 提供的拖拽事件，包含拖拽来源和 MIME 数据。
     * @return 无返回值。编辑框自身拖拽的内容会被忽略，外部拖拽会被接受。
     */
    void dragEnterEvent(QDragEnterEvent *event);

    /**
     * @brief 处理文件真正放入编辑框的事件。
     * @param event Qt 提供的放置事件，包含待解析的 QMimeData。
     * @return 无返回值。解析完成后接受该放置事件。
     */
    void dropEvent(QDropEvent *event);

    /**
     * @brief 处理键盘输入并实现聊天输入框的回车规则。
     * @param e Qt 提供的键盘事件。
     * @return 无返回值。普通 Enter/Return 发出 send()；其他按键交给 QTextEdit。
     */
    void keyPressEvent(QKeyEvent *e);

private:
    /**
     * @brief 读取图片文件并插入图片预览。
     * @param url 图片文件的本地路径或 URL。
     * @return 无返回值。成功后会在文档中插入图片并记录一个 IMG_MSG。
     */
    void insertImages(const QString &url);

    /**
     * @brief 读取普通文件并插入文件预览。
     * @param url 普通文件的本地路径或 URL。
     * @return 无返回值。成功后会在文档中插入文件图标预览并记录一个 FILE_MSG。
     */
    void insertFiles(const QString &url);

    /**
     * @brief 判断 MIME 数据是否可以由 QTextEdit 插入。
     * @param source 待检查的 MIME 数据。
     * @return 返回 QTextEdit 基类对该 MIME 数据的判断结果。
     */
    bool canInsertFromMimeData(const QMimeData *source) const;

    /**
     * @brief 从 MIME 数据中提取文件 URL，并按类型插入预览。
     * @param source 拖放或粘贴操作提供的 MIME 数据。
     * @return 无返回值。当前实现读取 source->text()，再交给 getUrl() 解析。
     */
    void insertFromMimeData(const QMimeData *source);

private:
    /**
     * @brief 根据文件扩展名判断文件是否属于支持的图片类型。
     * @param url 待判断的文件路径或 URL。
     * @return 扩展名在图片列表中时返回 true，否则返回 false。
     */
    bool isImage(QString url);

    /**
     * @brief 创建 MsgInfo 并追加到指定消息容器。
     * @param list 要追加到的消息列表。
     * @param msgtype 消息类型，如文本、图片或普通文件。
     * @param text_or_url 文本内容，或文件/图片的路径 URL。
     * @param preview_pix 文件或图片的预览图。
     * @param unique_name 文件的唯一名称。
     * @param total_size 文件总大小，文本消息通常传 0。
     * @param md5 文件内容 MD5，文本消息通常传空字符串。
     * @return 无返回值。函数只构造 MsgInfo 并追加到 list。
     */
    void insertMsgList(QVector<std::shared_ptr<MsgInfo>>& list, MsgType msgtype,
        QString text_or_url, QPixmap preview_pix,
        QString unique_name, uint64_t total_size, QString md5,QString origin_name="");

    /**
     * @brief 从 MIME 文本中解析拖入文件的 URL。
     * @param text MIME 文本，按换行保存多条记录，每条记录形如 scheme:///path。
     * @return 解析出的 URL 列表；空输入或格式不含第二段时返回空列表。
     */
    QStringList getUrl(QString text);

    /**
     * @brief 生成普通文件的可视化预览图。
     * @param url 文件路径或 URL。
     * @return 一张包含系统文件图标、文件名和格式化大小的 QPixmap。
     */
    QPixmap getFileIconPixmap(const QString &url);

    /**
     * @brief 把字节数格式化为带单位的文件大小文本。
     * @param size 文件大小，单位为字节。
     * @return 带两位小数和 B/KB/MB/GB 单位的文本。
     */
    QString getFileSize(qint64 size);

private slots:
    /**
     * @brief 文本发生变化时的槽函数预留入口。
     * @return 无返回值。当前实现没有实际处理逻辑。
     */
    void textEditChanged();

private:
    // 已插入文档的图片/文件元数据，顺序与富文本中对应的预览插入顺序相关。
    QVector<std::shared_ptr<MsgInfo>> _img_or_file_list;

    // getMsgList() 根据纯文本和占位符重组出的完整消息列表，包含文本和文件消息。
    QVector<std::shared_ptr<MsgInfo>> _total_msg_list;
};

#endif // MESSAGETEXTEDIT_H

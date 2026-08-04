#include "MessageTextEdit.h"
#include <QDebug>
#include <QMessageBox>
#include "global.h"

// QTextEdit 是 Qt 提供的富文本编辑控件；调用基类构造函数后，本类只补充聊天输入框行为。
MessageTextEdit::MessageTextEdit(QWidget *parent)
    : QTextEdit(parent)
{

    //this->setStyleSheet("border: none;");
    this->setMaximumHeight(60);

//    connect(this,SIGNAL(textChanged()),this,SLOT(textEditChanged()));

}

// 当前类没有额外申请需要手动释放的资源，因此析构时交由 QObject/QTextEdit 的析构流程处理。
MessageTextEdit::~MessageTextEdit()
{

}

QVector<std::shared_ptr<MsgInfo>> MessageTextEdit::getMsgList()
{
    // 文档的 toPlainText() 会保留文本和 ObjectReplacementCharacter，但不会直接返回图片/文件元数据。
    // 因此这里需要同时遍历纯文本和 _img_or_file_list，才能恢复用户输入的原始顺序。
    _total_msg_list.clear();
    QString doc = this->document()->toPlainText();
    QString text="";//存储文本信息
    int indexUrl = 0;
    // _img_or_file_list 只记录预览对应的图片/文件；_total_msg_list 最终记录所有消息。
    int count = _img_or_file_list.size();

    for(int index=0; index<doc.size(); index++)
    {
        // QTextDocument 用 ObjectReplacementCharacter 表示一个非文本对象。
        // insertImage() 插入的图片或文件预览在纯文本中就是这个字符，真正的 URL
        // 和 MsgInfo 元数据仍保存在 _img_or_file_list 中。
        if(doc[index]==QChar::ObjectReplacementCharacter)
        {
            if(!text.isEmpty())
            {
                insertMsgList(_total_msg_list, MsgType::TEXT_MSG, text, QPixmap(),"",0,"");
                text.clear();
            }
            // 按顺序查找当前占位符对应的元数据。toHtml() 中仍会包含插入图片时使用的 URL，
            // 因此用它确认该 MsgInfo 仍存在于当前文档，再把 MsgInfo 放入完整列表。
            while(indexUrl<count)
            {
                std::shared_ptr<MsgInfo> msg = _img_or_file_list[indexUrl];
                if(this->document()->toHtml().contains(msg->_text_or_url,Qt::CaseSensitive))
                {
                    indexUrl++;
                    _total_msg_list.append(msg);
                    break;
                }
                indexUrl++;
            }
        }
        else
        {
            // 连续普通字符先累积为一段文本，直到遇到文件/图片占位符或遍历结束。
            text.append(doc[index]);
        }
    }
    if(!text.isEmpty())
    {
        insertMsgList(_total_msg_list, MsgType::TEXT_MSG, text, QPixmap(), "", 0, "");
        text.clear();
    }
    // 本次消息已经被重新组合；清空编辑框和临时文件列表，准备下一条消息。
    _img_or_file_list.clear();
    this->clear();
    return _total_msg_list;
}

void MessageTextEdit::dragEnterEvent(QDragEnterEvent *event)
{
    // 拖拽进入阶段只决定是否允许继续放置：来自本编辑框的内部拖拽忽略，
    // 外部拖拽则接受，之后 Qt 才会继续派发 dropEvent()。
    if(event->source()==this)
        event->ignore();
    else
        event->accept();
}

void MessageTextEdit::dropEvent(QDropEvent *event)
{
    // 放置阶段取得 MIME 数据，统一交给 insertFromMimeData() 解析和插入；
    // 解析函数返回后接受事件，表示该拖放已被本控件处理。
    insertFromMimeData(event->mimeData());
    event->accept();
}

void MessageTextEdit::keyPressEvent(QKeyEvent *e)
{
    // 聊天输入框约定：没有 Shift 的 Enter/Return 不是换行，而是发送请求。
    // 带 Shift 时条件不成立，继续调用 QTextEdit 的实现，于是保留为普通换行。
    if((e->key()==Qt::Key_Enter||e->key()==Qt::Key_Return)&& !(e->modifiers() & Qt::ShiftModifier))
    {
        emit send();
        return;
    }
    QTextEdit::keyPressEvent(e);
}

void MessageTextEdit::insertFileFromUrl(const QStringList &urls)
{
    // 这是供外部直接传入 URL 列表的统一入口；每个 URL 都按扩展名选择图片或普通文件流程。
    if(urls.isEmpty())
        return;

    foreach (QString url, urls){
         if(isImage(url))
             insertImages(url);
         else
             insertFiles(url);
    }
}

void MessageTextEdit::insertImages(const QString &url)
{
    // 图片与普通文件都要保存传输元数据，但图片还需要加载 QImage 并生成可直接显示的缩略图。
    QFileInfo  fileInfo(url);
    if (fileInfo.isDir())
    {
        QMessageBox::information(this, "提示", "只允许拖拽单个文件!");
        return;
    }

    auto total_size = fileInfo.size();
    
    qint64 max_size = qint64(2) * 1024 * 1024 * 1024;

    if (total_size > max_size)
    {
        QMessageBox::information(this, "提示", "发送的文件大小不能大于2G");
        return;
    }

    // 计算文件MD5
    QString fileMd5 = calculateFileHash(url);

    if (fileMd5.isEmpty())
    {
        QMessageBox::warning(this, "错误", "无法计算文件MD5");
        return;
    }


    QImage image(url);
    // 按比例限制预览尺寸，避免大图撑开输入框；这里改变的是预览图，不改变原文件。
    if(image.width()>120||image.height()>80)
    {
        if(image.width()>image.height())
        {
          image =  image.scaledToWidth(120,Qt::SmoothTransformation);
        }
        else
            image = image.scaledToHeight(80,Qt::SmoothTransformation);
    }
    QTextCursor cursor = this->textCursor();
    // QTextDocument *document = this->document();
    // document->addResource(QTextDocument::ImageResource, QUrl(url), QVariant(image));
    // QTextEdit 将图片作为富文本对象插入；纯文本视图中对应一个 ObjectReplacementCharacter。
    cursor.insertImage(image,url);
    QString origin_name = fileInfo.fileName();
    QString unique_name = generateUniqueFileName(origin_name);
    insertMsgList(_img_or_file_list, MsgType::IMG_MSG, url, QPixmap::fromImage(image), unique_name,
        total_size, fileMd5); 
}

void MessageTextEdit::insertFiles(const QString& url) {
    // 普通文件不读取文件内容作为预览，而是生成“系统图标 + 文件名 + 文件大小”的图片。
    // 这样用户仍能在编辑框中看到文件，但消息类型仍通过 MsgInfo 标记为 FILE_MSG。
    QFileInfo fileInfo(url);
    if (fileInfo.isDir())
    {
        QMessageBox::information(this, "提示", "只允许拖拽单个文件!");
        return;
    }

    auto total_size = fileInfo.size();

    qint64 max_size = qint64(2) * 1024 * 1024 * 1024;

    if (total_size > max_size)
    {
        QMessageBox::information(this, "提示", "发送的文件大小不能大于100M");
        return;
    }

    // 计算文件MD5
    QString fileMd5 = calculateFileHash(url);

    if (fileMd5.isEmpty())
    {
        QMessageBox::warning(this, "错误", "无法计算文件MD5");
        return;
    }

    QPixmap pix = getFileIconPixmap(url);
    QTextCursor cursor = this->textCursor();
    // 文件预览同样以图片对象插入文档，因此后续重组消息时也由占位符定位。
    cursor.insertImage(pix.toImage(), url);

    QString origin_name = fileInfo.fileName();
    QString unique_name = generateUniqueFileName(origin_name);
    insertMsgList(_img_or_file_list, MsgType::FILE_MSG, url, pix, unique_name,
        total_size, fileMd5);
}



bool MessageTextEdit::canInsertFromMimeData(const QMimeData *source) const
{
    // 当前没有扩展 QTextEdit 的 MIME 能力，只保留基类判断结果供 Qt 调用链使用。
    return QTextEdit::canInsertFromMimeData(source);
}

void MessageTextEdit::insertFromMimeData(const QMimeData *source)
{
    // 拖放文件时，当前实现读取 MIME 文本而不是直接调用 urls()：getUrl() 会按换行拆分，
    // 再按“///”取出每行的实际路径。解析成功后再根据扩展名分流到图片或普通文件处理。
    QStringList urls = getUrl(source->text());

    if(urls.isEmpty())
        return;

    foreach (QString url, urls)
    {
         if(isImage(url))
             insertImages(url);
         else
             insertFiles(url);
    }
}

bool MessageTextEdit::isImage(QString url)
{
    // 这里只按后缀分类，不检查文件内容；大小写不敏感，未列出的后缀都按普通文件处理。
    QString imageFormat = "bmp,jpg,png,tif,gif,pcx,tga,exif,fpx,svg,psd,cdr,pcd,dxf,ufo,eps,ai,raw,wmf,webp";
    QStringList imageFormatList = imageFormat.split(",");
    QFileInfo fileInfo(url);
    QString suffix = fileInfo.suffix();
    if(imageFormatList.contains(suffix,Qt::CaseInsensitive)){
        return true;
    }
    return false;
}

void MessageTextEdit::insertMsgList(QVector<std::shared_ptr<MsgInfo>> &list, MsgType msgtype,
    QString text_or_url, QPixmap preview_pix,
    QString unique_name, uint64_t total_size, QString md5) {

    // MsgInfo 是消息和文件传输共用的元数据对象：文本使用 text_or_url 保存文本，
    // 图片/文件使用它保存路径，并额外保存预览图、唯一名称、总大小和 MD5。
    // 构造函数还会根据 total_size 计算分块传输需要的最大序号。
    auto msg_info = std::make_shared<MsgInfo>(msgtype, text_or_url, preview_pix, unique_name, total_size, md5);
    list.append(msg_info);

}



QStringList MessageTextEdit::getUrl(QString text)
{
    // MIME 文本约定每行是一条记录，格式类似 file:///本地路径；split("///") 后取第二段。
    // 该函数只负责字符串解析，不验证路径是否存在，文件有效性由 insertImages()/insertFiles() 处理。
    QStringList urls;
    if(text.isEmpty()) return urls;

    QStringList list = text.split("\n");
    foreach (QString url, list) {
        if(!url.isEmpty()){
            QStringList str = url.split("///");
            if(str.size()>=2)
                urls.append(str.at(1));
        }
    }
    return urls;
}

QPixmap MessageTextEdit::getFileIconPixmap(const QString &url)
{
    // 普通文件没有像图片那样直接可显示的内容，因此使用 QFileIconProvider 获取系统图标，
    // 再用 QPainter 把图标、文件名和格式化大小绘制到一张新的 QPixmap 中作为预览。
    QFileIconProvider provder;
    QFileInfo fileinfo(url);
    QIcon icon = provder.icon(fileinfo);

    QString strFileSize = getFileSize(fileinfo.size());
    //qDebug() << "FileSize=" << fileinfo.size();

    QFont font(QString("宋体"),10,QFont::Normal,false);
    QFontMetrics fontMetrics(font);
    QSize textSize = fontMetrics.size(Qt::TextSingleLine, fileinfo.fileName());

    QSize FileSize = fontMetrics.size(Qt::TextSingleLine, strFileSize);
    int maxWidth = textSize.width() > FileSize.width() ? textSize.width() :FileSize.width();
    // 根据文件名和大小文本的最大宽度确定画布宽度，左侧固定放置 50 像素的图标区域。
    QPixmap pix(50 + maxWidth + 10, 50);
    pix.fill();

    QPainter painter;
   // painter.setRenderHint(QPainter::Antialiasing, true);
    //painter.setFont(font);
    painter.begin(&pix);
    // 左侧绘制文件图标，右侧依次绘制文件名和大小。
    QRect rect(0, 0, 50, 50);
    painter.drawPixmap(rect, icon.pixmap(40,40));
    painter.setPen(Qt::black);
    // 文件名称
    QRect rectText(50+10, 3, textSize.width(), textSize.height());
    painter.drawText(rectText, fileinfo.fileName());
    // 文件大小
    QRect rectFile(50+10, textSize.height()+5, FileSize.width(), FileSize.height());
    painter.drawText(rectFile, strFileSize);
    painter.end();
    return pix;
}

QString MessageTextEdit::getFileSize(qint64 size)
{
    // 将字节数转换为人类可读的单位；返回值只用于文件预览文字，不改变 MsgInfo 中的原始字节数。
    QString Unit;
    double num;
    if(size < 1024){
        num = size;
        Unit = "B";
    }
    else if(size < 1024 * 1224){
        num = size / 1024.0;
        Unit = "KB";
    }
    else if(size <  1024 * 1024 * 1024){
        num = size / 1024.0 / 1024.0;
        Unit = "MB";
    }
    else{
        num = size / 1024.0 / 1024.0/ 1024.0;
        Unit = "GB";
    }
    return QString::number(num,'f',2) + " " + Unit;
}

void MessageTextEdit::textEditChanged()
{
    // 该槽函数目前没有业务逻辑，保留为将来监听文本变化的扩展入口。
    //qDebug() << "text changed!" << endl;
}

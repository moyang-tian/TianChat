# TianChat 学习档案

> 本档案只保留当前有效的学习状态和源码结论。项目事实以当前源码为准；行号在引用前重新核验。

## 当前进度

- **学习范围**：TianChat 源码学习，不处理博客、博客工具、页面结构或无关重构。
- **当前阶段**：图片文件传输链路已完成初步学习；这不代表整个客户端已经掌握。
- **当前断点**：普通文件 `FILE_MSG` 发送仍未实现，上传失败状态/重试不完整，上传完成状态不完整，重新登录后没有自动续传。
- **学习方式**：交替答疑；先开卷定位源码，再让用户用自己的话复述。已通过的机械细节不重复追问，每轮最多一个理解检查问题。
- **下一步**：用户明确要求实现功能后，先从普通文件 `FILE_MSG` 的协议和调用链开始设计；未明确要求前不修改 TianChat 源码。登录、主窗口、联系人模块仍可作为后续学习主题。

## 已掌握或已核验内容

### 编辑器解析

- `MessageTextEdit::getMsgList()` 读取 `QTextDocument::toPlainText()`，把连续文本合并为 `TEXT_MSG`；遇到 `QChar::ObjectReplacementCharacter` 时，从 `_img_or_file_list` 恢复图片/文件元数据，并按文档顺序写入 `_total_msg_list`：`D:\workSpace\project\TianChat\messagetextedit.cpp:24-75`。
- `ObjectReplacementCharacter` 只表示此处有一个非文本对象，不包含路径、类型或文件信息；这些信息在 `MsgInfo` 中：`D:\workSpace\project\TianChat\messagetextedit.cpp:37-55`、`D:\workSpace\project\TianChat\global.h:167-195`。
- 图片通过 `QImage image(url)` 读取并缩放；普通文件不读取内容，而是用系统图标、文件名和大小合成预览图。两者都以富文本图片对象插入编辑器，但 `MsgInfo` 类型分别是 `IMG_MSG` 和 `FILE_MSG`：`D:\workSpace\project\TianChat\messagetextedit.cpp:122-171`、`:174-211`。
- `url` 是本地文件路径。`cursor.insertImage(..., url)` 插入的是已经生成的预览图，第二个参数是文档中的资源标识，不是让 Qt 通过 URL 下载原文件：`D:\workSpace\project\TianChat\messagetextedit.cpp:203-211`。
- 当前解析的风险是用 `toHtml().contains(msg->_text_or_url)` 判断占位符对应的元数据；重复路径、路径出现在普通文本中或 HTML 编码变化时可能错配。解析结束后还会清空临时列表和编辑器：`D:\workSpace\project\TianChat\messagetextedit.cpp:47-75`。

### 文本和图片发送

- `ChatPage::on_send_btn_clicked()` 消费 `getMsgList()` 的结果。文本对象累计到 `QJsonArray textArray`，达到应用层长度限制或遇到图片时发送 `ID_TEXT_CHAT_MSG_REQ`；图片前先发送已缓存文本，再发送图片元数据请求：`D:\workSpace\project\TianChat\chatpage.cpp:416-520`、`:544-558`。
- `textArray` 是一次业务请求中的多个文本对象，不等于一个 TCP 物理包；ChatServer 会遍历数组，为每项创建聊天记录：`D:\workSpace\project\TianChat\chatpage.cpp:469-475`、`D:\workSpace\project\ChatServer\LogicSystem.cpp:488-518`。
- 图片发送到 ChatServer 的 `ID_IMG_CHAT_MSG_REQ` 只携带元数据，不携带文件字节。ChatServer 创建状态为 `UN_UPLOAD` 的聊天记录并返回 `message_id`：`D:\workSpace\project\TianChat\chatpage.cpp:500-520`、`D:\workSpace\project\ChatServer\LogicSystem.cpp:920-966`。
- `TcpMgr` 收到 `ID_IMG_CHAT_MSG_RSP` 后，把 `message_id`、会话、收发者和上传状态写入 `MsgInfo`，通知 UI，再读取本地文件首块并通过 `FileTcpMgr::SendData(ID_FILE_INFO_SYNC_REQ, ...)` 发送：`D:\workSpace\project\TianChat\tcpmgr.cpp:796-903`。

### 文件传输

- `MsgInfo` 同时保存消息类型、原文件路径、唯一文件名、大小、MD5、`_seq`、在途集合 `_flighting_seqs`、已确认集合 `_rsp_seqs`、`_last_confirmed_seq`、`_msg_id` 和传输状态：`D:\workSpace\project\TianChat\global.h:145-195`。
- `FileTcpMgr::BatchSend()` 从 `_seq * MAX_FILE_LEN` 处读取文件，按 `MAX_CWND_SIZE` 填充在途窗口，并发送 `ID_IMG_CHAT_UPLOAD_REQ` 分块：`D:\workSpace\project\TianChat\filetcpmgr.cpp:917-988`。
- 收到确认后，客户端把序号从在途集合移到已确认集合，只推进连续的 `_last_confirmed_seq`；因此乱序确认不能越过缺口。状态仍为上传中时才继续 `BatchSend()`：`D:\workSpace\project\TianChat\filetcpmgr.cpp:513-600`。
- 暂停会使任务状态变为 `Paused`；回包仍可能先更新确认和 UI，但 `TransFileIsUploading()` 为假时不再补发。恢复时把 `_seq` 设为 `_last_confirmed_seq`，再从确认位置之后继续：`D:\workSpace\project\TianChat\filetcpmgr.cpp:994-1020`、`D:\workSpace\project\TianChat\usermgr.cpp:489-511`。
- `TransferType` 表示 `None/Download/Upload` 方向，`TransferState` 表示 `None/Downloading/Uploading/Paused/Completed/Failed` 状态；不能用一个字段代替另一个：`D:\workSpace\project\TianChat\global.h:152-165`。

### ChatServer 与 ResourceServer 边界

- ChatServer 保存聊天逻辑记录和 `message_id`；ResourceServer 保存文件字节。`ID_FILE_INFO_SYNC_REQ` 不是再次创建聊天记录，而是初始化 ResourceServer 的文件状态，并且首个资源请求已经携带 Base64 文件数据：`D:\workSpace\project\ResourceServer\LogicWorker.cpp:467-554`、`D:\workSpace\project\TianChat\tcpmgr.cpp:865-903`。
- ResourceServer 用 `file_upload_<name>` 在 Redis 中保存序号和传输大小，TTL 为 3600 秒；它实现了显式的 `ID_IMG_CHAT_CONTINUE_UPLOAD_REQ`，但服务端支持续传不等于客户端会自动续传：`D:\workSpace\project\ResourceServer\RedisMgr.cpp:499-540`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:559-647`。
- ResourceServer 写入最后一块后，用 `message_id` 更新 ChatServer 的上传状态；再根据接收者的在线信息决定是否通过 gRPC 通知接收方。`message_id` 标识具体消息，接收者 ID 决定通知对象：`D:\workSpace\project\ResourceServer\FileWorker.cpp:287-370`、`:373-447`。
- 历史图片加载和未完成上传恢复是两条不同路径。历史记录加载时，客户端缺少本地图片会创建占位图并发送下载请求；当前登录流程只发送 `ID_CHAT_LOGIN`，没有发现自动查询并恢复未完成上传的调用：`D:\workSpace\project\TianChat\tcpmgr.cpp:925-1013`、`D:\workSpace\project\TianChat\logindialog.cpp:254`、`D:\workSpace\project\TianChat\mainwindow.cpp:142-160`。

## 当前实现缺口

- **普通文件发送**：`ChatPage::on_send_btn_clicked()` 的 `FILE_MSG` 分支为空，虽然 `MessageTextEdit::insertFiles()` 已保存路径、预览图、唯一名、大小和 MD5，但目前不会创建普通文件聊天记录或启动上传：`D:\workSpace\project\TianChat\chatpage.cpp:529-532`、`D:\workSpace\project\TianChat\messagetextedit.cpp:174-211`。
- **上传失败处理**：`ID_FILE_INFO_SYNC_RSP` 和 `ID_IMG_CHAT_UPLOAD_RSP` 的错误分支目前只记录错误并返回，没有设置 `TransferState::Failed` 或自动重试：`D:\workSpace\project\TianChat\filetcpmgr.cpp:442-455`、`:528-540`。
- **上传完成状态**：上传完成路径更新进度后移除传输任务，没有明确给该 `MsgInfo` 设置 `TransferState::Completed`：`D:\workSpace\project\TianChat\filetcpmgr.cpp:477-500`、`:568-588`。
- **重登录恢复**：客户端传输表是进程内的 `_name_to_msg_info`；当前源码未发现 `offlineLogin()` 或登录成功流程自动调用 `ContinueUploadFile()`。Redis 的临时进度也受 TTL 限制：`D:\workSpace\project\TianChat\usermgr.h:106`、`D:\workSpace\project\TianChat\mainwindow.cpp:142-160`、`D:\workSpace\project\TianChat\filetcpmgr.cpp:909-911`、`D:\workSpace\project\ResourceServer\RedisMgr.cpp:509-510`。

## 我的错误理解及修正

- `getMsgList()` 不负责 JSON 序列化或网络发送；它只把编辑器文档解析成 `MsgInfo` 列表，业务请求由 `ChatPage` 组织。
- 普通文件的 `url` 不会直接变成图片内容；普通文件显示的是静态预览图，原文件仍需在真正发送时由 `QFile` 重新读取。
- ChatServer 的图片请求没有文件字节；拿到 `message_id` 后，发给 ResourceServer 的首块请求才包含数据。
- `message_id` 不是接收者标识；接收者 ID 决定通知谁，`message_id` 决定是哪条聊天记录。
- 服务器保存了聊天记录和临时传输状态，但客户端当前没有在重新登录时自动利用这些状态恢复上传。
- `TransferType::Upload` 只表示方向，不能代表上传中、暂停、完成或失败；状态必须由 `TransferState` 表示。

## 遗留疑问

- 普通文件是否复用图片协议，还是需要在 ChatServer、ResourceServer 和客户端增加独立的文件消息协议，当前源码尚未给出完整答案，待核验。
- 失败后应重试当前块、从最后连续确认块续传，还是把任务标记失败后由用户手动恢复，需要先确定目标行为。
- 历史记录中的 `UN_UPLOAD` 当前没有独立客户端分支；是否需要把它显示为失败/待上传，还是允许下载路径处理，待设计确认。
- 登录、注册、主窗口状态切换和联系人模块尚未进行同等深度的系统学习。

## 下一步建议

1. 若进入源码完善，先明确普通文件发送的业务协议和服务端落库/存储边界，再复用或扩展图片链路。
2. 随后补齐失败状态、任务完成状态和用户可见的重试/续传入口。
3. 若继续学习客户端，阅读路径为登录入口 → `MainWindow` 状态切换 → `ChatDialog`/联系人加载 → `TcpMgr` 请求回包。

## 本轮记录

- **使用的文件和函数**：`TianChat/messagetextedit.cpp` 的 `getMsgList()`、`insertImages()`、`insertFiles()`、`insertFromMimeData()`；`TianChat/chatpage.cpp` 的 `on_send_btn_clicked()`、`on_clicked_resume()`；`TianChat/tcpmgr.cpp` 的图片响应处理；`TianChat/filetcpmgr.cpp` 的确认处理、`BatchSend()`、`slot_continue_upload_file()`；`ChatServer/LogicSystem.cpp` 的 `DealChatImgMsg()`；`ResourceServer/LogicWorker.cpp`、`FileWorker.cpp`、`RedisMgr.cpp` 的上传处理；`TianChat/global.h` 的消息和传输状态定义。
- **本轮核验结果**：重新确认当前源码结构和 Git 状态；skill 已精简，学习档案已删除重复逐轮问答并保留当前有效结论。未修改 TianChat 源码。
- **考核结果**：文件传输阶段通过初步源码理解检查；`MessageTextEdit` 到 `ChatPage` 的文本/图片链路基本掌握，但普通文件协议和整个客户端仍未掌握，不标记为项目整体完成。

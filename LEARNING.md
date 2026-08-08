# TianChat 学习档案

> 本档案只保留当前有效的学习状态和源码结论。项目事实以当前源码为准；行号在引用前重新核验。

## 当前进度

- **学习范围**：TianChat 源码学习，不处理博客、博客工具、页面结构或无关重构。
- **当前阶段**：进入文件传输逻辑完善与联调阶段；主链路已完成初步学习，后续以当前源码审查、编译和运行回归为主。
- **当前断点**：图片和普通文件的发送、ResourceServer 分块传输、接收端下载、历史消息加载、`origin_name`/`file_size` 预览链路已完成当前阶段实现；下一阶段转为端到端回归和失败/重试行为完善。
- **学习方式**：实现审查与联调优先。用户自己修改源码，我负责定位问题、解释数据流和给出最小修改方向；不重复追问已经掌握的函数细节。
- **下一步**：先完成客户端、ChatServer1、ResourceServer 的可重复编译和端到端回归，覆盖图片、普通文件、历史加载、切换会话、暂停/恢复和断线；确认主链路稳定后，再处理失败状态、重试、任务清理和 ChatServer2 同步，最后再建立统一日志系统。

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
- `FileTcpMgr::BatchSend()` 从 `_seq * MAX_FILE_LEN` 处读取文件，按 `MAX_CWND_SIZE` 填充在途窗口，并根据 `MsgType` 在 `ID_IMG_CHAT_UPLOAD_REQ` 与 `ID_FILE_CHAT_UPLOAD_REQ` 之间分流：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1006-1073`。
- 收到确认后，客户端把序号从在途集合移到已确认集合，只推进连续的 `_last_confirmed_seq`；因此乱序确认不能越过缺口。状态仍为上传中时才继续 `BatchSend()`：`D:\workSpace\project\TianChat\filetcpmgr.cpp:513-600`。
- 暂停会使任务状态变为 `Paused`；回包仍可能先更新确认和 UI，但 `TransFileIsUploading()` 为假时不再补发。恢复时把 `_seq` 设为 `_last_confirmed_seq`，再从确认位置之后继续：`D:\workSpace\project\TianChat\filetcpmgr.cpp:994-1020`、`D:\workSpace\project\TianChat\usermgr.cpp:489-511`。
- `TransferType` 表示 `None/Download/Upload` 方向，`TransferState` 表示 `None/Downloading/Uploading/Paused/Completed/Failed` 状态；不能用一个字段代替另一个：`D:\workSpace\project\TianChat\global.h:152-165`。

### ChatServer 与 ResourceServer 边界

- ChatServer 保存聊天逻辑记录和 `message_id`；ResourceServer 保存文件字节。`ID_FILE_INFO_SYNC_REQ` 不是再次创建聊天记录，而是初始化 ResourceServer 的文件状态，并且首个资源请求已经携带 Base64 文件数据：`D:\workSpace\project\ResourceServer\LogicWorker.cpp:467-554`、`D:\workSpace\project\TianChat\tcpmgr.cpp:865-903`。
- ResourceServer 用 `file_upload_<name>` 在 Redis 中保存序号和传输大小，TTL 为 3600 秒；它实现了显式的 `ID_IMG_CHAT_CONTINUE_UPLOAD_REQ`，但服务端支持续传不等于客户端会自动续传：`D:\workSpace\project\ResourceServer\RedisMgr.cpp:499-540`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:559-647`。
- ResourceServer 写入最后一块后，用 `message_id` 更新 ChatServer 的上传状态；再根据接收者的在线信息决定是否通过 gRPC 通知接收方。`message_id` 标识具体消息，接收者 ID 决定通知对象：`D:\workSpace\project\ResourceServer\FileWorker.cpp:287-370`、`:373-447`。
- 历史图片加载和未完成上传恢复是两条不同路径。历史记录加载时，客户端缺少本地图片会创建占位图并发送下载请求；当前登录流程只发送 `ID_CHAT_LOGIN`，没有发现自动查询并恢复未完成上传的调用：`D:\workSpace\project\TianChat\tcpmgr.cpp:925-1013`、`D:\workSpace\project\TianChat\logindialog.cpp:254`、`D:\workSpace\project\TianChat\mainwindow.cpp:142-160`。

## 当前实现缺口

- **ChatServer1 Visual Studio 解决方案配置**：当前 `ChatServer.sln` 的项目实例 GUID 为 `{928E91D5-6A12-493B-B1E1-363C88786DAF}`，但 `ChatServer.vcxproj` 的 `<ProjectGuid>` 为 `{E199730B-6F1C-46A4-B8E4-AE475D50D317}`。`.sln` 的 `ProjectConfigurationPlatforms` 仍绑定前者，Visual Studio 可能在生成前报 `FindActiveProjectCfgName` / `E_UNEXPECTED`。修复应使 `.sln` 的项目声明及四组配置映射 GUID 与 `.vcxproj` 一致；尚未修改该配置：`D:\workSpace\project\ChatServer\ChatServer.sln:6-23`、`D:\workSpace\project\ChatServer\ChatServer.vcxproj:21-26`。

- **文件建记录与首块上传**：已接通。`FILE_MSG` 分支发送 `ID_FILE_CHAT_MSG_REQ`；ChatServer 注册 `DealChatFileMsg()` 并回复 `ID_FILE_CHAT_MSG_RSP`；客户端的独立 handler 构造 `FileChatData` 后发送首块统一同步请求 `ID_FILE_INFO_SYNC_REQ`：`D:\workSpace\project\TianChat\chatpage.cpp:596-640`、`D:\workSpace\project\ChatServer\LogicSystem.cpp:111-115`、`:974-1021`、`D:\workSpace\project\TianChat\tcpmgr.cpp:961-1068`。
- **ResourceServer 后续块分派**：此前审查发现 `FileTask` 曾使用响应 ID，当前源码已改为传入请求 ID `ID_FILE_CHAT_UPLOAD_REQ`，与 `FileWorker` 的 handler 对齐；仍需运行时验证实际分块写入：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1068-1073`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:466-556`、`D:\workSpace\project\ResourceServer\FileWorker.cpp:287-287`、`:561-568`。
- **上传 ACK 与文件续传**：`ID_IMG_CHAT_UPLOAD_RSP`、`ID_FILE_CHAT_UPLOAD_RSP`、`ID_IMG_CHAT_CONTINUE_UPLOAD_RSP` 与 `ID_FILE_CHAT_CONTINUE_UPLOAD_RSP` 都已注册。四个 handler 均先验证 `error/name/seq`、任务存在及序号仍在 `_flighting_seqs`，再移除在途序号并释放 `_cwnd_size`；正常 ACK 推进连续确认号，错误 ACK 设为 `TransferState::Failed`。文件恢复请求也按类型发送 `ID_FILE_CHAT_CONTINUE_UPLOAD_REQ`：`D:\workSpace\project\TianChat\filetcpmgr.cpp:513-905`、`:1399-1405`。
- **上传失败闭环**：1041 首块、1044 图片续传和 1054 文件续传的 Redis 预检查失败回包现在都携带 `name/seq`。客户端 1041 handler 可定位任务、移除首块在途序号、设置 `Failed` 并通知 UI；四类后续 ACK handler 也会将已发序号的失败回包置为 `Failed`：`D:\workSpace\project\ResourceServer\LogicWorker.cpp:624-658`、`:727-756`、`:823-851`、`D:\workSpace\project\TianChat\filetcpmgr.cpp:442-463`、`:513-905`。
- **服务端错误回包**：`FileWorker` 会把打开/写入失败放入回调结果，当前 `LogicWorker` 已保留该 `error` 并只补充元数据；客户端收到失败结果后的 `Failed` 状态和重试仍未实现：`D:\workSpace\project\ResourceServer\FileWorker.cpp:325-337`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:489-504`、`:581-594`、`D:\workSpace\project\TianChat\filetcpmgr.cpp:617-630`。
- **首块单块完成状态**：首块发送前已写入 `_current_size`，确认路径写入 `_rsp_size = _total_size` 与 `_rsp_seqs`；首块 `last` 分支现在也会在移除任务前设置 `TransferState::Completed`。不能改成 `_last_confirmed_seq * MAX_FILE_LEN`，因为最后一块可能不足一个分块：`D:\workSpace\project\TianChat\tcpmgr.cpp:934-936`、`:1046-1048`、`D:\workSpace\project\TianChat\filetcpmgr.cpp:470-503`。
- **接收端通知**：已接通静态调用链。ResourceServer 在最后块写入后调用 `NotifyChatFileMsg()`；gRPC proto、ResourceServer 客户端、ChatServer `NotifyChatFileMsg()`、`CSession::NotifyChatFileRecv()` 和客户端 `ID_NOTIFY_FILE_CHAT_MSG_REQ` handler 都已存在，最终发出 `sig_file_chat_msg` 给 `ChatDialog`：`D:\workSpace\project\ResourceServer\FileWorker.cpp:341-365`、`D:\workSpace\project\ResourceServer\ChatServerGrpcClient.cpp:42-76`、`D:\workSpace\project\ChatServer\ChatServiceImpl.cpp:243-264`、`D:\workSpace\project\ChatServer\CSession.cpp:282-295`、`D:\workSpace\project\TianChat\tcpmgr.cpp:1148-1221`、`D:\workSpace\project\TianChat\chatdialog.cpp:318-328`。尚未做编译和端到端验证。
- **接收端文件下载链路已接通但未运行验证**：客户端文件通知 handler 创建传输任务并发送 `ID_FILE_CHAT_DOWN_REQ`；ResourceServer 在 `LogicWorker::RegisterCallBacks()` 中注册该请求，创建 `DownloadTask` 并回传 `ID_FILE_CHAT_DOWN_RSP`；`FileTcpMgr` 按 `seq` 写入本地文件，未完成时继续请求下一块，完成时发出 `sig_download_finish`：`D:\workSpace\project\TianChat\tcpmgr.cpp:1148-1221`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:984-1050`、`D:\workSpace\project\TianChat\filetcpmgr.cpp:894-1010`。当前仍未编译和端到端验证。
- **历史文件消息**：当前历史解析、缺失文件占位函数、`AppendChatMsg()` 和 `AppendOtherMsg()` 均已增加文件对象/气泡分支；`CreatePlaceholderFileMsgL()` 同时使用 `MsgType::FILE_MSG` 和 `ChatMsgType::FILE`，不会因为消息类型被传成图片而进入图片分支：`D:\workSpace\project\TianChat\tcpmgr.cpp:794-843`、`:1180-1207`、`D:\workSpace\project\TianChat\chatpage.cpp:91-186`、`:201-312`。
- **文件气泡预览**：接收端 `DownloadFileFinished()` 先通过 `QFileIconProvider` 根据 `file_path` 生成系统图标，更新 `FileChatData::_msg_info` 的预览和完成状态，再调用 `FileBubble::setDownloadFinish()`；当前 `FileBubble` 的声明和定义只接收 `std::shared_ptr<MsgInfo>`，但 `ChatPage` 仍传入第二个 `file_path` 参数，源码接口不一致，编译状态待核验。发送端已使用 `msgList[i]->_preview_pix` 构造 `FileBubble`：`D:\workSpace\project\TianChat\chatpage.cpp:415-467`、`D:\workSpace\project\TianChat\filebubble.h:67-72`、`D:\workSpace\project\TianChat\filebubble.cpp:185-196`。
- **单块资源完成通知分流**：1041 首块请求携带 `resource_type`，并经 `FileTask::_resource_type` 传入共用 handler；完成时 `"image"` 调用 `NotifyChatImgMsg()`，`"file"` 调用 `NotifyChatFileMsg()`，单块资源不会再走反向在线通知：`D:\workSpace\project\TianChat\tcpmgr.cpp:944`、`:1056`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:569-666`、`D:\workSpace\project\ResourceServer\FileWorker.cpp:428-456`。
- **文件续传协议**：客户端按消息类型分别发送 `ID_FILE_CHAT_CONTINUE_UPLOAD_REQ` 或 `ID_IMG_CHAT_CONTINUE_UPLOAD_REQ`；ResourceServer 也注册了文件续传回调，客户端已处理 `ID_FILE_CHAT_CONTINUE_UPLOAD_RSP`：`D:\workSpace\project\TianChat\filetcpmgr.cpp:707-905`、`:1399-1405`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:751-837`。
- **多 ChatServer 节点**：当前 `ChatServer2` 已注册 `ID_FILE_CHAT_MSG_REQ` 并绑定 `DealChatFileMsg()`；仍应在编译和端到端联调时核对其实现与 ChatServer1 的落库、回包和通知行为一致：`D:\workSpace\project\ChatServer2\LogicSystem.cpp:83-117`。
- **ChatServer 落库失败处理**：`DealChatFileMsg()` 调用 `AddChatMsg()` 后没有检查布尔返回值，DAO 在连接失败或 SQL 异常时可以返回 `false`；随后仍发送成功回包和当前 `message_id`，可能把未落库消息继续交给资源上传：`D:\workSpace\project\ChatServer\LogicSystem.cpp:1003-1021`、`D:\workSpace\project\ChatServer\MysqlDao.cpp:1007-1058`。
- **ResourceServer 元数据解析和类型边界**：`FileTask` 与 `FileInfo` 的 `total_size/trans_size` 为 `int64_t`；1041、1044 和 1054 已从字符串 `std::stoll()` 读取并以 `std::to_string()` 回包，不会在这些路径发生 32 位窄化。JSON 解析结果、空值和 `stoll` 异常仍未处理，属于后续健壮性项：`D:\workSpace\project\ResourceServer\FileWorker.h:15-41`、`D:\workSpace\project\ResourceServer\FileInfo.h:4-14`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:569-666`、`:673-851`。
- **文件完整性和任务隔离**：ResourceServer 按 `seq == 1` 选择覆盖或追加，没有校验请求序号、偏移、数据长度或 MD5；Redis 上传状态使用 `file_upload_<name>`，相同文件名的并发任务可能互相覆盖：`D:\workSpace\project\ResourceServer\LogicWorker.cpp:514-548`、`D:\workSpace\project\ResourceServer\FileWorker.cpp:313-338`、`D:\workSpace\project\ResourceServer\RedisMgr.cpp:499-540`。
- **完成通知配置**：`ChatServerGrpcClient` 同时读取 `chatserver1` 与 `chatserver2`，但当前 `ResourceServer/config.ini` 的 `[PeerServer]` 只配置 `chatserver2`；当接收者所在节点为 ChatServer1 时，通知链存在配置缺口，实际运行时是否使用另一份配置待核验：`D:\workSpace\project\ResourceServer\ChatServerGrpcClient.cpp:42-51`、`D:\workSpace\project\ResourceServer\config.ini:30-36`。
- **ACK 窗口防重复**：四类上传/续传 ACK handler 已先确认 `seq` 在 `_flighting_seqs` 中，再删除该序号并在 `_cwnd_size > 0` 时递减；重复或无法定位的 ACK 不会重复释放窗口：`D:\workSpace\project\TianChat\filetcpmgr.cpp:513-905`。
- **重登录恢复**：客户端传输表是进程内的 `_name_to_msg_info`；当前源码未发现 `offlineLogin()` 或登录成功流程自动调用 `ContinueUploadFile()`。Redis 的临时进度也受 TTL 限制：`D:\workSpace\project\TianChat\usermgr.h:106`、`D:\workSpace\project\TianChat\mainwindow.cpp:142-160`、`D:\workSpace\project\TianChat\filetcpmgr.cpp:909-911`、`D:\workSpace\project\ResourceServer\RedisMgr.cpp:509-510`。
- **普通文件协议号**：客户端、ChatServer、ChatServer2 和 ResourceServer 已声明相同的 `ID_FILE_CHAT_*` 编号 `1049-1058`；目前只是常量对齐，相关回调和发送分支仍未全部接入：`D:\workSpace\project\TianChat\global.h:101-113`、`D:\workSpace\project\ChatServer\const.h:80-89`、`D:\workSpace\project\ChatServer2\const.h:80-89`、`D:\workSpace\project\ResourceServer\const.h:130-142`、`D:\workSpace\project\TianChat\filetcpmgr.cpp:979-1095`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:374-748`。
- 协议枚举不得因排版随意改名，只追加新文件协议。服务端登录保留项目已有的 `MSG_CHAT_LOGIN`、`MSG_CHAT_LOGIN_RSP`；心跳回包统一使用 `ID_HEART_BEAT_RSP`，并同步定义与调用。新增 `ID_FILE_CHAT_*` 保持不变：`D:\workSpace\project\ChatServer\const.h:56-72`、`D:\workSpace\project\ChatServer\LogicSystem.cpp:84,131,589`、`D:\workSpace\project\ChatServer2\const.h:56-72`、`D:\workSpace\project\ChatServer2\LogicSystem.cpp:84,131,589`。

## 我的错误理解及修正

- `getMsgList()` 不负责 JSON 序列化或网络发送；它只把编辑器文档解析成 `MsgInfo` 列表，业务请求由 `ChatPage` 组织。
- 普通文件的 `url` 不会直接变成图片内容；普通文件显示的是静态预览图，原文件仍需在真正发送时由 `QFile` 重新读取。
- ChatServer 的图片请求没有文件字节；拿到 `message_id` 后，发给 ResourceServer 的首块请求才包含数据。
- `message_id` 不是接收者标识；接收者 ID 决定通知谁，`message_id` 决定是哪条聊天记录。
- 服务器保存了聊天记录和临时传输状态，但客户端当前没有在重新登录时自动利用这些状态恢复上传。
- `TransferType::Upload` 只表示方向，不能代表上传中、暂停、完成或失败；状态必须由 `TransferState` 表示。
- `calculateFileHash()` 使用一个持续累积状态的 `QCryptographicHash(Md5)`：循环每次读取 1 MB 并调用 `addData()`，最后对全部已加入的数据调用 `result()`，因此分块读取得到的结果等价于一次性读取完整文件计算 MD5，而不是分别计算各块 MD5 后拼接：`D:\workSpace\project\TianChat\global.cpp:46-63`。
- 此前档案把普通文件描述成“没有独立 `FileBubble`”已经过期；当前工作树已新增 `FileBubble`，`FILE_MSG` 分支也使用 `FileChatData` 和 `ChatMsgType::FILE`，但接收端、历史消息和完成回调仍未全部接入：`D:\workSpace\project\TianChat\chatpage.cpp:552-596`、`D:\workSpace\project\TianChat\filebubble.cpp:10-254`、`D:\workSpace\project\TianChat\userdata.h:236-251`。
- 图片发送时立即显示本地预览；接收时先显示占位图，下载完成后由 `ChatPage::DownloadFileFinished()` 调用 `PictureBubble::setDownloadFinish()`，再加载本地文件替换占位图。当前该回调只处理 `IMG_MSG`，普通文件完成后应更新文件气泡状态，通常保留文件图标而不是把文件内容加载成 `QPixmap`：`D:\workSpace\project\TianChat\chatpage.cpp:348-365`、`D:\workSpace\project\TianChat\picturebubble.cpp:184-195`。
- `MessageTextEdit::getFileIconPixmap()` 通过 `QFileIconProvider::icon(QFileInfo)` 请求当前操作系统对该文件的关联图标，再把图标、文件名和格式化大小绘制到一张新的 `QPixmap` 中；图标通常由扩展名/系统文件关联决定，不是文件内容本身，也不保证不同操作系统、图标主题或默认打开程序下完全一致：`D:\workSpace\project\TianChat\messagetextedit.cpp:285-321`。
- `insertImages()` 和 `insertFiles()` 都先用 `QFileInfo::isDir()` 拒绝文件夹；压缩包是普通文件，会进入 `insertFiles()`，按文件字节上传：`D:\workSpace\project\TianChat\messagetextedit.cpp:122-130`、`:174-182`。`ChatMsgType::FILE` 已声明，当前发送端 `FILE_MSG` 分支构造 `FileChatData` 并传入 `ChatMsgType::FILE`，历史文件占位函数也传入同一聊天消息类型：`D:\workSpace\project\TianChat\global.h:297-303`、`D:\workSpace\project\TianChat\chatpage.cpp:596-617`、`D:\workSpace\project\TianChat\tcpmgr.cpp:1180-1197`。
- 当前 `ImgChatData` 除了类名外只保存一个 `std::shared_ptr<MsgInfo>`，没有图片专属字段；因此短期不必机械复制出 `FileChatData`。若正式接入 `ChatMsgType::FILE`，更适合将它泛化为 `ResourceChatData` 供图片和文件共用，或再提供语义清晰的 `FileChatData`，避免继续用图片类型表示文件：`D:\workSpace\project\TianChat\userdata.h:219-234`。
- 当前设计决策：保留独立的 `FileChatData` 与 `ImgChatData`，因为图片和文件的气泡显示、下载完成行为和消息类型可能继续分化；两者可以共用 `MsgInfo` 的传输元数据，但复制实现会带来后续同步修改成本，因此新增差异逻辑时要同步检查两类：`D:\workSpace\project\TianChat\userdata.h:144-234`。
- 当前图片上传首包 `ID_FILE_INFO_SYNC_REQ` 没有显式的图片/普通文件类型字段，也不是由 ResourceServer 查询 ChatServer 来判断；客户端发送的 JSON 已包含 `name`、`md5`、序号、总大小、已传大小、Base64 数据、`message_id`、发送者和接收者，ResourceServer 根据请求 ID进入统一上传处理，按 `uid/name` 生成存储路径并把数据交给 `FileTask`，文件类型语义仍由客户端和 ChatServer 的消息类型负责：`D:\workSpace\project\TianChat\tcpmgr.cpp:865-904`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:467-554`。
- 当前实现策略：普通文件可以直接复用 ResourceServer 的统一资源写入协议，不必在首包额外增加文件类型；但客户端发送给 ChatServer 的聊天记录必须使用 `ChatMsgType::FILE`，并由客户端的文件气泡/文件回包分支处理，不能继续用 `ChatMsgType::PIC` 表示文件。
- `ChatPage` 中连接 `FileBubble::pauseRequested/resumeRequested` 的 `connect()` 只负责信号转发，不直接修改状态；点击时 `FileBubble::onFileClicked()` 先调用 `setState(Paused)` 或 `resumeState()` 更新自身状态和覆盖图标，再由 `ChatPage::on_clicked_paused()` 修改 `UserMgr` 任务，或由 `on_clicked_resume()` 修改任务并调用 `FileTcpMgr::ContinueUploadFile/ContinueDownloadFile()`：`D:\workSpace\project\TianChat\filebubble.cpp:199-222`、`D:\workSpace\project\TianChat\chatpage.cpp:643-660`。

## 遗留疑问

- 普通文件是否复用图片协议，还是需要在 ChatServer、ResourceServer 和客户端增加独立的文件消息协议，当前源码尚未给出完整答案，待核验。
- 失败后应重试当前块、从最后连续确认块续传，还是把任务标记失败后由用户手动恢复，需要先确定目标行为。
- 历史记录中的 `UN_UPLOAD` 当前没有独立客户端分支；是否需要把它显示为失败/待上传，还是允许下载路径处理，待设计确认。
- 登录、注册、主窗口状态切换和联系人模块尚未进行同等深度的系统学习。

## 下一步建议

1. 若进入源码完善，先明确普通文件发送的业务协议和服务端落库/存储边界，再复用或扩展图片链路。
2. 随后补齐失败状态、任务完成状态和用户可见的重试/续传入口。
3. 若继续学习客户端，阅读路径为登录入口 → `MainWindow` 状态切换 → `ChatDialog`/联系人加载 → `TcpMgr` 请求回包。
4. 当前已有 `FileBubble`，后续应优先补齐它与文件下载完成、打开文件、历史消息和失败状态的连接；不要再把普通文件回退成 `PictureBubble`，因为图片完成逻辑按图片加载 `QPixmap`。

## 本轮记录

- **使用的文件和函数**：`TianChat/global.cpp` 的 `calculateFileHash()`；`TianChat/messagetextedit.cpp` 的 `getMsgList()`、`insertImages()`、`insertFiles()`、`insertFromMimeData()`；`TianChat/chatpage.cpp` 的 `on_send_btn_clicked()`、`on_clicked_resume()`；`TianChat/tcpmgr.cpp` 的图片响应处理；`TianChat/filetcpmgr.cpp` 的确认处理、`BatchSend()`、`slot_continue_upload_file()`；`ChatServer/LogicSystem.cpp` 的 `DealChatImgMsg()`；`ResourceServer/LogicWorker.cpp`、`FileWorker.cpp`、`RedisMgr.cpp` 的上传处理；`TianChat/global.h` 的消息和传输状态定义。
- **本轮核验结果**：重新确认当前源码结构和 Git 状态；skill 已精简，学习档案已删除重复逐轮问答并保留当前有效结论。未修改 TianChat 源码。
- **本轮新增理解**：确认文件 MD5 使用 `QCryptographicHash::addData()` 逐块累积计算，分块是内存控制方式，MD5 状态仍代表从文件开头到当前已读取数据的整体结果；同时确认普通文件当前直接复用 `PictureBubble`，没有独立文件气泡；未修改 TianChat 源码。
- **本轮新增理解**：确认图片发送时立即显示本地预览，接收时先显示占位图、下载完成后替换为真实图片；普通文件气泡应在下载完成回调中更新状态并保留文件图标，当前源码的完成回调只处理 `IMG_MSG`；未修改 TianChat 源码。
- **本轮新增理解**：确认文件预览图中的图标来自本机 `QFileIconProvider`，是系统文件关联图标；它可在本机直接获得，但不同设备不一定相同；未修改 TianChat 源码。
- **本轮新增理解**：确认文件夹会被 `isDir()` 拒绝，压缩包会作为普通文件处理；`ImgChatData` 当前只是 `MsgInfo` 包装器，正式区分图片和文件时应避免继续使用 `ChatMsgType::PIC` 表示文件；未修改 TianChat 源码。
- **本轮新增理解**：决定图片和文件暂时使用独立的聊天数据类，保持业务语义清晰，同时共用 `MsgInfo` 传输元数据；未修改 TianChat 源码。
- **本轮新增理解**：确认 `FileBubble` 的信号连接只负责把暂停/继续事件交给 `ChatPage`；气泡图标和自身状态由 `FileBubble` 更新，传输任务状态及实际暂停/继续操作由 `ChatPage`、`UserMgr` 和 `FileTcpMgr` 协作完成；未修改 TianChat 源码。
- **本轮新增理解**：确认发送给 ResourceServer 的首个同步包没有显式文件类型，也不需要服务器查询；它通过请求 ID和统一字段处理文件字节，图片/文件的业务语义由客户端与 ChatServer 维护；未修改 TianChat 源码。
- **本轮新增理解**：决定普通文件在 ResourceServer 层直接复用统一资源写入流程，只在 ChatServer 和客户端业务层区分 `ChatMsgType::FILE`；未修改 TianChat 源码。
- **本轮核验结果**：恢复 `ResourceServer/const.h` 原有枚举名称和数值，只保留新增的 `ID_FILE_CHAT_* = 1049-1058`；未修改其他服务端逻辑或用户已有的无关改动。
- **本轮协议整理结果**：将 `ID_FILE_CHAT_*` 的 `1049-1058` 声明复制到 ChatServer 和 ChatServer2，并核对其与客户端、ResourceServer 的数值一致；未实现对应业务回调，也未修改用户已有的编译产物和 DLL。
- **本轮文件上传审查结果**：确认当前工作树的文件上传闭环至少存在客户端 `ID_FILE_CHAT_MSG_RSP` handler 缺失/图片 handler 被覆盖、ResourceServer `FileTask` 使用响应 ID导致后续块无法分派、文件 ACK 使用图片响应 ID、错误结果被覆盖、接收通知和历史/下载仍按图片处理等问题；这些结论均基于当前源码，未修改 TianChat、ChatServer 或 ResourceServer。
- **历史复核记录修正**：此前“ChatServer2 未注册文件消息”的结论已过期；当前源码已在 `ChatServer2::LogicSystem::RegisterCallBacks()` 注册 `ID_FILE_CHAT_MSG_REQ`：`D:\workSpace\project\ChatServer2\LogicSystem.cpp:83-117`。
- **本轮证据修正**：`ID_FILE_INFO_SYNC_REQ` 的首块任务分派本身使用了正确的请求 ID；确定的首块前阻断来自客户端缺失 `ID_FILE_CHAT_MSG_RSP` handler。`slot_continue_upload_file()` 当前仍复用图片续传 ID，属于协议声明与实现不一致；因服务端也注册了图片续传路径，是否立即阻断需结合目标协议决定，标记为实现缺口而非单独的当前主阻断。
- **本轮用户修正后的源码核验**：确认 `ResourceServer/LogicWorker.cpp:550` 已使用 `ID_FILE_CHAT_UPLOAD_REQ`，`:503` 已发送 `ID_FILE_CHAT_UPLOAD_RSP`；确认历史消息、文件占位符、发送方 `FileBubble` 和 `ChatMsgType::FILE` 分支均已存在，之前关于“占位符仍传 `PIC`”以及“发送文件仍构造图片消息”的结论属于过期误判。第 4 点“错误结果被覆盖为成功”仍未修正。
- **本轮答疑重点**：解释 `FileWorker` 回调结果是写入层的真实结果，`LogicWorker` 只能补充序号、文件名等元数据，不应覆盖 `result["error"]`；第 6 点完成通知和第 8 点风险含义仍待用户继续处理。
- **本轮用户反馈**：用户确认第 4 点“写入失败被回报为成功”确实存在，计划稍后处理第 6 点；用户认为第 7 点已处理，源码复核后修正为“历史 FILE 解析和发送方气泡已增加，但接收方、占位符和消息类型仍未闭环”；用户对第 8 点的聚合风险尚未理解。
- **本轮答疑核验**：用户将 `FileWorker` 的 `result` 与 `LogicWorker` 回调中的 `rtvalue` 误认为需要跨对象捕获；实际数据流是 `FileWorker::task->_callback(result)` → `LogicWorker` 的 `callback(const Json::Value& result)` → `Json::Value rtvalue = result`。同时确认 `AppendOtherMsg()` 当前由 `ChatDialog::slot_img_chat_msg()` 以 `ImgChatData` 调用；未来接收文件通知时，除了增加 FILE 气泡分支，还需要补上游的文件通知信号/槽，单独修改 `AppendOtherMsg()` 不足：`D:\workSpace\project\ResourceServer\FileWorker.cpp:328-336`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:490-505`、`D:\workSpace\project\TianChat\chatdialog.cpp:303-312`。
- **本轮验证范围**：仅完成静态源码审查和 Git 状态检查，未运行编译、单元测试、服务联调或端到端上传测试；路径穿越、异常终止和缺失配置的实际运行后果仍需在隔离环境核验。
- **本轮复查结果**：确认此前“1057/1058 没有 handler、文件下载无法进入分块传输”的结论已经过期；当前客户端、ResourceServer 的下载请求/回包 handler 均存在。新增确认 `FileBubble::setDownloadFinish()` 的当前单参数声明与 `ChatPage::DownloadFileFinished()` 的双参数调用不一致，是否已在用户本地编译中暴露需待核验。未修改 TianChat 源码。
- **本轮交接材料**：新增 `D:\workSpace\project\DEEPSEEK_HANDOFF.md`，向后续协作者说明当前普通文件传输已接通的静态链路、协议 ID、P0/P1 缺口、脏工作树约束和建议验证顺序；未修改 TianChat 源码。
- **本轮预览复查核验**：接收端图片和文件分支都先取得对应 `ImgChatData` 或 `FileChatData`，更新共享 `MsgInfo` 后刷新气泡；文件分支使用 `QFileIconProvider` 保留系统文件图标，`FileBubble::setDownloadFinish()` 显示 `_preview_pix`。发送端已传入 `_preview_pix`，但文件完成函数调用仍存在参数数量不一致，未修改 TianChat 源码。
- **本轮使用的文件和函数**：`TianChat/chatpage.cpp` 的 `on_send_btn_clicked()`、`UpdateFileChatStatus()`、`AppendChatMsg()`、`AppendOtherMsg()`；`TianChat/tcpmgr.cpp` 的 `ID_FILE/ID_IMG_CHAT_MSG_RSP` handler 和历史消息解析；`TianChat/filetcpmgr.cpp` 的文件 ACK、`BatchSend()`、`slot_continue_upload_file()`；`TianChat/filebubble.cpp`；`ChatServer/LogicSystem.cpp` 的 `DealChatFileMsg()`、`CSession.cpp` 的 `NotifyChatImgRecv()`；`ResourceServer/LogicWorker.cpp`、`FileWorker.cpp` 的文件任务入队/写入/回调；`StatusServer/StatusServiceImpl.cpp`；`ChatServer2/LogicSystem.cpp`。
- **本轮考核结果**：本轮为代码审查，不进行“已掌握”标记；普通文件上传的新增代码已定位到具体调用链和阻断点，下一步应按 P0/P1 问题修正后再做端到端验证。
- **本轮图片/文件功能树对比结果**：以图片传输为基准逐项核对，确认文件链路已具备首块/后续块上传、下载、通知、暂停/继续、历史占位等对应功能；唯一功能缺口是 1041 首块 handler 的 `last` 分支无条件 `NotifyChatImgMsg`（单块文件会被当图片通知），以及发送端气泡曾用 `QPixmap(路径)`（已由用户修正为 `_preview_pix`）。失败状态、续传协议 1053/1054、ChatServer2、`stoll` 校验等按用户范围调整本轮不做。
- **考核结果**：文件传输阶段通过初步源码理解检查；`MessageTextEdit` 到 `ChatPage` 的文本/图片链路基本掌握，但普通文件协议和整个客户端仍未掌握，不标记为项目整体完成。

## 2026-08-05 静态复核

- **本轮范围**：只检查普通文件上传相关的客户端、ChatServer、ChatServer2 和 ResourceServer 源码；未编译、未修改 TianChat 源码。
- **已修正旧结论**：`ID_FILE_INFO_SYNC_REQ` 在 `ResourceServer/FileWorker.cpp` 的 `last` 分支当前无条件调用 `NotifyChatFileMsg()`，不是 `NotifyChatImgMsg()`；因此真正的风险是单块图片被通知为文件。首块请求需携带资源类型，且类型必须传入 `FileTask` 后再分流通知。
- **当前待修复重点**：文件 ACK 在 `TianChat/filetcpmgr.cpp` 中先递减 `_cwnd_size` 再验证回包/在途序号；失败回包未将任务置为 `Failed`；完成路径未在移除任务前写入 `Completed`；客户端续传仍发送图片续传 ID；ResourceServer 仅用文件名维护 Redis 上传任务且未校验序号、偏移、大小和 MD5。`ChatServer2` 文件建记录回调已存在，待编译和联调核验。
- **本轮使用的文件/函数**：`TianChat/filetcpmgr.cpp` 的 ACK 与 `slot_continue_upload_file()`，`TianChat/chatpage.cpp` 的 `DownloadFileFinished()`，`TianChat/filebubble.h/.cpp`，`ResourceServer/LogicWorker.cpp`、`ResourceServer/FileWorker.cpp`、`ResourceServer/RedisMgr.cpp`，`ChatServer/LogicSystem.cpp::DealChatFileMsg()`，`ChatServer2/LogicSystem.cpp::RegisterCallBacks()`。
- **考核结果**：本轮为静态审查，不新增“已掌握”标记；待用户按问题清单修改后重新复核。

## 2026-08-05 文件上传完善记录

- **已实施修改**：`ResourceServer/FileWorker.h` 的 `FileTask` 构造参数、`_total_size` 和 `_trans_size` 已由 `int` 改为 `int64_t`，并显式包含 `<cstdint>`；这避免 ResourceServer 从 `std::stoll()` 取得的大小在任务入队时窄化。调用点仍可传入 `int` 或 `int64_t`，未改变协议字段。
- **当前处理顺序**：优先修复客户端 `FileBubble::setDownloadFinish()` 参数不一致、1041 首块的图片/文件通知分流、普通文件续传 ID 和 ACK 状态收敛；ChatServer2 落后于 ChatServer1 的文件回调按用户决定暂缓；落库失败、输入校验、MD5 复核和 Redis 键隔离作为后续健壮性项。
- **本轮使用的文件和函数**：`ResourceServer/FileWorker.h::FileTask`，并重新核验 `TianChat/filetcpmgr.cpp` 的 `ID_FILE_CHAT_UPLOAD_RSP` handler 与 `slot_continue_upload_file()`，以及 `TianChat/chatpage.cpp::DownloadFileFinished()`。
- **考核结果**：本轮以实现完善为主，不新增“已掌握”标记。

## 2026-08-05 后续核验

- **已确认修复**：`TianChat/chatpage.cpp::DownloadFileFinished()` 的文件分支现在以单参数调用 `FileBubble::setDownloadFinish(file_data->_msg_info)`，与 `TianChat/filebubble.h/.cpp` 的声明和定义一致。
- **仍需处理**：1041 首块图片/文件通知分流、图片和文件 ACK 的安全窗口递减、上传完成/失败状态闭环、空文件的最大序号与下载进度除零、失败回包到客户端 `Failed` 状态的最小闭环。
- **本轮使用的文件和函数**：`TianChat/chatpage.cpp::DownloadFileFinished()`，`TianChat/filebubble.h/.cpp`，`TianChat/filetcpmgr.cpp` 的 ACK handler，`TianChat/global.h::MsgInfo`，`ResourceServer/FileWorker.cpp` 的 1041 handler。

## 2026-08-05 首块分流与 ACK 复查

- **已确认实现**：客户端图片/文件首块 JSON 分别发送 `resource_type = image/file`；`ResourceServer/LogicWorker.cpp` 已解析并作为最后一个构造参数传给 `FileTask`，`FileTask` 已保存 `_resource_type`。
- **当前错误**：`ResourceServer/FileWorker.cpp` 的 1041 完成分支把通知函数写反：`file` 调用了 `NotifyChatImgMsg()`，`image` 调用了 `NotifyChatFileMsg()`；必须交换两处调用。图片和普通文件的普通上传 ACK 已改为先确认序号在 `_flighting_seqs` 再递减窗口，但图片续传 ACK 仍在解析前递减 `_cwnd_size`。客户端当前还未找到 `ID_FILE_CHAT_CONTINUE_UPLOAD_RSP` handler，文件续传请求的 1054 回包无法处理。
- **本轮使用的文件和函数**：`TianChat/tcpmgr.cpp` 两个首块构造位置，`ResourceServer/LogicWorker.cpp` 的 `ID_FILE_INFO_SYNC_REQ` handler，`ResourceServer/FileWorker.cpp` 的 1041 handler，`TianChat/filetcpmgr.cpp` 的图片/文件普通上传 ACK 及图片续传 ACK。

## 2026-08-05 本地资源路径

- **已核验**：`FileTcpMgr::CopyFile(src_path, dst_path, dst_dir)` 在上传完成 ACK 路径中，将用户最初选择的任意本地文件路径复制到应用的聊天历史资源目录 `AppDataLocation/user/<uid>/chatimg/<sender>/<unique_name>`；它不是从 ResourceServer 下载。接收端下载则直接按 `MsgInfo::_text_or_url + "/" + name` 打开本地目标文件并以写入/追加方式落盘，不经过 `CopyFile`：`TianChat/filetcpmgr.cpp::CopyFile()`、文件下载 handler。

## 2026-08-05 资源消息头像修复

- **当前进度**：普通文件已验证能写入目标存储路径；图片和文件通知导致的错误头像已定位并修复，待双客户端重新联调确认下载完成后的头像刷新表现。
- **已掌握内容**：`FileBubble` 只作为 `ChatItemBase` 的气泡内容，不管理头像。资源通知经 `ChatDialog::slot_img_chat_msg()` 或 `slot_file_chat_msg()` 调用 `ChatPage::AppendOtherMsg()`；对方头像由该函数创建的 `ChatItemBase` 的图标标签加载：`D:\workSpace\project\TianChat\chatdialog.cpp:306-327`、`D:\workSpace\project\TianChat\chatpage.cpp:201-319`、`D:\workSpace\project\TianChat\chatitembase.cpp:61-64`。
- **本次错误理解及修正**：截图中的头像错误不是 `FileBubble` 渲染问题。`AppendOtherMsg()` 的对方分支虽已通过 `msg->GetSendUid()` 找到 `friend_info`，却错误使用自己的 `_icon`、自己的头像目录和 `self_icon` 请求类型；这会使图片和文件通知显示或下载自己的头像。现已改为发送者目录、`friend_info->_icon` 和 `other_icon`：`D:\workSpace\project\TianChat\chatpage.cpp:244-283`。
- **本次使用的文件和函数**：`TianChat/chatpage.cpp::AppendOtherMsg()`、`SetSelfIcon()`、`LoadHeadIcon()`；`TianChat/chatdialog.cpp::slot_img_chat_msg()`、`slot_file_chat_msg()`；`TianChat/filetcpmgr.cpp` 的头像下载完成分支；`TianChat/chatitembase.cpp::setUserIcon()`。
- **遗留疑问**：`FileTcpMgr` 的 `other_icon` 下载完成后当前未发出刷新标签的信号；首次缺失头像在下载完成的同一轮界面中是否立刻替换，仍需双客户端运行验证：`D:\workSpace\project\TianChat\filetcpmgr.cpp` 的 `ID_DOWN_LOAD_FILE_RSP` handler。
- **下一步建议**：重新登录两个测试账号，分别发送一张图片和一个文件，确认接收端资源消息使用发送者头像；若首次仍保留占位头像，再补 `other_icon` 的标签刷新路径。
- **考核结果**：本轮为缺陷定位与修复，不新增学习模块掌握标记。

## 2026-08-05 文件建记录日志编码核验

- **当前进度**：ChatServer 的 `receive data is` 日志中中文本地路径显示为“鍥剧伒...”属于待发送 UTF-8 JSON 被 Windows GBK 控制台错误显示，不能据此认定网络中的路径已损坏。
- **已核验内容**：客户端把 `QString` 放入 `QJsonObject` 后调用 `QJsonDocument::toJson()` 发出文件建记录请求；ChatServer 的 `CSession` 直接用 `std::cout` 输出原始字节。`DealChatFileMsg()` 只读取发送者、接收者、MD5、唯一文件名和会话元数据，不读取或回传 `text_or_url`；客户端收到 1050 后从 `UserMgr` 按唯一文件名取回原始 `MsgInfo`，再以其 `_text_or_url` 打开本地文件并发送 1041 首块：`D:\workSpace\project\TianChat\chatpage.cpp:653-667`、`D:\workSpace\project\ChatServer\CSession.cpp:116-123`、`D:\workSpace\project\ChatServer\LogicSystem.cpp:974-1021`、`D:\workSpace\project\TianChat\tcpmgr.cpp:1002-1070`。
- **遗留疑问**：用户随后澄清当前异常是图片而非普通文件。待核验客户端是否收到 1036、ResourceServer 是否收到 1041/回 1042，以及完成后的图片通知是否到达接收端。
- **下一步建议**：一次发送图片后按顺序收集客户端的 `handle id is 1036`、`Receive create private chat rsp Success`、`handle id is 1042` 或 `file info sync failed`，以及 ResourceServer 的 1041 与写入/回包日志；据第一个缺失节点再修复。图片的首块构造见 `D:\workSpace\project\TianChat\tcpmgr.cpp:850-958`，ResourceServer 1041 处理见 `D:\workSpace\project\ResourceServer\LogicWorker.cpp:569-668`。
- **调试方式**：接收端由 Visual Studio 启动时，在 `TianChat/tcpmgr.cpp:1075` 的 `ID_NOTIFY_IMG_CHAT_MSG_REQ` handler 设置断点；若命中，再在 `TianChat/filetcpmgr.cpp:910` 的 `ID_IMG_CHAT_DOWN_RSP` handler 设置断点。第一个未命中的断点定位通知或下载的上游断点。
- **考核结果**：本轮为链路诊断，不新增学习模块掌握标记。

## 2026-08-05 图片通知阻断复核

- **已确认阻断原因**：接收账号 `1002` 的运行中 Redis 映射 `uip_1002` 当前为 `chatserver1`。登录逻辑把 `SelfServer.Name` 写入该键：`D:\workSpace\project\ChatServer\LogicSystem.cpp:202-248`。但 `D:\workSpace\project\ResourceServer\config.ini:30-36` 只配置了 `chatserver2` 的主机和 gRPC 端口；`ChatServerGrpcClient` 仍会为缺少地址的 `chatserver1` 建立连接池：`D:\workSpace\project\ResourceServer\ChatServerGrpcClient.cpp:79-88`。资源完成时会按 Redis 值调用 `NotifyChatImgMsg(message_id, "chatserver1")`，但其返回结果未被检查：`D:\workSpace\project\ResourceServer\FileWorker.cpp:428-456`。因此图片写入成功、发送端收到 `1038`，但通知不能到达接收端 `ID_NOTIFY_IMG_CHAT_MSG_REQ` handler：`D:\workSpace\project\TianChat\tcpmgr.cpp:1075`。
- **下一步建议**：在 ResourceServer 运行配置补齐 `[chatserver1]`，使用 ChatServer1 当前 RPC 端口 `50055`，重启 ResourceServer 后再发送全新图片验证接收端 `1039` 断点；不要只重启客户端。

## 2026-08-05 历史资源显示时序复核

- **已确认问题**：实时图片/文件通知与历史加载是两条不同路径。实时资源在 `ChatDialog::slot_img_chat_msg()` / `slot_file_chat_msg()` 中先加入会话数据、再立刻调用 `ChatPage::AppendOtherMsg()` 创建气泡：`D:\workSpace\project\TianChat\chatdialog.cpp:306-328`。历史加载在 `TcpMgr` 解析 `ID_LOAD_CHAT_MSG_RSP` 时，遇到本地缺失资源会先创建下载占位对象并立刻异步请求资源：`D:\workSpace\project\TianChat\tcpmgr.cpp:748-758`、`:794-804`、`CreatePlaceholderImgMsgL()` / `CreatePlaceholderFileMsgL()`（`:1227-1285`）；随后才通过 `sig_load_chat_msg` 交给 `ChatDialog` 聚合：`:846-847`、`D:\workSpace\project\TianChat\chatdialog.cpp:454-501`。聊天页的 `_base_item_map` 只会在之后 `SetChatData()` 调用 `AppendChatMsg()` 时建立：`D:\workSpace\project\TianChat\chatpage.cpp:39-64`、`:67-199`。
- **直接后果**：若历史资源在页面建立气泡前下载完成，`ChatPage::DownloadFileFinished()` 会先查 `_base_item_map`，查不到就直接返回：`D:\workSpace\project\TianChat\chatpage.cpp:414-422`。因此它既没有更新页面，也没有把下载后的图片 `QPixmap` 或文件系统图标写回 `ChatDataBase` 中共享的 `MsgInfo`（真正的回写语句在 `:424-465`），之后页面仍只能显示下载前的占位图。实时路径通常已存在气泡，所以不触发此问题。
- **修复方向（待用户实施）**：将 `DownloadFileFinished()` 中对会话数据和 `MsgInfo::_preview_pix`、完成状态、已传输大小的更新移到 `_base_item_map` 查找之前；地图命中时再额外刷新当前 `PictureBubble` 或 `FileBubble`。这样页面尚未创建时也能保存正确预览，稍后 `SetChatData()` 会从已更新的 `MsgInfo` 渲染。
- **本轮使用的文件和函数**：`TianChat/tcpmgr.cpp::ID_LOAD_CHAT_MSG_RSP`、`CreatePlaceholderImgMsgL()`、`CreatePlaceholderFileMsgL()`；`TianChat/chatdialog.cpp::slot_load_chat_msg()`、`slot_download_finish()`；`TianChat/chatpage.cpp::SetChatData()`、`AppendChatMsg()`、`DownloadFileFinished()`；`TianChat/filetcpmgr.cpp::ID_IMG_CHAT_DOWN_RSP`、`ID_FILE_CHAT_DOWN_RSP`。

## 2026-08-05 空历史记录崩溃复核

- **已确认原因**：用户清空 `chat_message` 后，`ChatServer2::MysqlDao::LoadChatMsg()` 的查询结果 `page_res->messages` 为空。该函数仍在 `D:\workSpace\project\ChatServer2\MysqlDao.cpp:925` 无条件调用 `page_res->messages.back().message_id`，Debug STL 因空 `vector` 调用 `back()` 触发断言。客户端因此一直停留在“正在加载聊天列表”。
- **对照事实**：ChatServer1 的同名函数在 `D:\workSpace\project\ChatServer\MysqlDao.cpp:925-930` 已先用 `if (!page_res->messages.empty())` 判断，空结果时把 `next_cursor` 设为 `0`；ChatServer2 缺少同等分支。这是两个聊天节点实现漂移，不是 ResourceServer、图片显示或数据库删除操作本身的问题。
- **修复方向（待用户实施）**：将 ChatServer1 的空判断语义同步到 ChatServer2：仅在 `messages` 非空时调用 `back()`，否则设置 `next_cursor = 0`。之后重新编译并启动 ChatServer2。
- **本轮使用的文件和函数**：`ChatServer2/MysqlDao.cpp::LoadChatMsg()`、`ChatServer2/LogicSystem.cpp::LoadChatMsg()`；对照 `ChatServer/MysqlDao.cpp::LoadChatMsg()`。

### 修复后核验

- **已确认源码修复**：`D:\workSpace\project\ChatServer2\MysqlDao.cpp:925-930` 当前已在 `messages` 非空时才读取 `back()`，空结果写入 `next_cursor = 0`。静态上已消除空聊天记录导致的 STL 断言；尚待重新编译 ChatServer2 并用空 `chat_message` 数据库完成登录回归。
- **下一项实现建议**：回归通过后，处理 `TianChat/chatpage.cpp::DownloadFileFinished()` 先检查 `_base_item_map`、后回写共享 `MsgInfo` 的历史下载竞态。应先更新 `ImgChatData/FileChatData` 的预览和完成状态，再按气泡是否存在决定是否立即刷新 UI。

### 运行回归结果

- **已验证**：用户反馈 ChatServer2 空历史记录场景现在完全正常，说明 `LoadChatMsg()` 的空 vector 边界修复已通过实际运行回归，不再停留在“正在加载聊天列表”。
- **当前断点**：下一步进入历史图片/文件下载完成后的 `DownloadFileFinished()` 时序修复；该问题不会影响实时收发，但可能导致历史占位资源下载完成后无法更新预览。

## 2026-08-05 LoadChatMsg 函数学习

- **函数职责**：`MysqlDao::LoadChatMsg(thread_id, last_message_id, page_size)` 负责按会话和消息游标从 `chat_message` 查询一页记录，组装 `PageResult` 返回；它不负责 JSON、网络发送或 UI：`D:\workSpace\project\ChatServer2\MysqlDao.cpp:871-941`。
- **分页规则**：SQL 使用 `message_id > last_message_id` 和 `ORDER BY message_id ASC`。实际查询数量是 `page_size + 1`；多出的第 `page_size + 1` 条只用于判断 `load_more`，随后从 `messages` 尾部移除。最后一条保留下来的消息 ID 写入 `next_cursor`，供下一次请求继续查询：`:887-903`、`:920-930`。
- **调用链**：`ChatServer2::LogicSystem::LoadChatMsg()` 以 `page_size = 10` 调用 DAO，并将 `next_cursor`、`load_more` 和消息数组序列化回客户端：`D:\workSpace\project\ChatServer2\LogicSystem.cpp:879-919`。客户端 `ChatDialog::slot_load_chat_msg()` 收到后加入当前 `ChatThreadData`；若 `load_more` 为真，则用 `GetLastMsgId()` 作为下一次查询游标：`D:\workSpace\project\TianChat\chatdialog.cpp:454-501`。
- **空结果语义**：没有消息不是数据库异常，函数应返回非空 `PageResult`，`messages` 为空、`load_more=false`、`next_cursor=0`。ChatServer2 旧实现无条件 `messages.back()`，已补为空判断；否则清空聊天记录后会触发 Debug STL 的空 vector 断言。
- **本轮理解重点**：`page_size + 1` 是判断是否还有下一页的技术手段，`next_cursor` 是消息 ID 游标，不是页码；数据库删除记录造成的 ID 间隙不会影响 `message_id > cursor` 的查询。
- **考核结果**：本轮完成函数讲解，未将分页模块标记为用户已掌握；下一步只检查用户能否用一个包含 23 条记录的例子复述三次查询的消息范围和游标变化。

### 本轮理解检查

- **已掌握**：用户正确说明 `page_size + 1` 的目的：服务端最多向客户端返回 `page_size` 条消息，但额外读取一条以判断是否存在下一页；读取到第 11 条时设置 `load_more=true` 并删掉该条，读取不超过 10 条时说明当前游标之后没有更多记录。
- **补充要点**：下一次查询使用的是实际保留并返回的最后一条消息 ID，即 `messages.back().message_id`，不是被 `pop_back()` 删除的探测记录；这样不会跳过消息。
- **考核结果**：用户已通过 `LoadChatMsg()` 分页探测机制的理解检查；尚未单独考查空结果与三页游标的完整推演。
## 2026-08-06 下载完成时的内存消息状态

- **已确认**：客户端不是把数据库中的全部历史消息永久缓存到内存，而是由 `ChatThreadData::_msg_map` 保存当前客户端已加载的会话消息；`ChatPage::SetChatData()` 后续会遍历这些消息创建气泡：`D:\workSpace\project\TianChat\userdata.h:296-297`、`D:\workSpace\project\TianChat\chatpage.cpp:39-64`。
- **已确认**：`ChatDialog::slot_download_finish()` 调用 `ChatThreadData::UpdateProgress()` 时，当前实现只同步 `_rsp_size` 和 `_current_size`，不会同步 `_preview_pix` 或 `TransferState::Completed`：`D:\workSpace\project\TianChat\chatdialog.cpp:1148-1164`、`D:\workSpace\project\TianChat\userdata.cpp:70-90`。
- **当前理解**：若 `ChatPage::DownloadFileFinished()` 在气泡尚未创建时先因 `_base_item_map` 查找失败而返回，下载文件本身可能已经落盘，但内存中的消息对象可能只更新了进度，仍保留占位预览或旧传输状态。因此应先更新 `ImgChatData/FileChatData` 的共享 `MsgInfo`，再决定是否刷新气泡：`D:\workSpace\project\TianChat\chatpage.cpp:414-466`。
- **我的错误理解**：不能简单说“所有消息都会缓存到内存”；准确说法是当前客户端已加载的会话消息会缓存，完整历史仍由 ChatServer 数据库保存。
- **考核结果**：已理解“会话数据缓存”和“气泡 UI 映射”是两层对象，下载完成处理不能让 UI 气泡是否存在决定消息数据是否更新；当前源码已将图片和文件的 `MsgInfo` 更新放到 `_base_item_map` 查找之前，气泡存在时再刷新 UI。
## 2026-08-06 当前会话与后台会话边界

- **已确认**：`ChatPage::_base_item_map` 只保存当前 `ChatPage` 正在显示的会话气泡；`SetChatData()` 切换会话时会清空并重新创建映射：`D:\workSpace\project\TianChat\chatpage.cpp:39-64`。
- **待处理问题**：`ChatDialog::slot_download_finish()` 先调用只更新 `_rsp_size` 和 `_current_size` 的 `UpdateProgress()`，随后在 `D:\workSpace\project\TianChat\chatdialog.cpp:1158-1160` 判断当前线程；后台会话会直接返回，因此不会进入 `ChatPage::DownloadFileFinished()` 更新 `_preview_pix` 和 `Completed`。当前对 `DownloadFileFinished()` 的调整已覆盖当前会话的气泡竞态，但后台会话的完成状态同步仍待处理。

## 2026-08-06 下载完成函数职责划分

- **已确认**：不应全局删除 `ChatThreadData::UpdateProgress()`。上传进度和普通下载进度仍在 `ChatDialog::slot_update_upload_progress()`、`slot_update_download_progress()` 中调用它；只有 `slot_download_finish()` 应改为调用独立的下载完成更新函数：`D:\workSpace\project\TianChat\chatdialog.cpp:1110-1146`、`:1148-1165`。
- **设计结论**：下载完成更新函数应负责把图片或文件图标写入 `_preview_pix`，设置 `TransferState::Completed`，并同步 `_current_size`、`_rsp_size`；之后再根据是否为当前会话决定是否刷新气泡。这样后台会话也能保存完整消息状态，切换会话后可用正确预览图创建气泡。
- **命名建议**：若函数包含上述全部职责，推荐 `UpdateDownloadResult()` 或 `UpdateDownloadFinished()`；若只负责设置 `_preview_pix`，才适合命名为 `UpdatePreview()`。

## 2026-08-06 下载完成预览更新实现核验

- **已确认**：`ChatThreadData::UpdatePreviewPicture()` 的职责方向正确，但当前实现仍不完整：文件分支误写为 `MsgType::IMG_MSG`，应为 `MsgType::FILE_MSG`；当前源码中图片预览赋值语句也尚未完成：`D:\workSpace\project\TianChat\userdata.cpp:92-106`。
- **重要修正**：函数已经通过 `_msg_map` 找到了实际会话消息，因此应将更新写入 `iter.value()` 动态转换得到的 `ImgChatData/FileChatData::_msg_info`，不能只修改传入的 `msg` 后闲置查找结果。这样才能保证后台会话缓存的消息状态被更新：`D:\workSpace\project\TianChat\userdata.h:265-298`。
- **当前设计取舍**：图片使用 `QPixmap(file_path)`，文件使用 `QFileIconProvider` 生成系统图标；两者预览外观暂时不一致，文件名和完整文件预览的统一留作后续改进。当前先保证下载完成状态、大小和预览对象能正确写入会话数据。

## 2026-08-06 FileBubble 下载完成刷新

- **已确认**：`ChatPage::DownloadFileFinished()` 先从当前会话模型取得 `FileChatData`，再查找 `_base_item_map` 中对应的 `ChatItemBase`，最后调用 `file_bubble->setDownloadFinish(file_data->_msg_info)`；这条语句把模型层已更新的共享 `MsgInfo` 传给当前文件气泡：`D:\workSpace\project\TianChat\chatpage.cpp:440-458`、`D:\workSpace\project\TianChat\userdata.h:236-249`。
- **已确认**：`FileBubble::setDownloadFinish()` 不负责下载或查找消息，只负责刷新控件：进度条设为 100、状态设为 `Completed`、读取 `msg->_preview_pix` 更新图片标签、重新计算尺寸并刷新覆盖图标：`D:\workSpace\project\TianChat\filebubble.cpp:185-196`。
- **状态协作**：`setState()` 同时更新气泡自己的 `m_state` 和气泡已经通过 `setMsgInfo()` 绑定的 `_msg_info`，并控制进度条显隐及完成覆盖图标：`D:\workSpace\project\TianChat\filebubble.cpp:128-156`、`:159-182`。因此该调用属于“把完成结果同步到 UI”，不是再次更新传输模型。

## 2026-08-06 FileBubble 覆盖层状态机

- **已确认**：`FileBubble::updateIconOverlay()` 只把 `m_state` 映射为可执行动作图标：`Downloading/Uploading` 显示暂停图标，`Paused` 显示播放图标，`Failed` 显示下载/重试图标，`None/Completed` 隐藏覆盖层：`D:\workSpace\project\TianChat\filebubble.cpp:229-253`。
- **调用链**：`setState()` 修改状态后调用 `updateIconOverlay()`；`ClickableLabel::paintEvent()` 再根据 `m_showOverlay` 绘制半透明遮罩和居中图标。覆盖层不改变 `m_picLabel` 保存的原始图片：`D:\workSpace\project\TianChat\filebubble.cpp:128-156`、`D:\workSpace\project\TianChat\ClickableLabel.cpp:39-65`。
- **交互关系**：覆盖层只是视觉提示，真正的点击动作在 `onFileClicked()`：传输中发出暂停信号，暂停时发出恢复信号，失败时发出重试/恢复信号：`D:\workSpace\project\TianChat\filebubble.cpp:198-227`。

## 2026-08-06 文件预览图显示路径

- **生成阶段**：发送前由 `MessageTextEdit::getFileIconPixmap()` 生成“系统文件图标、文件名和大小”的 `QPixmap`，保存到 `MsgInfo::_preview_pix`：`D:\workSpace\project\TianChat\messagetextedit.cpp:285-322`。
- **首次显示阶段**：创建 `FileBubble` 时，构造函数接收 `MsgInfo::_preview_pix`，缩放后调用 `m_picLabel->setPixmap(pix)`；`m_picLabel` 是 `ClickableLabel`，继承自 `QLabel`，因此它负责显示文件预览图：`D:\workSpace\project\TianChat\filebubble.cpp:10-35`、`D:\workSpace\project\TianChat\chatpage.cpp:91-95`。
- **下载完成阶段**：`ChatThreadData::DownloadFileFinished()` 更新文件的系统图标到 `_preview_pix`，随后 `FileBubble::setDownloadFinish()` 再次调用 `m_picLabel->setPixmap(pix)`，把占位图替换为下载完成后的预览：`D:\workSpace\project\TianChat\filebubble.cpp:185-196`。
- **覆盖层区别**：`updateIconOverlay()` 不负责显示文件预览图，只由 `ClickableLabel::paintEvent()` 在原图上额外绘制暂停、继续或重试图标：`D:\workSpace\project\TianChat\ClickableLabel.cpp:39-65`。

- **显示时机**：`m_picLabel->setPixmap(pix)` 会立即替换 `QLabel` 保存的图片并请求重绘；实际绘制在 Qt 事件循环触发 `ClickableLabel::paintEvent()` 时完成。当前控件已经加入气泡布局并显示时，下一次界面重绘即可看到新图片；若控件尚未显示，图片会先保存，控件显示后再绘制。
- **补充**：图片更新不需要额外手动调用 `update()`；`ClickableLabel::setIconOverlay()` 和 `showIconOverlay()` 中的 `update()` 只用于覆盖层图标或显示开关变化。`update()` 是异步请求重绘，不是立即执行绘制。

## 2026-08-06 下一步完善顺序

- **当前决策**：先为文件消息补充独立的原始文件名字段，再建设完整日志系统。文件名直接影响接收端和历史消息的用户可见结果；日志系统主要改善排查效率，可以后置。
- **字段边界**：不能用原始文件名替换 `unique_name`。当前 `unique_name` 同时用于资源文件名、传输任务查找和服务器资源定位：`D:\workSpace\project\TianChat\global.h:197-208`、`D:\workSpace\project\TianChat\chatpage.cpp:622-656`、`D:\workSpace\project\ChatServer\LogicSystem.cpp:974-1012`。应新增类似 `original_name`/`display_name` 的字段，保留 `unique_name` 的现有协议和存储语义。
- **最小实现链路**：`MessageTextEdit::insertFileFromUrl()` 保存原始文件名，客户端发送文件消息时携带该字段，ChatServer 保存并在历史加载/文件通知中返回，客户端构造 `FileChatData` 后交给 `FileBubble` 展示。当前发送端已经在 `D:\workSpace\project\TianChat\messagetextedit.cpp:208-210` 得到 `origin_name`，但 `MsgInfo` 构造函数只接收 `unique_name`：`D:\workSpace\project\TianChat\global.h:197-208`。
- **日志安排**：在文件名字段链路完成并通过发送、接收、历史加载回归后，再统一设计日志级别、输出位置和关键字段；当前联调继续使用已有 `qDebug`、`qWarning` 和服务端标准输出即可。日志系统的具体方案待后续源码核验。

## 2026-08-06 文件 URL 与原始文件名

- **已确认**：发送端的 `url` 是本机文件路径，`QFileInfo(url).fileName()` 可以得到原始文件名；`MessageTextEdit::insertFileFromUrl()` 当前已经通过 `fileInfo.fileName()` 得到 `origin_name`：`D:\workSpace\project\TianChat\messagetextedit.cpp:208-210`。
- **重要区别**：接收端没有发送者电脑上的本地 URL。文件消息进入 ChatServer 后，当前只把 `unique_name` 写入 `chat_message.content`：`D:\workSpace\project\ChatServer\LogicSystem.cpp:974-1012`；历史加载时客户端把这个值当作资源名和本地缓存文件名：`D:\workSpace\project\TianChat\tcpmgr.cpp:794-840`。因此接收端不能仅靠当前 `text_or_url` 恢复原始文件名。
- **设计结论**：`unique_name` 继续负责资源定位和传输任务查找，原始文件名必须作为独立字段跨客户端、ChatServer 和历史消息链路传递；不能把发送端本地 URL 当作接收端可用的文件路径。

- **当前实现进度**：用户已在 `D:\workSpace\project\TianChat\global.h` 为 `MsgInfo` 增加 `_original_name`，并在构造函数中增加带默认值的参数；当前仍需在 `insertMsgList()`/文件消息创建处传入真实 `origin_name`，再贯通文件消息 JSON、ChatServer 保存与回包、历史加载和 `FileBubble` 展示。仅增加字段不会自动让接收端获得文件名。

## 2026-08-06 文件名元数据传递方案

- **用户方案中正确的部分**：文件消息先通过 `ID_FILE_CHAT_MSG_REQ` 让 ChatServer 建立聊天记录并保存原始文件名；ResourceServer 只按 `unique_name` 定位和写入文件字节，不负责文件名展示。
- **需要调整的部分**：不建议上传完成后再让客户端额外请求一次消息。当前已有 `ID_FILE_CHAT_MSG_RSP`、ResourceServer 完成后的实时文件通知以及历史消息查询，原始文件名应分别在这些已有返回链路中携带；否则会增加一次请求、一个处理器和上传完成后的竞态。
- **服务端改动范围**：当前 `ChatMessage` 只有 `content`，`MysqlDao` 的插入和查询也只处理 `content`：`D:\workSpace\project\ChatServer\data.h:41-51`、`D:\workSpace\project\ChatServer\MysqlDao.cpp:887-918`、`:960-978`、`:1022-1035`。因此需要增加数据库字段并同步 ChatServer1 的模型、DAO、文件消息回复/历史返回和实时通知；ChatServer2 后续再保持一致。
- **ResourceServer 边界**：现有 ResourceServer gRPC 通知使用 `message_id` 查询记录，并将 `content` 作为资源文件名：`D:\workSpace\project\ResourceServer\ChatServerGrpcClient.cpp:42-62`。这部分仍使用 `unique_name`；原始文件名应由 ChatServer 根据 `message_id` 的聊天记录补充给接收客户端。

## 2026-08-06 文件完成通知携带原始文件名

- **最终方案**：上传完成后，接收端的同一条文件通知同时携带 `unique_name` 和 `original_name`。前者继续用于 `UserMgr` 传输任务查找及 ResourceServer 下载请求，后者只用于文件气泡展示。
- **当前链路证据**：ResourceServer 的完成通知当前只通过 `message_id` 查询记录并把 `chat_msg->content` 作为 `file_name` 发送：`D:\workSpace\project\ResourceServer\ChatServerGrpcClient.cpp:42-62`；ChatServer 当前直接把该字段转成客户端 JSON 的 `img_name`：`D:\workSpace\project\ChatServer\ChatServiceImpl.cpp:243-264`、`D:\workSpace\project\ChatServer\CSession.cpp:282-294`；客户端当前用 `img_name` 同时作为任务名和文件名：`D:\workSpace\project\TianChat\tcpmgr.cpp:1171-1205`。
- **边界结论**：ResourceServer 不需要理解或展示 `original_name`。ChatServer 应在收到完成通知的 `message_id` 后从自己的聊天记录补出原始文件名，再由 `CSession::NotifyChatFileRecv()` 放入 `original_name` 字段；客户端保存到 `MsgInfo::_original_name`，但下载请求仍使用 `unique_name`。

## 2026-08-06 on_send_btn_clicked 请求 ID 误判

- **已核验的正确理解**：`ChatPage::on_send_btn_clicked()` 中，图片/文件分支前面的两次发送是在发送已经缓存的 `textArray`，因此应使用 `ID_TEXT_CHAT_MSG_REQ`：当前源码 `D:\workSpace\project\TianChat\chatpage.cpp:578-590` 和 `:626-638`。图片/文件元数据本体才分别使用 `ID_IMG_CHAT_MSG_REQ`（`:599-614`）和 `ID_FILE_CHAT_MSG_REQ`（`:647-662`）。
- **我的错误判断**：不能看到图片/文件分支中的 `ID_TEXT_CHAT_MSG_REQ` 就认为它发送的是图片/文件；判断请求 ID 必须结合当前 `jsonData` 的内容。前两处 JSON 含有 `text_array`，后两处 JSON 含有 `name`、`md5`、`text_or_url` 等资源元数据。
- **为什么数据库原来正确**：原始代码中图片/文件本体请求已经使用正确的专用 ID，所以分别进入 `DealChatImgMsg()`/`DealChatFileMsg()` 并按图片/文件类型入库；如果真的把资源本体用文本 ID 发送，ChatServer 的 `DealChatTextMsg()` 只读取 `root["text_array"]`，不会正确创建图片/文件记录。当前用户改动的 `:590`、`:638` 是把本来正确的文本刷新请求改错了，应恢复为 `ID_TEXT_CHAT_MSG_REQ`。
- **当前关联问题**：客户端已经为图片和文件 JSON 增加 `origin_name`，但当前 ChatServer 改动只在 `DealChatImgMsg()` 读取并写入 `chat_msg->origin_name`；`DealChatFileMsg()` 仍需同步处理该字段，具体位置为 `D:\workSpace\project\ChatServer\LogicSystem.cpp:974-1012`。

## 2026-08-06 文件名链路当前静态核验

- **已确认**：`ChatPage::on_send_btn_clicked()` 当前两处发送缓存文本的请求均为 `ID_TEXT_CHAT_MSG_REQ`，图片本体为 `ID_IMG_CHAT_MSG_REQ`，文件本体为 `ID_FILE_CHAT_MSG_REQ`：`D:\workSpace\project\TianChat\chatpage.cpp:575-662`。
- **已确认**：ChatServer 的 `MysqlDao::AddChatMsg()` 已将 `origin_name` 插入 `chat_message`，但 `LoadChatMsg()` 的 SELECT 和对象组装仍缺少该字段；`GetChatMsg()` 也仍缺少 SELECT 和对象组装：`D:\workSpace\project\ChatServer\MysqlDao.cpp:887-918`、`:1022-1037`、`:1077-1097`。
- **已确认**：`LogicSystem::LoadChatMsg()` 已尝试把 `chat.origin_name` 返回客户端，但 DAO 未赋值时该值仍为空；`DealChatFileMsg()` 尚未读取 `root["origin_name"]` 或写入 `ChatMessage`：`D:\workSpace\project\ChatServer\LogicSystem.cpp:907-919`、`:977-1018`。
- **已确认**：实时文件通知仍只发送 `img_name`，客户端也只读取 `img_name`。当前 `unique_name` 必须继续用于资源下载和传输任务查找，原始文件名应另加 JSON 字段；历史文件构造同样需要把服务端返回的 `origin_name` 传入 `MsgInfo`：`D:\workSpace\project\ChatServer\CSession.cpp:282-294`、`D:\workSpace\project\TianChat\tcpmgr.cpp:794-840`、`:1150-1222`。
- **下一步修改顺序**：先补 `DealChatFileMsg()`，再补 `MysqlDao::LoadChatMsg()`/`GetChatMsg()`，然后核验客户端历史消息 JSON 到 `MsgInfo::_origin_name` 的传递，最后处理实时通知的 `origin_name`。这些修改完成后再编译和联调，不能仅凭发送端 JSON 判断链路已完成。

## 2026-08-06 ChatData 与原始文件名字段边界

- **已确认**：`FileChatData` 和 `ImgChatData` 都只持有 `std::shared_ptr<MsgInfo> _msg_info`；`ChatDataBase` 自身只保存通用消息内容、消息 ID、会话 ID、发送者和状态，没有独立的原始文件名字段：`D:\workSpace\project\TianChat\userdata.h:144-184`、`:219-249`。
- **设计结论**：本次不需要修改 `ChatDataBase`、`FileChatData` 的成员或构造函数。历史加载、实时通知和发送端只需把 `origin_name` 写入对应的 `MsgInfo`，`FileChatData` 通过 `_msg_info` 间接访问它。只有当未来需要让不持有 `MsgInfo` 的通用 `ChatDataBase` 直接展示文件名时，才有必要扩展它。
- **具体影响**：`CreatePlaceholderFileMsgL()` 会直接构造文件消息的 `MsgInfo`，因此需要增加 `origin_name` 参数，并在构造 `MsgInfo` 时传入；所有调用者也要把历史 JSON 中的 `origin_name` 继续传入。否则文件下载完成前创建的占位文件消息仍没有原始文件名：`D:\workSpace\project\TianChat\tcpmgr.cpp:1257-1277`。

## 2026-08-06 接收端文件预览显示

- **已确认**：`FileBubble` 本身会显示传入的 `MsgInfo::_preview_pix`；发送端的“系统图标、文件名、大小”是在 `MessageTextEdit::getFileIconPixmap()` 中绘制的，而接收端历史/实时通知目前使用 `CreateLoadingPlaceholder()`，因此只会显示通用占位图：`D:\workSpace\project\TianChat\messagetextedit.cpp:285-322`、`D:\workSpace\project\TianChat\tcpmgr.cpp:794-840`、`:1150-1183`。
- **设计结论**：接收端没有发送者的本地路径，不能直接复用只接受路径的私有 `getFileIconPixmap()`。应抽出一个接收发送两端都能调用的预览生成函数，输入 `origin_name` 和 `total_size`，内部按扩展名获取系统图标并绘制文件名/大小；历史占位、历史已存在文件、实时通知三条路径都使用它。`CreateLoadingPlaceholder()` 不需要修改，`FileBubble` 也不需要修改。
- **最终位置**：该公共预览函数应放在 `TianChat/global.h/.cpp`，例如 `CreateFilePreviewPixmap(file_name, file_size)`。发送端从本地路径取得文件名和大小后调用，接收端使用 `origin_name` 和 `total_size` 调用；这样 `TcpMgr` 可在构造 `MsgInfo` 时生成预览，`ChatPage` 只负责把 `_preview_pix` 交给 `FileBubble`。
- **格式化细节**：文件大小格式化也应放入 `global.h/.cpp` 的 `FormatFileSize(qint64)`，发送端 `MessageTextEdit::getFileIconPixmap()` 和接收端预览函数共同调用；当前旧实现的 `1024 * 1224` 是边界判断笔误，应统一为 `1024 * 1024`：`D:\workSpace\project\TianChat\messagetextedit.cpp:324-346`。

## 2026-08-06 文件大小持久化

- **已确认**：历史聊天记录当前只返回 `content`、`msg_type` 等字段，没有文件总大小；如果接收端本地文件尚未下载，仅凭 `origin_name` 无法生成与发送端一致的“文件名 + 大小”预览。
- **推荐设计**：在 `chat_message` 增加 `file_size BIGINT UNSIGNED NOT NULL DEFAULT 0`，发送图片/文件元数据给 ChatServer 时同时携带 `total_size`；ChatServer 在 `ChatMessage`、`DealChatImgMsg()`/`DealChatFileMsg()`、`MysqlDao::AddChatMsg()`、`LoadChatMsg()`/`GetChatMsg()` 中保存和返回它。客户端写入 `MsgInfo::_total_size` 后即可在下载前生成预览。
- **边界**：ResourceServer 的 `total_size` 适合传输过程和实时通知，但不能替代聊天记录中的持久字段；否则历史消息只能先显示占位图，等下载完成后才能补全大小。
- **客户端字段边界**：`MsgInfo` 已有 `_total_size`，因此客户端不需要新增大小字段；历史消息读取服务端的 `file_size` 后直接写入 `_total_size`。新增字段只需要落在数据库和 ChatServer 的 `ChatMessage` 模型中。

## 2026-08-06 文件名与大小链路实现结果

- **本轮已修改**：ChatServer1 的 `ChatMessage`、两种 `AddChatMsg()`、`LoadChatMsg()`、`GetChatMsg()` 已加入 `file_size`；图片/文件建消息处理器读取客户端 `total_size`；历史 JSON 返回 `file_size`；文件实时通知返回 `origin_name`：`D:\workSpace\project\ChatServer\data.h:41-52`、`D:\workSpace\project\ChatServer\MysqlDao.cpp:887-1103`、`D:\workSpace\project\ChatServer\LogicSystem.cpp:907-1022`、`D:\workSpace\project\ChatServer\CSession.cpp:282-296`。
- **本轮已修改**：客户端图片/文件建消息 JSON 携带 `total_size`；历史文件消息和实时文件通知使用 `CreateFilePreviewPixmap()` 生成统一的系统图标、原始文件名和格式化大小预览；发送端原有预览也改为调用该公共函数：`D:\workSpace\project\TianChat\chatpage.cpp:599-657`、`D:\workSpace\project\TianChat\tcpmgr.cpp:731-840`、`:1151-1223`、`:1268-1293`、`D:\workSpace\project\TianChat\messagetextedit.cpp:285-289`、`D:\workSpace\project\TianChat\global.cpp:42-106`。
- **静态验证**：`git diff --check` 未发现空白错误；代理检查为 `[OK]`。Qt 客户端和 ChatServer1 尚未编译，数据库字段也需要先按用户提供的建表语句实际存在；编译和发送/历史加载回归仍待核验。
- **兼容处理**：由于用户表定义中的 `file_size` 允许为 NULL，ChatServer1 的历史查询使用 `COALESCE(file_size, 0)`，旧消息会以大小 0 返回，不会把 NULL 直接传给客户端：`D:\workSpace\project\ChatServer\MysqlDao.cpp:889-890`、`:1084`。
- **协议类型修正**：客户端 JSON 将 `total_size` 序列化为字符串，ChatServer1 的图片/文件建消息处理器已按 ResourceServer 现有方式使用 `asString()` 后 `std::stoull()`，不能直接调用 `asUInt64()`：`D:\workSpace\project\TianChat\chatpage.cpp:608`、`:657`、`D:\workSpace\project\ChatServer\LogicSystem.cpp:941`、`:996`。
- **最终审查修复**：补充了 `ID_FILE_CHAT_DOWN_INFO_SYNC_RSP` 的客户端处理器、文件气泡仅更新预览图的方法，以及 ResourceServer 文件同步错误回包；图片/文件同步响应 ID 已分别对应，`git diff --check` 通过：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1146-1216`、`D:\workSpace\project\TianChat\filebubble.h:72-75`、`D:\workSpace\project\TianChat\chatpage.cpp:406-410`、`D:\workSpace\project\ResourceServer\LogicWorker.cpp:863-956`。
- **最终验证边界**：独立子智能体复审后未发现新的确定性编译错误；qmake 仍因本机没有可用的 MSVC `cl` 失败，ChatServer1/ResourceServer 也没有可用的 VS2022 编译器入口，因此完整编译和运行回归待用户在配置好 VS2022/Qt 工具链后执行。ChatServer2 按此前范围暂未同步。

## 2026-08-06 JsonCpp API 纠错

- **错误事实已撤销**：此前错误使用了当前项目 JsonCpp 不存在的 `Json::Value::isUInt64()`、`asUInt64()` 和 `Json::UInt64`。实际依赖头文件为 `D:\cppsoft\libjson\include\json\value.h`，只提供 `isUInt()`、`asUInt()`，`D:\cppsoft\libjson\include\json\forwards.h` 中的 `Json::UInt` 也是 32 位。
- **当前实现**：`ChatServer/LogicSystem.cpp::ParseFileSize()` 只使用项目已有的 `asString()` 和严格的 `std::stoull()`；历史响应把 `file_size` 序列化为字符串，避免依赖不存在的 64 位 JsonCpp API：`D:\workSpace\project\ChatServer\LogicSystem.cpp:16-28`、`:932-934`。

## 2026-08-06 文件完成通知 1059

- **已确认**：`1059` 是 `ID_NOTIFY_FILE_CHAT_MSG_REQ`，表示 ChatServer 在文件资源上传完成后，通过聊天连接通知接收端创建文件聊天消息；ChatServer 在 `CSession::NotifyChatFileRecv()` 中发送该 ID：`D:\workSpace\project\ChatServer\CSession.cpp:284-298`。
- **客户端现状**：`TcpMgr` 已注册该 ID 的 handler，并在其中创建下载任务、发出 `sig_file_chat_msg`，再向 ResourceServer 请求下载信息：`D:\workSpace\project\TianChat\tcpmgr.cpp:1158-1238`。`FileTcpMgr` 只负责资源连接，当前没有 1059 handler：`D:\workSpace\project\TianChat\filetcpmgr.cpp:167-176`。
- **待核验问题**：运行日志出现 `not found id [1059]` 时，不能仅凭日志判断是哪个管理器打印的，因为 `TcpMgr::handleMsg()` 和 `FileTcpMgr::handleMsg()` 的日志文本相同；需要区分输出来源并确认运行的客户端可执行文件包含最新的 `TcpMgr` handler。该判断目前属于运行环境排查结论，不能据此断言当前源码缺少 handler。

## 2026-08-06 文件下载完成后的预览覆盖

- **已确认问题**：文件历史加载时由 `TcpMgr` 使用 `CreateFilePreviewPixmap(origin_name, total_size)` 生成包含系统图标、文件名和大小的完整预览；但下载完成后，`ChatThreadData::DownloadFileFinished()` 的 `FILE_MSG` 分支又使用 `QFileIconProvider::icon(file_info).pixmap(40, 40)` 覆盖 `_preview_pix`，因此完整预览会退化成单独的系统图标：`D:\workSpace\project\TianChat\userdata.cpp:111-119`。
- **调用关系**：`ChatDialog::slot_download_finish()` 先调用 `ChatThreadData::DownloadFileFinished()`，再调用当前会话的 `ChatPage::DownloadFileFinished()`；后者的 `FileBubble::setDownloadFinish()` 会读取 `_preview_pix` 并重新设置气泡图片：`D:\workSpace\project\TianChat\chatdialog.cpp:1148-1162`、`D:\workSpace\project\TianChat\chatpage.cpp:441-459`、`D:\workSpace\project\TianChat\filebubble.cpp:185-196`。
- **修复方向**：文件下载完成后应继续根据 `MsgInfo` 中的 `_origin_name` 和 `_total_size` 调用 `CreateFilePreviewPixmap()`，而不是用下载路径重新生成单独图标；图片分支继续读取真实文件内容。该结论已由当前源码确认，尚未修改源码。

## 2026-08-06 文件预览大小显示核验

- **已确认**：截图中的两条文件消息名称不同，分别是 `C++进度参考.pdf` 和 `01项目启动.pdf`，因此显示为 `828.13 KB` 与约 `1.17 MB` 不代表同一个文件传输前后大小不一致。
- **源码事实**：`FormatFileSize()` 会按 1024 进制返回带单位的字符串，`CreateFilePreviewPixmap()` 会把该字符串绘制到预览图：`D:\workSpace\project\TianChat\global.cpp:42-64`、`:71-105`。如果运行界面确实只显示 `1.17` 而没有 `MB`，待核验运行的客户端是否为最新构建产物，或 `FileBubble` 显示时是否裁切了预览图。

## 2026-08-06 文件传输阶段完成

- **当前结论**：用户确认文件传输主逻辑已完成，后续工作从新增协议/字段转为联调回归和问题收敛。
- **下一阶段重点**：先验证成功路径和会话边界，再验证暂停、断线、失败回包、重试和任务表清理；ChatServer2 暂按范围延后同步。
- **考核结果**：文件传输主链路可进入回归阶段；失败恢复和双节点一致性仍未标记为已掌握或已完成。

## 2026-08-06 后续完善规划

- **当前决策**：暂不优先重构 MD5 计算线程。当前大文件拖入时虽然 GUI 有同步计算，但用户仍能继续发送消息，说明它不是当前主流程阻塞点；后续可将 MD5 和大图解码移入工作线程。
- **阶段一：功能收敛**：补齐上传/下载失败状态、错误回包、任务表清理、重试入口和退出时停止队列/关闭 socket/等待网络线程。
- **阶段二：跨节点一致性**：确认 ChatServer1 的文件链路稳定后，再同步 ChatServer2 的协议、数据库字段、历史消息和实时通知。
- **阶段三：最小日志治理**：先删除或限制完整 Base64 输出，保留消息 ID、请求 ID、文件名、序号、错误码和状态；不立即建设复杂日志框架。
- **阶段四：工程优化**：再处理 MD5/大图异步计算、输入校验、资源命名和其他健壮性问题。
- **当前建议**：下一项先做“传输失败与重试”，完成后再处理优雅退出；完整日志系统延后到功能回归稳定之后。

## 2026-08-06 面试导向的优先级

- **最高价值：可靠传输**：围绕失败回包、状态机、确认序号、重试和任务清理，能够展示协议设计、异常路径和状态一致性，而不是只展示成功路径。
- **第二价值：可观测性**：建设结构化日志，至少包含时间、线程、请求 ID、文件唯一名、消息 ID、序号、状态和错误码；重点是支持定位一次传输失败，而不是简单替换 `qDebug()`。
- **第三价值：优雅退出**：展示 Qt 网络线程、发送队列、socket 和线程生命周期的协调，解决退出时残留任务和日志刷屏问题。
- **较低优先级：MD5 异步化与 ChatServer2 同步**：MD5 异步化偏性能优化，ChatServer2 同步偏重复迁移，面试表达价值低于可靠性和可观测性。
- **当前推荐任务**：先实现“文件传输失败/重试 + 最小结构化日志”，再处理优雅退出；这样可以形成一个完整的面试主题：如何设计可恢复、可诊断的文件传输系统。

## 2026-08-06 暂停后继续上传异常

- **已确认原因**：首次上传的 `BatchSend()` 将 `trans_size` 和 `total_size` 序列化为字符串：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1370-1372`；暂停后 `slot_continue_upload_file()` 却直接把数值写入 JSON：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1454-1456`。
- **服务端证据**：ResourceServer 的 `ID_FILE_CHAT_CONTINUE_UPLOAD_REQ` 处理器使用 `root["total_size"].asString()` 和 `root["trans_size"].asString()`：`D:\workSpace\project\ResourceServer\LogicWorker.cpp:768-780`。当客户端发送 JSON 数字时，当前 JsonCpp 的 `asString()` 会抛出异常，异常最终被 Visual Studio 的 `GSHandlerCheck` 捕获并中断。
- **最小修复方向**：让续传请求与首次上传保持同一协议类型，使用 `QString::number(...)` 序列化 `trans_size` 和 `total_size`；服务端后续再补充类型校验和错误回包，避免非法请求直接抛异常。

## 2026-08-06 大文件拖入输入框卡顿

- **已确认原因**：`MessageTextEdit::dropEvent()` 直接调用 `insertFromMimeData()`，拖放处理在 GUI 线程同步执行：`D:\workSpace\project\TianChat\messagetextedit.cpp:88-93`。
- **普通文件路径**：`insertFiles()` 在插入预览前调用 `calculateFileHash(url)`，该函数以 1 MB 分块读取整个文件并计算 MD5，但没有切换到工作线程，因此大文件会持续阻塞 UI：`D:\workSpace\project\TianChat\messagetextedit.cpp:174-211`、`D:\workSpace\project\TianChat\global.cpp:109-126`。
- **图片路径**：`insertImages()` 除了同步计算 MD5，还同步执行 `QImage image(url)` 解码原图，再进行缩放：`D:\workSpace\project\TianChat\messagetextedit.cpp:122-171`。
- **修复方向**：后续应把 MD5 计算和大图解码移出 GUI 线程，并在完成后回到 GUI 线程插入预览和更新元数据；当前文件传输线程只负责点击发送后的网络传输，不能解决拖入时的同步计算卡顿。

## 2026-08-06 客户端退出时控制台刷出大量字符

- **已确认**：这些字符不是退出时新生成的乱码，而是文件下载响应中的 Base64 数据。`FileTcpMgr` 的 `readyRead` 回调会把完整 `messageBody` 输出，图片/文件下载响应 handler 也会把完整 `data` 输出：`D:\workSpace\project\TianChat\filetcpmgr.cpp:15-51`、`:910-912`、`:1028-1030`。
- **退出时放大原因**：即使文件已经传输完成，最后一个下载响应仍携带最后一块 Base64 数据；`readyRead` 和下载响应 handler 在判断完成状态前就打印完整包，因此窗口关闭到进程真正结束之间，仍可能处理最后一个已到达或排队的响应。进程真正结束后不会继续执行 C++ 代码，Qt Creator 控制台也可能只是保留了退出前已经输出的内容。另一个独立问题是 `MainWindow` 析构函数只删除 UI：`D:\workSpace\project\TianChat\mainwindow.cpp:36-39`，`main.cpp` 也没有连接 `QCoreApplication::aboutToQuit` 来关闭两个 socket。
- **修复方向**：调试日志只输出消息 ID、长度和必要元数据，不输出完整 Base64；退出流程再显式停止发送队列、关闭两个 socket，并等待网络线程结束。日志刷屏与文件传输协议本身是两个独立问题。

## 2026-08-07 失败任务与下载错误提示设计

- **下载错误处理位置**：`FileTcpMgr` 的 `ID_FILE_CHAT_DOWN_RSP` handler 发现本地文件打开/写入失败后，将任务设置为 `TransferState::Failed`，通过 `sig_transfer_failed` 交给 `ChatDialog` 的 UI 线程提示用户；当前实现位于：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1028-1143`。
- **UI 状态同步**：仅修改共享 `MsgInfo` 的状态不足以让气泡切换失败图标；`ChatPage::UpdateFileProgress()` 现在同步气泡状态，`ChatDialog` 的失败信号连接位于：`D:\workSpace\project\TianChat\chatpage.cpp:394-413`、`D:\workSpace\project\TianChat\chatdialog.cpp:202-203`。
- **任务表设计**：不需要额外创建失败队列。`UserMgr::_name_to_msg_info` 已经保存传输任务，`Failed` 状态可以表示失败任务；网络层 `_send_queue` 保存的是待写入 socket 的字节块，不适合保存文件任务。
- **调度规则**：`GetFreeUploadFile()`/`GetFreeDownloadFile()` 现在只选择 `TransferState::None` 且方向匹配的任务：`D:\workSpace\project\TianChat\usermgr.cpp:530-564`。失败任务只能由用户点击重试后恢复为 `Uploading`/`Downloading`。

## 2026-08-07 下载失败处理实现

- **当前进度**：已实现普通聊天文件下载的本地打开/写入失败处理。`ID_FILE_CHAT_DOWN_RSP` 在 `QFile::open()` 失败或 `write()` 写入字节数不完整时，将任务重置到第 1 块、清零本地进度、设置 `TransferState::Failed`，保留任务表记录并通过进度信号和失败信号通知上层：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1028-1143`。
- **用户提示链路**：新增 `FileTcpMgr::sig_transfer_failed()`，由 `ChatDialog` 连接并在 UI 线程显示 `QMessageBox::warning()`；提示优先使用 `_origin_name`，没有原始名称时回退到 `_unique_name`：`D:\workSpace\project\TianChat\filetcpmgr.h:65-77`、`D:\workSpace\project\TianChat\chatdialog.cpp:202-203`、`:1169-1180`。
- **状态同步链路**：`ChatThreadData::UpdateProgress()` 现在同步 `_transfer_state`，`ChatPage::UpdateFileProgress()` 同时更新 `PictureBubble/FileBubble` 的进度和显示状态；两个气泡的 `setMsgInfo()` 都能恢复 `Failed` 状态，因此切换会话后仍能显示重试覆盖层：`D:\workSpace\project\TianChat\userdata.cpp:72-92`、`D:\workSpace\project\TianChat\chatpage.cpp:394-413`、`D:\workSpace\project\TianChat\filebubble.cpp:159-187`、`D:\workSpace\project\TianChat\picturebubble.cpp:158-186`。
- **重试与调度**：失败任务仍保留在 `UserMgr::_name_to_msg_info` 中；`GetFreeUploadFile()`/`GetFreeDownloadFile()` 只自动选择 `TransferState::None` 任务，失败任务由现有气泡重试入口恢复。`slot_continue_download_file()` 根据 `MsgType` 分别发送 `ID_IMG_CHAT_DOWN_REQ` 或 `ID_FILE_CHAT_DOWN_REQ`，避免文件重试误走图片协议：`D:\workSpace\project\TianChat\usermgr.cpp:530-564`、`D:\workSpace\project\TianChat\filetcpmgr.cpp:1491-1543`。
- **本轮纠正的理解**：`ID_DOWN_LOAD_FILE_RSP` 使用的是头像等普通资源的 `DownloadInfo`，不能直接写入 `MsgInfo` 的传输状态；聊天文件失败逻辑必须定位在 `ID_FILE_CHAT_DOWN_RSP`。本轮误命中的头像处理器已撤回，当前差异只保留聊天文件路径。
- **遗留疑问/风险**：当前只处理本地文件打开和写入失败；JSON 解析失败、资源服务器错误回包、socket 断线和上传失败的用户提示仍未统一。重试策略是从第 1 块重新下载，尚未做断点级本地文件校验。
- **下一步建议**：先在 Qt/VS 环境做手动回归：制造不可写下载目录、验证状态变为 `Failed`、弹出提示、点击气泡后重新走文件下载请求；再处理资源服务器错误回包和结构化日志。
- **考核结果**：本轮完成功能实现和静态检查，`git diff --check` 通过；客户端已用 Qt 6.8.3 MSVC2022 的 `qmake + nmake` 编译成功，ChatServer1 已用 Visual Studio 2022 的 MSBuild 直接编译 `ChatServer.vcxproj` 成功，但尚未完成端到端验证。失败处理模块暂不标记为已掌握。按要求启动了只读子智能体审查，但其多次超时后被关闭，未返回独立 findings，因此不能把它记为审查通过。

## 2026-08-08 下载写入失败时的进度语义

- **当前代码行为**：`ID_FILE_CHAT_DOWN_RSP` 处理器先把服务端返回的 `current_size` 写入 `_current_size`/`_rsp_size`，只有本地 `QFile::open()` 或完整写入失败时，才把 `_seq`、`_last_confirmed_seq`、`_current_size` 和 `_rsp_size` 重置为 0，并设置 `TransferState::Failed`：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1066-1074`、`:1093-1123`。
- **语义修正**：清零不是在宣称磁盘上绝对没有字节，而是把任务的“下一次重试起点”重置为第 1 块。当前 `slot_continue_download_file()` 会按 `_seq` 和 `_current_size` 重新请求，序号 1 的写入模式是 `QIODevice::WriteOnly`，因此重试会从头覆盖文件：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1082-1090`、`:1511-1541`。
- **边界与风险**：如果未来改成断点续传，就不能无条件清零；应保留最后一个完整落盘块的偏移，并保证重试不会把局部写入或旧文件尾部当成有效内容。当前实现选择“失败后从头重试”，所以清零在该策略下自洽，但不代表通用的失败处理方案。

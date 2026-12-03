# TianChat 学习档案

> 本档案只保留当前有效的学习状态和源码结论。项目事实以当前源码为准；行号在引用前重新核验。

## 当前进度

- **学习范围**：TianChat 源码学习，不处理博客、博客工具、页面结构或无关重构。
- **当前阶段**：2026-12-03用户要求暂不回忆项目，功能开发前先统一两套根ChatServer并验证编译运行。当前代码已统一，Debug/x64的.sln构建、真实TCP/RPC及正常退出验证通过，详见docs/chatserver-unification-2026-12-03/README.md。之后按实际功能回归推进，不继续大段复习或自动先做登录UI修复。
- **当前断点**：资源消息功能与各服务 Logger 接入记录见下文；2026-12-01 已核实用户优化的队列消费代码在 ChatServer2 根目录，并按授权同步其队列/停止修正到 ChatServer1。两套根目录项目 Debug/x64 实际编译链接及受控队列回归已通过；不再沿用“当前完全一致”或“均未编译”的旧总览，其他服务构建与端到端回归状态须分别核对。
- **学习方式**：实现审查与联调优先。用户自己修改源码，我负责定位问题、解释数据流和给出最小修改方向；不重复追问已经掌握的函数细节。
- **下一步**：完成统一结果交付后进入实际功能回归，成功登录/消息/文件传输尚需分别验证；两个节点本轮通过的是隔离Redis下登录错误响应、离线RPC及退出。旧登录按钮静态疑点保留，不自动先实施。用户认可现有调试输出可转换DEBUG，保留诊断用途，不恢复配置/凭据/正文整段打印。

## 2026-12-03 两套根ChatServer统一与运行验证

- 用户明确授权统一并编译运行。45个公共源码/协议/工程文件字节一致；采用node1完整结构化日志及两边已有队列修正，保留node2显式服务指针reset；元数据统一C++17、GUID和实际OutDir依赖复制。不同节点的config.ini与端口/名称分别保留，旧嵌套工程未动，用户其他未提交改动保留，未提交推送。
- 两套.sln Debug/x64/MSVC19.42实际重建成功，现有编译/第三方PDB警告保留；队列6项与ConfigMgr虚构密码输出回归通过（node2先失败后通过）。真正启动两节点，隔离Redis下TCP缺uid/错token各返回预期1006/1011、1006/1010；gRPC离线文件通知回显message_id，两套Ctrl+C退出0。原始配置哈希一致，无业务MySQL表访问。
- 本次实际范围与可重复脚本见docs/chatserver-unification-2026-12-03/README.md、tests/chatserver_runtime/verify.ps1。只读独立审查无阻断项。正常运行测试不等于Qt全链路、成功登录、聊天/跨节点/资源传输或性能已通过；Release/Win32未验证。reset仅释放一个所有者，不保证析构日志在Logger停止前发生。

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

- **两个 ChatServer Visual Studio 解决方案配置**：`ChatServer` 和 `ChatServer2` 的 `.sln` 项目实例 GUID 都是 `{928E91D5-6A12-493B-B1E1-363C88786DAF}`，但各自 `ChatServer.vcxproj` 的 `<ProjectGuid>` 都是 `{E199730B-6F1C-46A4-B8E4-AE475D50D317}`。两套 `.sln` 的配置映射都仍绑定前者，Visual Studio 可能在生成前报 `FindActiveProjectCfgName` / `E_UNEXPECTED`；尚未修改该配置：`D:\workSpace\project\ChatServer\ChatServer.sln:6-23`、`D:\workSpace\project\ChatServer\ChatServer.vcxproj:21-26`、`D:\workSpace\project\ChatServer2\ChatServer.sln:6-23`、`D:\workSpace\project\ChatServer2\ChatServer.vcxproj:21-26`。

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
- **多 ChatServer 节点**：当前 `ChatServer2` 根目录已注册 `ID_FILE_CHAT_MSG_REQ` 并绑定 `DealChatFileMsg()`；本轮目录级哈希对比确认其业务源码与 ChatServer1 根目录一致，仍需在编译和端到端联调时核对运行配置和实际行为：`D:\workSpace\project\ChatServer2\LogicSystem.cpp:122-128`。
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
- **当前断点**：资源消息功能与各服务 Logger 接入记录见下文；2026-12-01 已核实用户优化的队列消费代码在 ChatServer2 根目录，并按授权同步其队列/停止修正到 ChatServer1。两套根目录项目 Debug/x64 实际编译链接及受控队列回归已通过；不再沿用“当前完全一致”或“均未编译”的旧总览，其他服务构建与端到端回归状态须分别核对。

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
- **最终验证边界**：独立子智能体复审后未发现新的确定性编译错误；qmake 仍因本机没有可用的 MSVC `cl` 失败，ChatServer1/ResourceServer 也没有可用的 VS2022 编译器入口，因此完整编译和运行回归待用户在配置好 VS2022/Qt 工具链后执行。该记录形成时 ChatServer2 尚未同步，后续已通过根目录静态对比确认业务源码同步；嵌套旧目录仍存在，见最新核验记录。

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
- **阶段二：跨节点一致性**：已完成 ChatServer2 根目录协议、数据库字段、历史消息和实时通知源码的静态同步；仍需验证两个节点的独立配置、编译产物和端到端行为。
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
- **考核结果**：本轮完成功能实现和静态检查，`git diff --check` 通过；客户端已用 Qt 6.8.3 MSVC2022 的 `qmake + nmake` 编译成功，ChatServer1 已用 Visual Studio 2022 的 MSBuild 直接编译 `ChatServer.vcxproj` 成功；用户随后报告三端已编译运行并完成基本测试，但具体运行日志和测试矩阵待留档，因此失败处理模块暂不标记为完全掌握。按要求启动了只读子智能体审查，但其多次超时后被关闭，未返回独立 findings，因此不能把它记为审查通过。

## 2026-08-08 下载写入失败时的进度语义

- **当前代码行为**：`ID_FILE_CHAT_DOWN_RSP` 处理器先把服务端返回的 `current_size` 写入 `_current_size`/`_rsp_size`，只有本地 `QFile::open()` 或完整写入失败时，才把 `_seq`、`_last_confirmed_seq`、`_current_size` 和 `_rsp_size` 重置为 0，并设置 `TransferState::Failed`：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1066-1074`、`:1093-1123`。
- **语义修正**：清零不是在宣称磁盘上绝对没有字节，而是把任务的“下一次重试起点”重置为第 1 块。当前 `slot_continue_download_file()` 会按 `_seq` 和 `_current_size` 重新请求，序号 1 的写入模式是 `QIODevice::WriteOnly`，因此重试会从头覆盖文件：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1082-1090`、`:1511-1541`。
- **边界与风险**：如果未来改成断点续传，就不能无条件清零；应保留最后一个完整落盘块的偏移，并保证重试不会把局部写入或旧文件尾部当成有效内容。当前实现选择“失败后从头重试”，所以清零在该策略下自洽，但不代表通用的失败处理方案。

## 2026-08-08 不可写下载目录与内存错误的区分

- **源码语义**：普通文件下载先用 `QFile::open()` 打开目标文件，随后检查 `write()` 返回的字节数；目录不存在、权限不足、目标文件只读、路径非法或文件被占用，都可能进入文件打开/写入失败分支：`D:\workSpace\project\TianChat\filetcpmgr.cpp:1075-1123`。
- **概念区分**：这类失败属于操作系统文件 I/O 失败，不等于内存不足。内存不足通常发生在 Base64 解码或缓冲区分配阶段，当前代码没有把它统一转换成 `sig_transfer_failed`，属于待核验的健壮性边界。
- **安全测试方式**：不必修改系统 ACL 或制造真实磁盘满。可以在测试环境让下载目标的父目录不存在，或让目标文件预先存在且设置为只读，观察 `QFile::errorString()`、`TransferState::Failed` 和失败提示；测试后删除测试文件并恢复属性。该测试验证的是打开失败路径，不等同于覆盖所有磁盘/内存异常。

## 2026-08-08 日志架构讨论

- **当前源码线程事实**：客户端有 UI 主线程、`TcpMgr` 专用线程和 `FileTcpMgr` 专用线程；两个网络管理器分别通过 `TcpThread` 与 `FileTcpThread` 移动到独立 `QThread`：`D:\workSpace\project\TianChat\tcpmgr.cpp:1375-1384`、`D:\workSpace\project\TianChat\filetcpmgr.cpp:1566-1574`。
- **当前设计结论**：第一版日志采用同进程专用日志线程和线程安全队列，不引入独立日志进程。进程内日志线程足以把文件 I/O 从 UI、聊天网络和文件网络线程中隔离；独立进程还需要 `QLocalSocket`/命名管道等 IPC、启动监控和退出协调，当前项目没有足够需求支撑这项复杂度。
- **可靠性边界**：日志线程只能保证已经从业务线程进入日志队列的记录按顺序写入；进程在队列消费前崩溃时仍可能丢失日志。普通日志可异步写入，错误/关键日志应写入后立即 `flush()`；`flush()` 也不等于断电级持久化，后者需要平台相关的文件同步操作。
- **日志内容范围**：优先记录时间、级别、当前线程、请求 ID、消息 ID、文件唯一名、序号、传输状态、进度和错误信息；禁止记录完整 Base64、完整文件内容、token 或密码。当前 `TcpMgr`/`FileTcpMgr` 仍有直接输出完整消息体的调用，后续接入日志时需要优先收敛：`D:\workSpace\project\TianChat\tcpmgr.cpp:15-51`、`D:\workSpace\project\TianChat\filetcpmgr.cpp:15-51`。
- **待决定细节**：日志文件按客户端/服务端进程分别保存，并按日期或大小滚动；普通日志、错误日志的同步策略和队列满时的丢弃策略需要在实现前确定。

## 2026-08-08 日志单例接口设计

- **用户方案**：日志单例内部拥有专用写线程，提供 `FlushWrite` 和 `normalWrite` 两个入口；调用方只提交日志内容，写线程不理解业务字段，只负责顺序写入文件。
- **接口语义修正**：`normalWrite` 应为非阻塞入队；`FlushWrite` 应在队列中插入带确认的屏障，等待屏障前的日志写入并完成 `QFile::flush()` 后再返回，否则“立即刷写”无法被调用者确认。建议让 `FlushWrite` 返回写入/刷写是否成功。
- **批量策略**：`normalWrite` 除了累计字节达到阈值，还需要按时间触发刷写，避免低频日志永远停留在内存；队列需要设置上限，普通日志在过载时可以丢弃或合并，关键日志不能静默丢失。
- **生命周期策略**：程序退出时先停止接收新日志，再等待队列排空、执行最终 `flush()` 并关闭文件；不能依赖单例静态析构顺序。`FlushWrite` 不能从日志线程自身调用，否则等待确认会死锁。
- **顺序规则**：日志需要保证“进入队列后的顺序”。多个业务线程同时产生日志时，以它们在队列保护锁下完成入队的顺序作为全局顺序；不把不同线程的调用时间强行解释成绝对先后。`FlushWrite` 作为屏障，先写完屏障前已排队的普通日志，再写入关键日志并 `flush()`；屏障之后新入队的日志属于下一批。

## 2026-08-08 客户端与服务端日志并发模型

- **客户端日志范围**：客户端也需要日志，但重点记录连接建立/断开、请求与回包 ID、文件任务状态、序号、进度和错误；不必记录大量 UI 点击或完整网络包。客户端的线程数量较少，统一入队锁的竞争可接受。
- **服务端线程事实**：ChatServer 的 `AsioIOServicePool` 为多个 `io_context` 创建线程处理网络事件：`D:\workSpace\project\ChatServer\AsioIOServicePool.cpp:4-15`；业务消息随后进入 `LogicSystem::_msg_que`，由 `_worker_thread` 消费，入队锁只保护 push 和通知：`D:\workSpace\project\ChatServer\LogicSystem.cpp:30-49`、`:57-90`。
- **并发方案结论**：第一版服务端仍使用一个有界线程安全日志队列和一个专用写线程。生产者锁内只完成序号分配、移动日志对象、入队和唤醒，字符串格式化、批量合并、文件写入和 `flush()` 全部在锁外；这比用时间戳 `set` 排序更直接可靠。
- **时间戳边界**：时间戳用于展示和跨进程关联，不用于决定同一进程内的严格顺序；多个线程可能拥有相同时间戳，系统时间还可能被校正。需要严格顺序时使用入队序号，队列锁本身即可确定顺序；用 `set` 排序还会引入等待窗口、重复时间戳和内存增长。
- **扩展方向**：只有在压测证明单队列锁成为瓶颈时，才考虑按线程分片的生产队列或双缓冲交换；分片后需要额外的全局序号和合并规则，不能再声称仅凭时间戳恢复精确业务顺序。

## 2026-08-08 ChatServer1 与 ChatServer2 同步核验

- **根目录源码结论**：`ChatServer2` 根目录除 `ChatServer.vcxproj`、`ChatServer.vcxproj.filters`、`config.ini` 和额外的 `LogicSystem.pp` 外，其业务源文件与 `ChatServer` 根目录逐文件 SHA-256 一致。已确认文件消息请求 ID、`DealChatFileMsg()`、`origin_name`/`file_size`、历史查询、文件通知 1059 和 gRPC 通知链均已同步：`D:\workSpace\project\ChatServer2\const.h:107-120`、`D:\workSpace\project\ChatServer2\LogicSystem.cpp:122-128`、`:998-1052`、`D:\workSpace\project\ChatServer2\MysqlDao.cpp:889-1103`、`D:\workSpace\project\ChatServer2\CSession.cpp:266-298`。
- **日志文件边界**：当前 `D:\workSpace\project\ChatServer\Logger.cpp` 和 `D:\workSpace\project\ChatServer\Logger.h` 是未跟踪的新文件，`ChatServer2` 根目录没有对应文件；因此日志实现尚未同步到 ChatServer2。上述业务源码哈希对比不包含这两个未跟踪文件。
- **配置差异结论**：`ChatServer2/config.ini` 使用 `chatserver2`、8091、50056，并把 `chatserver1:50055` 配置为对端；`ChatServer/config.ini` 使用相反的节点配置。这是双节点运行所需的差异，不是源码未同步：`D:\workSpace\project\ChatServer2\config.ini:9-29`。
- **遗留目录风险**：`ChatServer2/ChatServer/` 是另一个被 Git 跟踪的旧工程副本，关键文件与 ChatServer2 根目录不同；其 `const.h` 只有早期登录消息 ID，`LogicSystem::RegisterCallBacks()` 也只有登录回调：`D:\workSpace\project\ChatServer2\ChatServer\const.h:66-69`、`D:\workSpace\project\ChatServer2\ChatServer\LogicSystem.cpp:69-72`。当前根目录 `ChatServer2/ChatServer.vcxproj` 编译的是根目录源文件：`D:\workSpace\project\ChatServer2\ChatServer.vcxproj:133-181`；不要误打开嵌套目录下的旧 `.sln`。
- **工程配置风险**：两个节点的 `.sln` 都声明项目 GUID `{928E91D5-6A12-493B-B1E1-363C88786DAF}`，而各自 `.vcxproj` 的 `<ProjectGuid>` 都是 `{E199730B-6F1C-46A4-B8E4-AE475D50D317}`；两套工程都应在实际编译前核对 Visual Studio 是否因此报配置映射错误：`D:\workSpace\project\ChatServer\ChatServer.sln:6-23`、`D:\workSpace\project\ChatServer\ChatServer.vcxproj:21-26`、`D:\workSpace\project\ChatServer2\ChatServer.sln:6-23`、`D:\workSpace\project\ChatServer2\ChatServer.vcxproj:21-26`。
- **本轮状态**：只完成静态目录对比和关键链路核验，未修改 TianChat、ChatServer 或 ChatServer2 源码；ChatServer2 独立编译和双节点端到端联调仍待核验。

## 2026-08-08 日志单例初始化时机

- **当前源码状态**：`ChatServer/Logger.h/.cpp` 已形成第一版可运行实现，接口为 `Start(const LoggerConfig&)`、`Stop()`、`Write()` 和 `WriteAndFlush()`；前文的 `NormalWrite()`/`FlushWrite()` 只是早期讨论名称，不是当前源码接口：`D:\workSpace\project\ChatServer\Logger.h:80-104`、`D:\workSpace\project\ChatServer\Logger.cpp:49-178`。
- **现有单例行为**：项目的 `Singleton<T>::GetInstance()` 使用函数内 `std::once_flag` 和 `std::call_once`，第一次调用时构造 `T`，并且可以安全处理多个线程同时首次调用：`D:\workSpace\project\ChatServer\Singleton.h:6-22`。
- **设计结论**：`Logger` 可以沿用项目风格继承 `Singleton<Logger>`，但建议在 `main()` 读取配置后、创建 `AsioIOServicePool` 前显式调用一次。这样日志线程和日志文件在网络线程启动前就准备好，初始化时机确定，不让第一个网络线程承担首次打开文件和创建线程的成本：`D:\workSpace\project\ChatServer\ChatServer.cpp:20-36`。
- **生命周期边界**：不能只依赖单例的静态析构。当前 `ChatServer.cpp` 在网络和 gRPC 线程结束后显式调用 `Logger::Stop()`，Logger 拒绝新日志、排空队列、关闭文件并进入 `Stopped`；单例析构仍保留幂等 Stop 作为兜底：`D:\workSpace\project\ChatServer\ChatServer.cpp:149-159`、`D:\workSpace\project\ChatServer\Logger.cpp:117-137`。
- **取舍**：如果只使用懒初始化，线程安全本身没有问题，但首次日志可能发生在网络线程或程序退出路径中，启动日志可能丢失，生命周期也更难控制。因此本项目选择“单例访问 + `main()` 显式初始化”，而不是完全依赖第一次业务调用。

## 2026-08-08 日志结构草案核验

- **当前实现状态**：`LogItem` 和 `Logger.cpp` 已实现内容、级别、时间、线程、源码位置、序号、屏障 promise、双队列消费和文件写入；仍缺少 Visual Studio 编译与运行证据，不能把“源码实现完成”描述成“运行验证通过”：`D:\workSpace\project\ChatServer\Logger.h:44-78`、`D:\workSpace\project\ChatServer\Logger.cpp:181-811`。
- **参数结论**：`std::string&` 不合适，因为接口不会修改调用方字符串，也不能接收临时字符串。建议使用按值传递 `std::string content`，入队时移动到 `LogItem`；`coontent` 应修正为 `content`。如果队列有容量上限，普通写接口也可以返回 `bool` 表示是否成功入队。
- **命名结论**：当前服务端已有 `GetInstance()`、`SendData()` 等 PascalCase 风格，因此 `NormalWrite`、`FlushWrite` 可以保留；更直接的替代命名是 `Write` 与 `WriteAndFlush`。无论采用哪组名称，都必须明确普通写是异步入队，刷写写是等待完成。
- **`LogItem` 最小职责**：至少保存最终要写入文件的一行 `content`；为了记录和验证顺序，建议增加进程内入队 `sequence`。刷写接口还需要一个屏障/完成通知，例如带 `std::promise<bool>` 的屏障项；仅增加 `bool flush` 而没有完成通知，无法让 `FlushWrite()` 知道写入是否已经完成。
- **队列职责**：`_staging_queue` 由业务线程在 `_mutex` 保护下入队；日志线程在锁内把它交换到 `_processing_queue`，随后在锁外批量写入。`_processing_queue` 不应被生产者直接访问。两个队列的价值是缩短生产者持锁时间，而不是让刷写日志绕过普通日志。
- **必须补充的成员**：`std::condition_variable` 用于唤醒日志线程，`std::thread` 保存写线程，停止状态用于退出协调，日志文件对象和路径用于实际写入；如果采用有界队列，还需要队列容量、待写字节数和队列满载策略。
- **顺序与刷写规则**：严格保证日志进入队列后的 FIFO 顺序；并发线程的先后以获得队列锁并完成入队的顺序为准，不使用时间戳 `set` 排序。`FlushWrite()` 应作为队列屏障，先完成屏障前的普通日志，再写入该条关键日志并 `flush()`；屏障之后新入队的日志属于下一批。
- **工程接入事实**：当前 `ChatServer/ChatServer.vcxproj:133-173` 已加入 `Logger.cpp`、`Logger.h`，因此后续实现会参与 Visual Studio 编译；`ChatServer2` 当前仍没有对应日志文件，是否同步实现属于后续范围决定。
- **本轮考核结果**：已确认并实现“一个进程一个日志写线程 + 线程安全队列 + 普通写与屏障刷写”；线程退出、队列满载、文件打开失败和刷写失败仍缺少运行验证。

## 2026-08-08 FlushWrite 屏障与容量参数讨论

- **返回结果机制**：`FlushWrite()` 不能在入队后立即返回真实刷写结果。建议让刷写日志携带一个完成通知，例如 `std::promise<bool>`；调用方入队后等待对应 `future`，日志线程按 FIFO 写到该屏障、执行 `flush()`，再设置 `true` 或 `false`。这样没有轮询，返回时代表该屏障已经处理完成；日志线程自身不能调用 `FlushWrite()`，否则会等待自己而死锁。
- **失败与退出边界**：日志文件打开、写入或 `flush()` 失败时，屏障结果应为 `false`。`Stop()` 需要先停止接收新日志，再排空两个队列并唤醒所有等待中的屏障；被拒绝或无法处理的屏障必须返回 `false`，不能让调用方永久等待。
- **两个队列的总容量**：容量应按 `_staging_queue` 与 `_processing_queue` 的总待写字节数计算，而不是给两个队列分别分配上限。建议维护 `_pending_bytes`，入队增加、日志线程消费后减少；两个队列交换时不能把计数清零。
- **初始参数建议**：第一版服务端可以先使用总待写上限 `8 MiB`、普通批量刷写阈值 `64 KiB`、低流量定时刷写间隔 `200 ms`。这些是起步参数，不是固定标准；压测后如果写入频繁再把批量阈值调整到 `256 KiB`，不应在没有数据时凭感觉扩大队列。
- **队列满载策略**：普通日志超过 `8 MiB` 时返回 `false` 或丢弃并累计丢弃计数；`FlushWrite()` 不能静默丢弃，可以预留屏障空间或等待空间释放。若采用等待空间，必须处理 `Stop()` 和日志线程调用自身的边界。
- **当前源码对应状态**：条件变量、停止状态、日志文件对象、待写字节计数和屏障完成通知已经加入 Logger；队列满载、文件错误和停止期间屏障的真实行为仍待 Visual Studio 运行验证：`D:\workSpace\project\ChatServer\Logger.h:151-178`、`D:\workSpace\project\ChatServer\Logger.cpp:181-331`。

## 2026-08-08 LogItem 参数核验

- **参数含义纠正**：`LogItem` 当前只有一个业务控制布尔值 `_need_flush`：`true` 表示该项是刷写屏障。`std::promise<bool>` 中的 `bool` 是异步完成结果的类型，不是传给 `LogItem` 的第二个布尔变量。
- **上一轮示例的限制**：此前示例把一个尚未添加到 `LogItem` 的完成通知对象直接写进聚合初始化，不能直接套用；当前源码已经把 `std::shared_ptr<std::promise<bool>>` 作为 `LogItem` 字段，并由 `WriteAndFlush()` 等待对应 future：`D:\workSpace\project\ChatServer\Logger.h:54-77`、`D:\workSpace\project\ChatServer\Logger.cpp:192-248`。
- **此前草案问题的当前状态**：`LogItem` 构造函数当前已经使用 `_sequence(sequence)`；字符串参数和元数据字段的设计已在本轮继续调整，具体实现以当前 `Logger.h` 为准。

## 2026-08-08 日志第一版设计定稿候选

- **目标边界（已修正）**：第一版只负责单进程内把业务调用方提供的消息和通用元数据异步写入文件；Logger 不解析业务内容，但统一补齐时间、级别、线程、序号和源码位置，不排序时间戳、不引入独立日志进程；客户端、ChatServer1、ChatServer2 各自维护自己的日志文件，不能让两个进程并发写同一个文件。
- **公共接口建议**：建议使用 `bool Start(const std::string& path)`、`void Stop()`、`bool Write(std::string content)` 和 `bool WriteAndFlush(std::string content)`。`Write()` 返回“是否成功入队”，不代表已经落盘；`WriteAndFlush()` 返回“对应日志已经写入并完成 `flush()`”。如果第一版不处理普通日志丢弃，也可以暂时保留 `void Write()`，但有界队列下返回 `bool` 更诚实。
- **`LogItem` 建议字段**：`std::string message`、日志级别、调用时捕获的时间点、线程 ID、源码文件/行号/函数名、进程内入队序号 `uint64_t sequence`、一个 `bool need_flush`，以及仅刷写屏障使用的完成通知对象，例如 `std::shared_ptr<std::promise<bool>> completion`。`std::promise<bool>` 中的 `bool` 是结果类型，不是第二个屏障布尔字段。
- **参数与移动语义**：`LogItem` 构造参数使用 `std::string content`，初始化时移动到成员；当前 `_sequence(_sequence)` 是错误，应使用 `_sequence(sequence)`。调用方接口也按值接收字符串，以便右值直接移动入队。
- **队列流程**：业务线程在 `_mutex` 内分配序号、检查容量、将 `LogItem` 放入 `_staging_queue` 并通知；日志线程在锁内把暂存队列交换到 `_processing_queue`，随后在锁外独占消费。两个队列共用一个待写字节预算，生产者不访问消费队列。
- **刷写屏障**：`WriteAndFlush()` 创建 promise，把带 `need_flush=true` 和 completion 的 `LogItem` 放到普通队列末尾，然后等待对应 future；日志线程按 FIFO 写完屏障前内容、写入屏障日志、执行 `flush()`，最后设置 promise 结果。屏障不能走优先级队列，也不能由日志线程自身调用。
- **容量和批量参数**：建议第一版总待写字节上限为 `8 MiB`，按 `_staging_queue` 与 `_processing_queue` 的合计计算；普通批量刷写阈值先用 `64 KiB`，低流量定时刷写间隔先用 `200 ms`。这些是待压测的起始参数，不是源码事实；若压测显示 flush 过于频繁，再评估提高到 `256 KiB`。
- **满载策略**：普通 `Write()` 超过容量时返回 `false` 并累计丢弃计数；`WriteAndFlush()` 不得静默丢弃，可以为屏障预留空间或等待空间释放。等待时必须响应 `Stop()`，并禁止日志线程调用该接口。
- **文件与错误策略**：`Start()` 负责打开初始日志文件，打开失败返回 `false`；写入或 `flush()` 失败时，刷写屏障返回 `false`，普通日志通过 stderr 备用通道输出且不递归调用 Logger。第一版已经实现普通日志按日期/大小轮转和 Fatal 独立归档，文件路径由 Logger 根据配置生成。
- **生命周期策略**：服务启动时读取配置后、创建网络线程池前启动 Logger；服务退出时先停止网络和业务生产者，等待 gRPC/业务线程退出，再调用 `Stop()` 排空队列、完成屏障、关闭文件。`Stop()` 应可重复调用或至少明确只能由主线程调用。
- **验证范围**：仍需验证普通日志顺序、刷写接口返回时日志已写入、文件打开失败、写入失败、队列满载、Stop 时等待中的屏障不会永久阻塞；ChatServer2 尚未同步 Logger，因此两节点分文件属于后续范围。

## 2026-08-08 日志元数据职责重新决策

- **推荐分层**：业务调用方只提供业务消息、日志级别以及必要的请求 ID/消息 ID；宏或辅助函数负责捕获 `__FILE__`、`__LINE__`、`__FUNCTION__` 并把流式表达式拼成消息；Logger 在入队时捕获时间点和线程 ID，分配序号，在写线程中统一格式化并写文件。
- **时间戳时机**：时间应在业务调用进入 Logger 时捕获，而不是写线程真正消费时捕获，否则队列积压会让日志时间晚于真实事件。时间格式可以由写线程统一转换，建议所有服务使用同一时区和毫秒精度。
- **宏的边界**：宏不负责拼接时间、线程和级别前缀，也不直接操作队列；它只做一次 `ostringstream` 拼接并调用 Logger。应使用 `do { ... } while(false)` 形式，避免宏在 `if/else` 中产生语法问题；错误日志是否立即刷写应由单独的 flush 接口决定，不能让所有错误日志自动阻塞。
- **当前语言标准限制**：`ChatServer.vcxproj` 当前没有显式设置 C++20 `LanguageStandard`：`D:\workSpace\project\ChatServer\ChatServer.vcxproj:77-132`。因此第一版用 `__FILE__`、`__LINE__`、`__FUNCTION__` 捕获调用位置，不直接依赖 `std::source_location`；后续明确启用 C++20 后再评估替换。
- **方案取舍**：纯字符串 Logger 实现最简单，但会把时间、级别和源码格式复制到每个调用点；完全依赖 Logger 又会丢失调用位置。当前采用“轻量宏/辅助函数 + Logger 统一元数据和落盘”的混合方案，作为此前纯字符串方案的替代设计。

## 2026-08-08 LogItem 实现状态

- **本轮修改范围**：只修改 `ChatServer/Logger.h`，新增 `LogLevel`，并让 `LogItem` 保存消息、级别、调用时间、线程 ID、源码文件/行号/函数名、序号、刷写标志和 `std::promise<bool>` 完成通知；没有实现日志线程、文件写入或业务调用宏：`D:\workSpace\project\ChatServer\Logger.h:14-56`。
- **移动语义**：`LogItem` 现在按值接收 `std::string content`，通过 `std::move` 保存；`completion` 使用共享指针，使普通日志可以为空，刷写屏障可以携带完成通知。
- **验证状态**：已重新读取文件并执行 `git diff --check`，但当前命令环境没有可用的 MSVC、Clang 或 GCC，因此尚未完成 C++ 编译验证；`Logger.cpp` 已完成第一版实现，运行行为仍待核验：`D:\workSpace\project\ChatServer\Logger.cpp:1-820`。

## 2026-08-08 日志源码位置字段的生命周期

- **当前实现**：`LogItem` 使用 `std::string _file` 和 `std::string _function` 保存源码位置，队列项拥有自己的副本，不依赖调用方临时缓冲区生命周期：`D:\workSpace\project\ChatServer\Logger.h:50-74`。
- **设计取舍**：字符串所有权会增加少量拷贝，但适合跨线程异步消费；当前公共接口还没有宏，调用方可显式传入源码位置，后续再决定是否增加宏封装。

## 2026-08-08 Logger 停止、批量写入与文件滚动方案

- **停止状态结论**：不强制使用单独的原子布尔值。推荐用 `_mutex` 保护 `Running`、`Stopping`、`Stopped` 状态，因为“检查是否停止”和“是否允许日志入队”必须在同一把锁下完成；仅用原子变量会出现检查通过后 Stop 抢先执行、随后业务线程仍入队的竞态。条件变量仍需在状态变化后 `notify_all()` 唤醒工作线程和等待中的刷写调用。
- **写入线程职责**：业务线程只在锁内检查状态、分配序号、增加待写字节数、把 `LogItem` 放入暂存队列并通知；日志线程通过条件变量等待，交换到消费队列后在锁外执行格式化、写文件、批量刷写和文件滚动。
- **普通批量刷写条件**：普通日志达到累计 `64 KiB`，或距离上次刷写达到 `200 ms`，就执行一次 `flush()`；低流量时由定时唤醒保证日志不会无限停留在内存，高流量时由字节阈值减少频繁刷写。`WriteAndFlush()` 屏障不受这两个条件限制，必须立即刷写并返回真实结果。
- **队列容量条件**：暂存队列和消费队列合计维护 `_pending_bytes`，第一版上限建议为 `8 MiB`，可额外限制单条日志最大 `64 KiB`。普通日志超限返回失败并累计丢弃数；刷写屏障不能静默丢弃，应预留空间或等待空间释放，并在 Stop 时解除等待。
- **文件滚动与批量刷写的区别**：`64 KiB/200 ms` 只决定何时把内存缓冲刷到当前文件，不决定何时换文件。文件滚动建议由日期或文件大小触发：第一版可按 UTC 日期生成每个进程独立的日志文件，并增加 `100 MiB` 大小上限；满足任一条件时，由日志线程先刷写并关闭旧文件，再打开新文件。
- **文件失败状态**：打开、写入、刷写或滚动失败时设置 I/O 失败状态；`WriteAndFlush()` 返回 `false`，普通写入不应递归调用 Logger 记录错误，可保留计数并输出到备用错误通道。失败后的队列处理策略需在实现时明确，不能让等待中的 promise 永久不返回。
- **退出流程**：进入 `Stopping` 后拒绝新日志，但继续消费已有队列；队列排空后执行最终 `flush()`、完成剩余屏障、关闭文件，再标记 `Stopped`。当前 ChatServer 的网络停止和 gRPC 线程等待位于 `ChatServer.cpp:59-74`，Logger 的 `Stop()` 应放在所有可能产生日志的业务线程结束之后。
- **当前实现状态**：上述状态字段、条件变量、文件对象、待写字节统计、批量计数、I/O 失败状态和滚动逻辑已经加入 `Logger.h/.cpp`；当前只缺少本机编译和运行回归证据。

## 2026-08-08 Logger 状态机细节

- **用户理解判断**：用户对 `Running`、`Stopping`、`Stopped` 的基本职责理解正确：`Running` 接受并处理新日志；`Stopping` 拒绝新入队但继续消费已入队日志；队列排空、最终刷写和文件关闭后进入 `Stopped`。
- **状态数量建议**：三个状态会让“尚未启动”和“已经停止”都落在 `Stopped`，除非额外规定重启行为。第一版建议使用 `NotStarted`、`Running`、`Stopping`、`Stopped` 四个状态，并采用一次性生命周期：`NotStarted -> Running -> Stopping -> Stopped`，停止后不再重新启动同一个 Logger。
- **Start 行为**：只允许 `NotStarted -> Running`；重复 Start 不重复创建线程，处于 `Running`、`Stopping` 或 `Stopped` 时返回失败/无操作，具体返回策略在实现接口时确定。Start 应先确认日志文件打开成功，再启动工作线程。
- **Write 行为**：只有 `Running` 状态允许入队；`NotStarted`、`Stopping`、`Stopped` 均拒绝普通日志和刷写日志。状态检查与入队必须在同一把互斥锁内完成。
- **Stop 行为**：只允许从 `Running` 进入 `Stopping`；进入后唤醒工作线程和等待空间的调用方，拒绝新日志，继续处理两个队列；消费完后执行最终 `flush()`、处理屏障通知、关闭文件并进入 `Stopped`。重复 Stop 应具有幂等性；工作线程不能对自己执行 `join()`。
- **已入队的刷写请求**：如果 `WriteAndFlush()` 已经成功入队后才发生 Stop，不能直接丢弃，应由工作线程继续处理并唤醒其 promise；只有尚未入队或文件 I/O 失败时才返回 `false`。
- **当前源码边界**：`Logger.h` 已包含状态字段、条件变量、文件对象和空间等待条件；`ChatServer.cpp` 已把 Logger 的 Stop 放在网络和 gRPC 线程退出之后，剩余边界是 Visual Studio 编译和运行验证：`D:\workSpace\project\ChatServer\Logger.h:151-178`、`D:\workSpace\project\ChatServer\ChatServer.cpp:149-159`。

## 2026-08-08 Logger 文件轮转职责

- **用户理解判断**：用户关于“日志不能长期写入单个文件、分片应由 Logger 内部决定”的判断正确。外部调用方不应逐次传入当前文件名；否则文件命名、大小判断、日期判断和并发切换会分散到业务代码中。
- **Start 参数边界**：`Start()` 不应接收一个固定输出文件名，建议接收 `LoggerConfig`，其中包含日志目录、服务名、最大文件大小、轮转周期和保留策略。外部只提供部署配置，Logger 自己生成当前文件名并决定何时切换。
- **轮转条件**：普通批量刷写阈值和文件轮转阈值分离。建议在写入一条格式化日志前检查“当前文件大小 + 该行字节数”是否超过上限；日期变化也在下一条日志写入前触发轮转。轮转只由日志线程执行，先刷写并关闭旧文件，再打开新文件。
- **初始轮转参数**：第一版可按 UTC 日期生成进程独立日志文件，并设置单文件 `100 MiB` 上限；同一天因大小轮转时使用递增后缀，避免覆盖旧文件。服务名应作为文件名前缀，ChatServer1 和 ChatServer2 不写同一个文件。
- **边界条件**：单条日志不得无限增长，建议限制为 `64 KiB`，超过则拒绝或截断并记录计数；如果单条日志本身超过剩余文件空间，不应拆成两行，应先轮转后完整写入。打开新文件失败时不能删除旧文件，当前日志应进入 I/O 失败状态并让刷写请求返回 `false`。
- **保留策略**：仅轮转不等于磁盘可长期运行，还需要保留天数或总大小上限。第一版可选择保留最近 7 天或总日志目录不超过 `1 GiB`，清理动作只能由日志线程执行，并且先按文件名/时间确认目标是 Logger 自己生成的文件。
- **当前实现状态**：`Logger.h` 当前已经包含带 `LoggerConfig` 的 `Start()`、文件对象、轮转配置、当前文件大小、当前日期、文件序号和保留策略；真实文件轮转仍待 Visual Studio 运行验证：`D:\workSpace\project\ChatServer\Logger.h:85-178`、`D:\workSpace\project\ChatServer\Logger.cpp:399-648`。

## 2026-08-08 Logger 配置来源

- **源码事实**：`ConfigMgr::Inst()` 返回进程内配置单例，构造时从当前工作目录的 `config.ini` 读取 INI 内容：`D:\workSpace\project\ChatServer\ConfigMgr.cpp:2-11`、`D:\workSpace\project\ChatServer\ConfigMgr.h:72-75`。ChatServer 启动入口已经通过 `ConfigMgr::Inst()` 获取服务配置：`D:\workSpace\project\ChatServer\ChatServer.cpp:20-25`。
- **依赖方向结论**：Logger 不直接依赖 `ConfigMgr`。由 `main()` 读取 `[Logger]` 配置，转换并校验为 `LoggerConfig`，再传给 `Logger::Start()`；这样 Logger 只依赖普通配置对象，便于测试和复用。
- **建议配置字段**：日志目录、服务名、单文件最大字节数、日志目录最大总字节数、保留天数、普通刷写字节阈值和定时刷写毫秒数。文件名、当前文件序号、当前文件大小和轮转时机仍由 Logger 内部维护。
- **配置校验**：`ConfigMgr` 缺少字段时会返回空字符串：`D:\workSpace\project\ChatServer\ConfigMgr.h:29-42`。路径和服务名缺失应使 Logger 启动失败；大小、时间和保留天数缺失可以使用安全默认值，但解析失败、零值和过小值必须拒绝或回退，并输出明确错误。
- **配置生命周期**：第一版只在启动时读取一次，不支持运行时热重载；配置修改后重启服务生效。相对日志目录应基于服务启动工作目录解析，不能让每个业务调用点自行拼接路径。
- **剩余决策范围**：Logger 的核心架构已经确定，后续只需定稿 `[Logger]` 字段名、默认值、轮转清理失败策略和是否自动创建日志目录，然后进入实现与编译验证。

## 2026-08-08 Logger 启动失败策略

- **第一版策略**：如果日志目录创建失败、初始日志文件无法打开或配置无法校验，服务不应继续启动；`Logger::Start()` 应返回失败，`main()` 在创建网络线程池和启动业务服务前处理该结果。当前 `ChatServer.cpp` 在 `main():25` 已创建 `AsioIOServicePool`，日志初始化应放在这之前：`D:\workSpace\project\ChatServer\ChatServer.cpp:20-25`。
- **原因**：当前设计只有文件日志，没有可靠的备用日志通道。继续启动会造成服务表面正常运行、但关键错误无法留存，排查和运维风险更大；失败启动比静默丢日志更可控。
- **降级启动条件**：未来如果增加可靠的 `stderr`/控制台备用输出，并能明确提示“当前处于无文件日志模式”，可以考虑日志文件失败后继续启动。但这属于另一种显式降级策略，不能在没有备用通道时默认采用。
- **运行中失败**：服务启动后发生磁盘满、写入失败或轮转失败，不应直接终止网络服务；Logger 应标记 I/O 失败，`WriteAndFlush()` 返回 `false`，普通日志记录失败计数并尝试备用通道。启动失败与运行中失败采用不同策略。
- **当前源码状态**：`Logger::Start()` 当前返回 `bool`，`main()` 在创建网络线程池前处理启动失败并在启动成功后执行 `WriteAndFlush()`：`D:\workSpace\project\ChatServer\Logger.h:85`、`D:\workSpace\project\ChatServer\ChatServer.cpp:89-107`。

## 2026-08-08 Logger 启动日志与文件唯一性

- **启动顺序修正**：Logger 尚未启动前不能通过 Logger 写入“尝试启动日志系统”的文件日志。当前由 `main()` 读取配置、组装 `LoggerConfig`、调用 `Logger::Start()`；失败时使用 `std::cerr` 报告并直接退出；成功后再调用 `WriteAndFlush()` 写入“日志系统启动成功”。网络线程池在 Logger 成功后创建：`D:\workSpace\project\ChatServer\ChatServer.cpp::main()`，启动逻辑位于当前第 46-108 行。
- **文件命名职责**：日期目录只负责组织文件，不能单独保证唯一性。Logger 应根据服务名、UTC 日期、进程启动实例 ID 和分片序号生成文件名；外部只提供日志目录和服务名等配置，不传入当前文件名。
- **实例 ID 建议**：实例 ID 可以由进程 ID、启动时间和随机/递增部分组成；如果要严格保证并发创建不重名，最终创建文件时还应使用 Windows 独占创建语义，而不是只做“检查文件是否存在后再打开”的非原子判断。
- **时间来源区分**：日志行的时间戳在业务线程进入 Logger 时用 `std::chrono::system_clock` 捕获，表示事件发生时间；文件轮转日期由日志线程当前的 UTC 时间决定，避免队列跨午夜积压时反复打开旧日期文件。日期目录在首次写入或轮转时创建。
- **建议路径结构**：可以采用 `日志目录/服务名/YYYY-MM-DD/服务名_实例ID_分片序号.log`。单文件大小轮转时只递增分片序号，不覆盖已有文件；进程重启会生成新的实例 ID。
- **当前实现状态**：`Logger::Start()` 接收 `LoggerConfig`，启动成功日志、实例 ID、UTC 日期格式化、Windows 独占创建和文件路径生成均已实现；是否能在目标机器上正常创建文件仍待运行验证：`D:\workSpace\project\ChatServer\Logger.cpp:49-115`、`:453-527`、`:670-696`。

## 2026-08-08 Logger 分片序号、Fatal 保留与显眼告警

- **分片序号结论**：文件分片序号只需在当前 Logger 实例内存中维护，不必写入磁盘。每次服务启动生成新的实例 ID，文件名包含实例 ID 和分片序号；即使服务被守护进程重新拉起，新的实例 ID 也能避免与旧进程重名。最终创建文件仍应使用独占创建语义，内存序号不是唯一性保证的唯一来源。
- **存储空间错误范围**：不只是磁盘空间不足，还包括目录创建失败、权限不足、文件被占用、磁盘配额、路径无效和轮转后新文件打开失败。运维可能发现这些问题，但 Logger 仍必须检测、记录计数并通过备用通道告警。
- **Fatal 保留策略修正**：如果普通日志和 Fatal 日志混在同一个按文件轮转的文件中，就无法按日志级别删除旧内容。建议普通日志使用有大小/日期轮转和保留策略，Fatal 日志同时写入独立的 Fatal 归档文件；Fatal 归档不自动删除，但仍需监控磁盘空间并交给外部归档/运维处理，“永久保留”不等于允许无限撑满磁盘。
- **启动成功日志**：`Logger::Start()` 成功打开文件并启动线程后，`main()` 必须调用 `WriteAndFlush()` 写入启动成功日志；该调用失败时应停止 Logger 并拒绝启动网络服务，以验证完整写入链路。
- **颜色输出边界**：日志文件使用纯文本级别标签，例如 `[ERROR]`、`[FATAL]`，不写入 ANSI 颜色控制符；控制台备用输出可以对 Warning、Error、Fatal 使用醒目颜色，但只有确认输出目标是交互式终端时才启用颜色，避免污染重定向文件。
- **当前实现状态**：实例 ID、独占创建、Fatal 分流、磁盘空间清理和 stderr 降级告警已加入当前 `Logger.h/.cpp`；日志文件仍使用纯文本级别标签，没有 ANSI 颜色控制符，真实磁盘错误场景待运行验证。

## 2026-08-08 Logger 第一版实现核验

- **本轮实现范围**：只实现 ChatServer1，未修改 ChatServer2 和客户端。`Logger` 现在包含 `NotStarted -> Running -> Stopping -> Stopped` 状态、专用工作线程、暂存/消费双队列、总待写字节上限、普通异步写入和 FIFO `WriteAndFlush()` 屏障：`D:\workSpace\project\ChatServer\Logger.h:25-178`、`D:\workSpace\project\ChatServer\Logger.cpp:49-331`。
- **刷写与失败结果**：普通 `Write()` 在队列满或 Logger 未运行时返回 `false`；`WriteAndFlush()` 等待自己的 `std::promise<bool>`，日志线程按队列顺序写入并 `flush()` 后返回实际结果；文件打开、写入、flush 或轮转失败会返回 `false`，并向 `stderr` 输出一次降级告警：`D:\workSpace\project\ChatServer\Logger.cpp:181-248`、`:333-367`、`:650-714`。
- **文件策略**：普通日志按 `日志目录/服务名/UTC日期/服务名_实例ID_分片序号.log` 保存，使用 Windows `_O_EXCL` 创建避免检查后创建竞态；Fatal 写入独立 `fatal` 子目录，不参与普通日志清理；普通日志支持单文件大小轮转、保留天数和总目录大小限制：`D:\workSpace\project\ChatServer\Logger.cpp:453-648`、`:670-696`。
- **配置与启动顺序**：`ChatServer.cpp` 从 `ConfigMgr` 的 `[Logger]` 读取配置，调用 `Logger::Start()` 和启动成功的 `WriteAndFlush()`，成功后才创建 `AsioIOServicePool`；启动失败拒绝启动服务，正常退出和异常路径都会调用 `Stop()`：`D:\workSpace\project\ChatServer\ChatServer.cpp:21-99`、`:149-159`。本机 `config.ini` 被 `.gitignore:147` 忽略，配置修改不会进入 Git；Logger 仍有代码默认值。
- **工程配置**：ChatServer1 的四个 VS 配置已启用 `stdcpp17` 以使用 `std::filesystem`，Logger 源文件已加入项目和筛选器：`D:\workSpace\project\ChatServer\ChatServer.vcxproj:29-55`、`:143-172`、`D:\workSpace\project\ChatServer\ChatServer.vcxproj.filters:72-74`、`:137-139`。
- **验证结果与限制**：已重新读取当前源码并通过 `git diff --check`；当前命令环境没有 `cl.exe`、`msbuild.exe`、GCC 或 Clang，因此 C++ 编译、启动失败模拟、队列满载、轮转和真实退出排空均为“待核验”，不能标记为运行通过。上述条目覆盖本文件前面关于 Logger“尚未实现”的旧记录。
- **当前错误理解**：本轮没有新增用户错误理解；需要注意 `Write()` 返回成功只代表成功入队，不代表已经落盘，只有 `WriteAndFlush()` 返回成功才表示对应屏障已经写入并完成 `flush()`。
- **下一步学习/验证建议**：用 Visual Studio 2022 先编译 ChatServer1，运行后检查 `logs/chatserver1/YYYY-MM-DD/` 中的启动日志；然后用小的 `MaxFileSizeBytes` 验证轮转，用无效目录验证启动拒绝，用 `WriteAndFlush()` 验证顺序和返回值；通过后再决定是否同步 ChatServer2。
- **考核结果**：日志模块已完成源码实现，但由于缺少本机编译和运行证据，当前只能标记为“实现完成、验证待核验”，不能标记为模块完全掌握。

## 2026-08-08 Logger 路径对象与 FILE stream

- **本轮核验文件**：`D:\workSpace\project\ChatServer\Logger.h:5-10`、`:168-171`；`D:\workSpace\project\ChatServer\Logger.cpp:421-511`、`:552-695`、`:697-719`。
- **正确理解**：`std::filesystem::path _normal_file_path` 不是文件本身，也不负责打开文件；它只是保存当前日志文件的路径。`Logger.h` 已直接包含 `<filesystem>`，同时也直接包含 `<cstdio>`，所以 `std::filesystem::path` 和 `std::FILE` 都有对应头文件。
- **概念纠正**：`std::FILE* _normal_file` 是指向 C 标准库文件流对象的指针，它表示当前已经打开的日志文件流，但不是永久固定的文件对象。轮转时 `EnsureNormalFile()` 关闭旧流，`OpenNormalFile()` 创建并打开新文件，再把新指针和新路径写回成员变量。
- **为什么保留打开的流**：`WriteLine()` 可以重复使用当前 `FILE*`，由 C 标准库缓冲写入；批次结束时 `FlushFiles()` 刷写，服务停止时 `CloseFiles()` 最终刷写并关闭。每条日志都重新打开/关闭虽然功能上可行，但会增加系统调用和文件句柄管理开销，失去缓冲，且高并发日志下延迟更高。
- **为什么没有使用 `std::ofstream`**：当前实现先用 Windows `_wsopen_s()` 的 `_O_CREAT | _O_EXCL` 独占语义创建唯一文件，再用 `_wfdopen()` 把文件描述符转换成 `FILE*`。`FILE*` 本身就是一种 stream；使用 `ofstream` 也能实现日志，但需要另行处理“独占创建后交给 C++ 流”的衔接，当前代码选择了更直接的 C 运行库路径。
- **当前错误理解**：不能把 `FILE*` 和 stream 对立起来，也不能把 `_normal_file` 理解成永远指向同一个物理文件；它只在一次轮转周期内指向当前文件，`_normal_file_path` 则用于文件清理时保护当前打开文件不被删除。
- **考核结果**：已理解 `path`、`FILE*`、`fwrite`、`fflush`、`fclose` 和文件轮转之间的关系；仍待通过 Visual Studio 运行观察实际文件切换和缓冲刷写效果。

## 2026-08-09 Logger 接口与 gRPC C++17 诊断核验

- **本轮核验文件**：`D:\workSpace\project\ChatServer\Logger.h:18-168`、`D:\workSpace\project\ChatServer\Logger.cpp:139-217`、`D:\workSpace\project\ChatServer\ChatServer.cpp:46-107`、`D:\workSpace\project\ChatServer\PropertySheet.props:9-17`；第三方库核验了 `D:\git_clone_source\grpc\third_party\protobuf\src\google\protobuf\stubs\logging.h:42-45` 和 `D:\git_clone_source\grpc\include\grpcpp\impl\codegen\security\auth_context.h:32-38`。
- **当前 Logger 接口事实**：`LogLevel` 和 `LogRequest` 位于 `Logger.h` 全局作用域；`LogRequest` 保存调用方提供的内容、级别、源码文件、行号和函数名；`Logger` 的公共接口是 `Start(const LoggerConfig&)`、`Stop()`、`Write(LogRequest)` 和 `WriteAndFlush(LogRequest)`。旧的多字符串参数接口不再是当前源码事实：`D:\workSpace\project\ChatServer\Logger.h:18-51`、`:90-98`。
- **编译错误判断**：历史截图中的 Logger 错误行号仍对应旧接口；当前 `Logger.h:90` 是 `Start()`，`:94-98` 是新的 `Write()`/`WriteAndFlush()` 声明，因此必须重新生成后再判断 Logger 是否仍报错。当前命令环境没有 MSVC 编译工具，结论为“待核验”。
- **git_clone 依赖事实**：protobuf 的 `LogLevel` 定义在 `google::protobuf` 命名空间内，不会与项目全局 `LogLevel` 直接冲突；gRPC 的 `AuthPropertyIterator` 在 `auth_context.h:37-38` 继承旧标准库 `std::iterator`，触发 MSVC 的 `STL4015/C4996` C++17 弃用诊断。没有修改第三方库源码。
- **工程修正**：`ChatServer/PropertySheet.props:14-16` 增加 `_SILENCE_CXX17_ITERATOR_BASE_CLASS_DEPRECATION_WARNING`，仅抑制该旧版第三方迭代器诊断；这不等于修复第三方实现，也不应改写 `D:\git_clone_source\grpc`。
- **编码修正**：此前尝试在 `ChatServer/PropertySheet.props` 增加 `/utf-8`，但当前 `RedisMgr.h` 等原有服务端源码按 GBK 保存，会因此产生大量 `C2001/C2146`；该全工程选项已经删除。`Logger.h:45`、`:94`、`:97` 的声明前注释改为 ASCII，Logger 接口和运行逻辑没有改变。
- **本轮纠正**：不能为了修复新增 Logger 文件的编码而改变整个 ChatServer 的源码编码策略；原有源码必须按其实际编码编译。当前工程属性表只保留 gRPC 弃用诊断宏，不再强制 `/utf-8`。
- **WorkerLoop 编译错误核验**：截图中的 `C1075/C2317/C2318` 指向 `Logger.cpp:220-221` 的外层 `try`，并连带产生所有后续 `Logger::xxx` 的 `C2601`。当前 `Logger.cpp:219-305` 的括号结构已重新核对，且异常处理右花括号前的新增注释已改为 ASCII；未修改任何原有业务源码。
- **首次运行验证**：当前 `ChatServer/logs/chatserver1/2026-08-09/` 已生成多份日志，每份包含 `[INFO]`、`seq=1`、线程 ID 和启动成功文本，说明 `Logger::Start()`、工作线程、`WriteAndFlush()` 以及启动文件落盘链路已实际运行；普通 `Write()`、轮转、Fatal 文件和运行中 I/O 失败仍待单独触发验证。
- **本轮截图判断**：截图中的 `C2143/C2059` 位于 `LogRequest` 结束位置，随后出现 `request`、`completion`、`need_flush` 和 `WriteAndFlush` 未声明，符合编译器未识别 `LogRequest` 定义后的连锁错误；当前磁盘源码已重新核验为完整定义，需重新生成验证。
- **当前错误理解**：不能把 gRPC 的 `LogLevel` 当成项目 Logger 接口报错的直接原因；两者分别属于命名空间隔离的类型和旧版 `std::iterator` 诊断。Logger 旧错误是否已经消失，需以重新生成后的“输出”窗口为准。
- **遗留疑问**：Visual Studio 重新生成后是否还存在 Logger 语法错误、该宏是否覆盖当前所有 gRPC/Protobuf 的 `std::iterator` 诊断，均待核验。
- **下一步建议**：在 VS2022 保存全部文件并重新生成 ChatServer1；若失败，只读取“输出”窗口中第一条 `error C...` 及其包含文件链，优先确认是否仍来自 `Logger.h`，再处理后续第三方诊断。
- **考核结果**：本轮完成源码和第三方依赖定位及工程级诊断屏蔽，尚无本机编译证据，日志模块仍标记为“实现完成、编译验证待核验”。

## 2026-08-09 Logger 企业级注释维护

- **本轮修改范围**：只为新增的 `D:\workSpace\project\ChatServer\Logger.h` 和 `D:\workSpace\project\ChatServer\Logger.cpp` 补充注释，没有修改日志逻辑，也没有修改原有业务源码。
- **本轮注释内容**：说明 `NotStarted/Running/Stopping/Stopped` 生命周期、`LogRequest` 与队列内 `LogItem` 的职责、字节上限、暂存队列到消费队列的 FIFO 转移、`WriteAndFlush()` 的屏障和 promise 返回值、Worker 的单线程文件 I/O、普通/Fatal 文件轮转、独占创建、清理策略和 stderr 降级路径。
- **当前源码事实**：注释所描述的实现以 `Logger::Start()`、`Logger::Stop()`、`Logger::Enqueue()`、`Logger::WorkerLoop()`、`Logger::ProcessItem()`、`EnsureNormalFile()`、`EnsureFatalFile()` 和 `OpenUniqueFile()` 当前代码为准；本轮没有新增项目行为。
- **验证结果**：`ChatServer/Logger.h` 和 `ChatServer/Logger.cpp` 按 ChatServer 源码编码保存并包含中文注释；`git diff --check` 未报告空白错误。由于本轮只增加注释，没有重新编译，Visual Studio 2022 编译和运行回归仍按上一条记录标记为“待核验”。
- **当前错误理解**：本轮没有新增用户错误理解。
- **遗留疑问**：普通 `Write()`、Fatal 分流、轮转、队列满载、I/O 失败和 Stop 排空仍需要实际测试证据。
- **下一步建议**：先用 Visual Studio 2022 编译并运行现有 Logger，再补充受控测试日志，检查普通日志、Fatal 日志、轮转和 `WriteAndFlush()` 返回结果。
- **考核结果**：注释维护完成；日志功能本身仍为“实现完成、专项回归待核验”。

## 2026-08-09 ChatServer1 控制台输出迁移

- **本轮进度**：完成 ChatServer1 业务路径中直接控制台输出的日志化检查；日志启动、RPC 启动、网络会话、LogicSystem、MySQL、Redis 和 gRPC 通知相关输出已改为 `Logger` 宏，未修改 ChatServer2。
- **本轮使用的文件和符号**：`D:\workSpace\project\ChatServer\Logger.h` 中的 `TIANCHAT_LOG_*` 宏和 `Logger::Write()`/`WriteAndFlush()`；`ChatServer.cpp::main()`；`CServer.cpp`；`CSession.cpp`；`LogicSystem.cpp`；`ChatServiceImpl.cpp`；`MysqlDao.h/.cpp`；`RedisMgr.h/.cpp`；以及工程文件 `ChatServer.vcxproj`、`ChatServer.vcxproj.filters` 和 `PropertySheet.props`。
- **当前源码事实**：`ChatServiceImpl.cpp` 直接包含 `Logger.h`；`ChatServer.cpp` 直接包含 `<iostream>`，启动失败阶段的两处 `std::cerr` 仍保留作为 Logger 尚未可用时的降级提示；`MysqlDao.h` 中一行旧 `std::cout` 仍只是注释，不会产生运行时输出。
- **敏感信息处理**：登录 token、密码、邮箱和完整消息体没有继续写入日志；相关位置只保留必要的用户 ID、消息 ID、错误码或消息长度。
- **验证结果**：`git diff --check` 通过；`ChatServer.vcxproj`、`.filters` 和 `PropertySheet.props` XML 校验通过；扫描确认可执行的直接 `cout/cerr` 只剩启动失败降级路径。当前机器没有 `msbuild.exe`、`cl.exe`、GCC 或 Clang，ChatServer1 的实际编译和运行仍为“待核验”。
- **当前错误理解**：本轮没有新增用户错误理解。
- **遗留疑问**：需要在 Visual Studio 2022 中确认 GBK 源文件与新增 Logger 头文件的编译编码、日志宏调用和运行期文件落盘；还需专项测试轮转、队列满载、I/O 失败和停止排空。
- **下一步建议**：用户在 Visual Studio 2022 编译并运行 ChatServer1，确认日志文件生成后，再用受控场景验证日志内容和失败路径。
- **考核结果**：控制台输出迁移和注释维护完成；编译与专项回归仍待核验，不能标记日志模块已完全掌握。

## 2026-08-09 Logger Debug 控制台输出

- **本轮进度**：补充 Debug 级别的控制台输出策略。日志仍由 Logger 工作线程按 FIFO 写入文件；只有编译宏 `_DEBUG` 生效时，`LogLevel::Debug` 记录才额外输出到标准输出。
- **本轮使用的文件和符号**：`D:\workSpace\project\ChatServer\Logger.cpp:321-332` 的 `Logger::ProcessItem()`；`D:\workSpace\project\ChatServer\ChatServer.cpp::main()`；`D:\workSpace\project\ChatServer\CServer.cpp::CServer()`；以及 `Logger.h:202-208` 的 Debug 日志宏。
- **当前源码事实**：Debug 构建会同时写入日志文件和控制台；Release 构建会保留 Debug 日志的文件写入，但预处理器移除控制台输出代码。Logger 启动成功、RPC 监听地址和 CServer 启动三条关键日志已使用 `TIANCHAT_LOG_DEBUG`，因此 Debug 构建可在控制台看到服务启动过程。
- **输出边界**：业务模块没有恢复直接 `cout`；Logger 启动失败阶段的两处 `std::cerr` 仍是日志系统不可用时的降级提示。`MysqlDao.h:171` 的旧 `std::cout` 仍处于注释中，不会运行。
- **验证结果**：`git diff --check`、`ChatServer.vcxproj`、`.filters` 和 `PropertySheet.props` XML 校验通过；本机仍没有 `msbuild.exe`、`cl.exe`、GCC 或 Clang，Debug/Release 实际控制台行为尚未编译运行验证，标记为“待核验”。
- **当前错误理解**：本轮没有新增用户错误理解。
- **遗留疑问**：需要在 Visual Studio 2022 的 Debug 和 Release 配置下确认 `_DEBUG` 分支和高频 Debug 日志是否过于嘈杂。
- **下一步建议**：先编译运行 Debug 版本确认启动日志上屏，再运行 Release 版本确认 Debug 日志只写入文件。
- **考核结果**：Debug 控制台策略已实现；编译和运行回归待核验，日志模块不能标记为完全掌握。

# TianChat

基于 C++/Qt 的学习型即时通讯项目：Windows 桌面客户端，HTTP 网关、状态服务、两个聊天节点、资源服务和 Node.js 验证码服务。网络通信使用 Boost.Asio，服务间使用 gRPC，数据使用 MySQL 和 Redis。

## 从哪里开始

先阅读[教程目录](docs/guides/README.md)，再按当前平台准备环境。

| 文档 | 解决的问题 |
| --- | --- |
| [配置与端口](docs/guides/configuration.md) | 每个配置放在哪里、TCP/gRPC端口怎样对应 |
| [数据库准备](docs/guides/database.md) | 结构脚本、UID计数与空库导入验证边界 |
| [Windows 构建运行](docs/guides/windows.md) | 依赖、工程入口、工作目录、启动与验收 |
| [Linux 迁移状态](docs/guides/linux-status.md) | 已检查的环境、待适配内容、完成标准 |
| [GitHub 发布准备](docs/guides/publishing.md) | 提交范围、配置历史和来源许可 |

**当前交付状态：** Windows/MSVC和Qt6.8.3有本机编译及部分运行证据；提供配置模板和无用户数据的数据库结构脚本。数据库结构已在MySQL9.7.0一次性临时库中导入并验证注册过程，Linux完整构建和便携依赖安装尚未完成。本仓库不宣称具备一键部署或生产可用性，教程按真实验证结果持续补充。

## 功能与验证范围

源码包含注册登录、验证码、好友、私聊、心跳、双聊天节点、聊天记录和分块文件传输。已补充服务端日志和队列回归，以及客户端文件右键菜单、按原名另存为、失败持续提示等功能。

- 用户实测记录包括正常登录、双向文字、历史展示、文件打开/目录操作和暂停继续。
- 助手实际验证包括双节点受控TCP/gRPC和退出、一个文件样本字节比对、文件气泡控件回归，以及普通文件错误回包的临时TCP对端验证。
- 控件测试通过不等于真实服务故障恢复全通过；没有已核验的QPS、线上规模或完整性能基准。

## 结构与通信

```mermaid
flowchart LR
    Client[Windows Qt客户端] -->|HTTP| Gate[GateServer]
    Gate -->|gRPC验证码| Verify[VarifyServer]
    Gate -->|gRPC分配节点| Status[StatusServer]
    Client -->|TCP聊天| Chat1[ChatServer]
    Client -->|TCP聊天| Chat2[ChatServer2]
    Chat1 <-->|gRPC跨节点| Chat2
    Client -->|TCP文件| Resource[ResourceServer]
    Resource -->|gRPC文件通知| Chat1
    Resource -->|gRPC文件通知| Chat2
```

服务共同使用MySQL和Redis完成业务持久化与状态维护。客户端连接聊天节点后，还会先建立资源服务连接，再提交聊天登录；资源服务当前是登录链的前置依赖。

| 目录 | 职责 |
| --- | --- |
| `TianChat/` | Qt客户端，窗口、气泡、网络与文件交互 |
| `GateServer/` | HTTP网关与登录注册入口 |
| `StatusServer/` | 节点分配与登录凭据 |
| `ChatServer/`、`ChatServer2/` | 当前两个聊天节点的根工程 |
| `ResourceServer/` | 分块资源传输与文件操作 |
| `VarifyServer/` | Node.js验证码和邮件服务，保留原工程拼写 |
| `tests/` | 有效回归与对应说明 |
| `tools/` | 不启动服务的仓库静态检查 |
| `docs/guides/` | 使用与分享教程 |

各组件提供`config.ini.example`，Node服务提供`config.json.example`。实际配置、依赖缓存、运行数据和生成文件保留在本机，不随源码提交。`package-lock.json`、有效Qt资源和工程文件保留，以便重建。

## 整理检查

```powershell
python tools/check_repository.py
node --test tests/share_prep/test_mail_sender.cjs
```

这些命令不编译C++、不启动真实服务、不发邮件。具体编译/网络测试入口及边界见[Windows文档](docs/guides/windows.md)和各测试目录的README。

## 参考与来源

项目参考恋恋风辰（secondtonone1）的[llfcchat](https://github.com/secondtonone1/llfcchat)及相关教程，在学习中修改和扩展。上游使用GPL-3.0，本项目保留其[许可证全文](LICENSE)及[来源和修改说明](NOTICE.md)。TianChat是当前展示名称，原作者署名与第三方版权/许可说明保留。上游能力、个人实现、用户实测和助手生成/验证分别说明。

GitHub 的 Source checks 工作流执行源码布局、模板/资源/链接和隔离Node测试，不构建C++或启动服务。Gitee使用同一份源码，可在本地执行相同检查。

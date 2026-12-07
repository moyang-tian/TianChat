# Windows 构建与运行

## 已有证据与限制

已有环境中，根目录的两套 ChatServer 曾以 Visual Studio 2022 / MSVC 19.42 / Debug x64 构建并运行受控 TCP/gRPC 回归；网关、状态、资源服务也有本机构建记录。Qt 客户端使用 Qt 6.8.3 的 MSVC 2022 64 位套件。2026-12-07 本次仓库整理没有编译或启动服务，新的干净检出环境尚未验证。

现有 `.props` 含本机第三方库的绝对路径，不能直接照搬到另一台电脑。先准备依赖并调整包含目录、库目录、库名称和运行 DLL，再构建。下面给出工程入口和操作顺序，不宣称依赖已自动安装。

## 依赖

| 部分 | 需要的工具/库 |
| --- | --- |
| C++ 服务 | Visual Studio 的 C++ 桌面开发工具、C++17、Windows SDK |
| 网络与文件 | Boost.Asio / Beast / Filesystem / UUID |
| 服务间通信 | gRPC、Protobuf及与其配套的生成工具 |
| JSON | JsonCpp |
| 数据库 | MySQL Connector/C++ 的经典 JDBC API（`jdbc/` 头文件） |
| Redis | hiredis |
| 其他链接依赖 | OpenSSL、gRPC构建时选用的依赖库；以工程链接配置为准 |
| 客户端 | Qt Widgets、Qt Network、qmake；使用与MSVC一致的Qt套件 |
| 验证码服务 | Node.js及npm；当前隔离脚本检查使用Node 24.19.0，未定义更低版本支持承诺 |

Windows `.lib`、`.dll` 由依赖构建或部署工具提供，不放进源码提交。项目目录的后置复制可能从源目录读取DLL，使用前需按自己的布局提供这些文件或调整部署步骤。Debug/Release、x64/x86及运行库选项应匹配。

## 构建入口

1. 按[配置文档](configuration.md)准备本地配置，并补齐[数据库结构](database.md)。
2. 打开 `GateServer/GateServer.sln`、`StatusServer/StatusServer.sln`、`ResourceServer/ResourceServer.sln`。
3. 聊天节点打开 `ChatServer/ChatServer.sln` 与 `ChatServer2/ChatServer.sln`。`ChatServer2/ChatServer/` 子目录是旧副本，不参与当前构建。
4. 检查各工程属性表，选 Debug/x64 构建。本页不提供伪造的一键成功命令；路径调整完成后才运行 MSBuild。
5. Qt Creator 打开 `TianChat/TianChat.pro`，选择 Qt 6.8.3/MSVC 64 位 Kit，在源码目录之外配置构建目录。`.ui` 文件由 uic 生成 `ui_*.h`，不提交生成头文件。
6. Node 服务在 `VarifyServer` 目录执行 `npm ci`，它读取已提交的 `package-lock.json`。依赖安装与源码提交分离，本次没有执行安装。

## 建议启动顺序

MySQL / Redis → VarifyServer → 两个 ChatServer 节点 → StatusServer / ResourceServer → GateServer → Qt 客户端。

C++ 服务的配置按工作目录读取；每个服务应从自己的根目录启动。`VarifyServer` 在其目录执行 `npm run serve`。节点启动会更新 Redis 状态，因此不要将练习环境和其他用途的Redis混用。本次整理不代替用户启动或登录。

## 手动验收

使用两名个人测试用户依次检查：正常登录、双向文字、退出重登后的历史展示、新文件接收后大小和内容一致、文件气泡的打开/目录/另存为。暂停继续已有用户实测记录；故障恢复、跨节点结果及更多边界需要分别留证，不能用窗口能打开替代所有功能验证。

已有回归入口：`tests/chatserver_runtime/verify.ps1`、`tests/logic_system_queue`、`tests/config_output`、`tests/file_bubble_menu/verify.ps1`。这些脚本也含本机路径或套件约定，运行前读对应 README；部分会编译或启动隔离进程。本次仅执行文档/源码静态检查与隔离Node测试。

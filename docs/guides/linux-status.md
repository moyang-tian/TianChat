# Linux 服务端迁移状态

当前状态：**尚未完成 Linux 构建与运行，不提供已验证的一键部署教程。** 用户要求先整理内容，本阶段不编译。

2026-12-07 的环境检查确认本机 WSL2 Ubuntu 24.04.4 LTS 中已有 g++、CMake、Ninja 和 pkg-config，已安装 Boost System 与 OpenSSL 开发包；当次检查未找到 JsonCpp、gRPC、MySQL Connector/C++、hiredis 对应开发包及 protoc/Node 工具。依赖状态只代表该检查时点。

根目录尚无完整服务构建用的 `CMakeLists.txt`。此前配置探测停在缺少该文件，没有进入编译。服务端的 Logger 使用 `<io.h>`、`<process.h>`、`_close`、`_getpid`、`localtime_s` 等平台API，需要适配；`jdbc/` 包含路径和系统MySQL Connector版本也需核对。Windows上生成的协议文件必须与Linux目标gRPC/Protobuf版本匹配，后续宜从现有 `.proto` 重新生成。

迁移范围是网关、状态、两个聊天节点、资源服务和Node验证码服务。Qt客户端先继续在Windows运行，不要求安装Linux版Qt。目标是完整服务端，不把日志模块单独可编译误写成全部服务可运行。

完成标准：

1. 有统一、明确依赖版本的构建入口，生成协议文件与依赖可重建。
2. 所有C++服务在Linux实际编译链接，Node服务依赖和监听可验证。
3. 配置、结构脚本的空库初始化、工作目录、存储权限和服务地址匹配。
4. Windows客户端可完成登录、文字、文件和历史的约定验收，跨WSL地址按实际网络模式核对。
5. 记录真实命令、错误修复和验证范围后，再把本页升级成正式教程。

容器启动MySQL/Redis可以后续考虑。当前没有Docker Compose文件，不将其作为已经具备的能力展示。

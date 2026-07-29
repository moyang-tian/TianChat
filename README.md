# C++ 分布式即时通讯系统

一个基于 C++/Qt 的分布式即时通讯系统，包含桌面客户端、网关服务、状态服务、聊天服务、资源服务和验证码服务。项目围绕 IM 常见业务链路展开，支持用户注册登录、验证码、好友管理、点对点聊天、在线状态维护和文件传输等功能。

本项目的重点不只是实现聊天功能，而是通过服务拆分、gRPC 服务间通信、Redis 状态缓存、MySQL 数据持久化和 Boost.Asio 网络编程，练习 C++ 后端系统的工程化设计。

## 技术栈

- 客户端：C++、Qt Widgets、Qt Network
- 网络通信：Boost.Asio、TCP 长连接、HTTP 短连接
- 服务间通信：gRPC、Protocol Buffers
- 数据存储：MySQL
- 缓存与状态管理：Redis
- 验证码服务：Node.js、gRPC、Redis、邮件发送
- 构建环境：Visual Studio、Qt Creator、qmake、Visual Studio Solution

## 系统架构

```mermaid
flowchart LR
    Client["Qt 客户端 TianChat"]
    Gate["GateServer 网关服务"]
    Status["StatusServer 状态服务"]
    Chat1["ChatServer 聊天服务 A"]
    Chat2["ChatServer2 聊天服务 B"]
    Resource["ResourceServer 资源/文件服务"]
    Verify["VarifyServer 验证码服务"]
    Redis[("Redis")]
    MySQL[("MySQL")]

    Client -- "HTTP 注册/登录/好友请求" --> Gate
    Client -- "TCP 长连接/聊天消息/心跳" --> Chat1
    Client -- "文件上传/下载" --> Resource

    Gate -- "gRPC 验证码" --> Verify
    Gate -- "gRPC 查询可用聊天节点" --> Status
    Gate -- "gRPC 业务请求" --> Chat1

    Status -- "gRPC 查询聊天服务状态" --> Chat1
    Status -- "gRPC 查询聊天服务状态" --> Chat2
    Resource -- "gRPC 通知/查询聊天服务" --> Chat1

    Gate --> Redis
    Status --> Redis
    Chat1 --> Redis
    Chat2 --> Redis
    Verify --> Redis
    Resource --> Redis

    Gate --> MySQL
    Chat1 --> MySQL
    Chat2 --> MySQL
    Status --> MySQL
    Resource --> MySQL
```

## 模块说明

| 模块 | 说明 |
| --- | --- |
| `TianChat` | Qt 桌面客户端，负责登录注册、好友列表、聊天窗口、消息气泡、文件传输入口和离线提示等交互 |
| `GateServer` | 网关服务，接收客户端 HTTP 请求，处理注册、登录、重置密码、好友相关请求，并通过 gRPC 调用其他服务 |
| `StatusServer` | 状态服务，维护用户在线状态和聊天服务节点信息，为客户端选择可用 ChatServer |
| `ChatServer` | 聊天服务，维护客户端 TCP 长连接，处理心跳、点对点消息转发、用户会话管理和好友业务 |
| `ChatServer2` | 第二个聊天服务节点，用于验证多聊天节点和跨节点消息转发能力 |
| `ResourceServer` | 资源服务，负责文件相关业务，包括文件信息处理、文件读写和资源传输逻辑 |
| `VarifyServer` | Node.js 验证码服务，负责生成验证码、写入 Redis、设置有效期并调用邮件服务发送 |

## 已实现功能

- 用户注册、登录、密码重置
- 邮箱验证码生成、缓存和发送
- 好友搜索、好友申请、好友验证和好友列表展示
- 点对点实时聊天
- 客户端与 ChatServer 的 TCP 长连接
- 心跳检测和异常下线提示
- 多 ChatServer 节点部署结构
- 跨节点用户状态查询与消息转发
- Redis 缓存用户在线状态、验证码和服务状态
- MySQL 持久化用户信息、好友关系等业务数据
- 文件传输相关客户端界面与 ResourceServer 处理逻辑
- 基于 ini 文件的服务配置读取

## 核心链路

### 注册 / 登录

1. 客户端通过 HTTP 请求访问 `GateServer`。
2. `GateServer` 校验请求参数，并在需要时调用 `VarifyServer` 获取验证码能力。
3. 用户数据写入或查询 MySQL。
4. 登录成功后，`GateServer` 调用 `StatusServer` 获取可用聊天节点。
5. 客户端拿到 ChatServer 地址后，建立 TCP 长连接。

### 聊天消息

1. 客户端与某个 `ChatServer` 建立 TCP 长连接。
2. 客户端发送聊天消息到当前连接的 ChatServer。
3. ChatServer 查询接收方在线状态。
4. 如果接收方在当前节点，直接转发消息。
5. 如果接收方在其他 ChatServer 节点，通过 gRPC 进行跨节点转发。

### 在线状态

1. 用户登录后，ChatServer 将用户所在节点写入 Redis。
2. StatusServer 根据 Redis 和 ChatServer 状态为用户分配节点。
3. 客户端心跳异常或服务检测到连接断开后，清理对应在线状态。

## 代码结构

```text
project/
├── TianChat/        # Qt 客户端
├── GateServer/      # HTTP 网关服务
├── StatusServer/    # 状态服务
├── ChatServer/      # 聊天服务节点 A
├── ChatServer2/     # 聊天服务节点 B
├── ResourceServer/  # 文件/资源服务
├── VarifyServer/    # Node.js 邮箱验证码服务
└── README.md
```

## 配置说明

各 C++ 服务均包含 `config.ini`，用于配置服务端口、Redis、MySQL、gRPC 地址等参数。配置读取逻辑主要由 `ConfigMgr` 封装。

示例配置项类型：

- 服务监听 IP 和端口
- Redis 连接信息
- MySQL 连接信息
- gRPC 服务地址
- ChatServer 节点编号和节点地址

当前配置文件中可能包含本地开发环境信息，公开仓库时应替换为示例配置，并避免提交真实密码。

## 当前运行环境

当前项目主要在 Windows 环境下开发和运行：

- Visual Studio 管理多个 C++ 服务工程
- Qt 客户端支持 Qt Creator / Visual Studio 打开
- 依赖 MySQL、Redis、gRPC、Protobuf、Boost、Qt 等库
- `VarifyServer` 依赖 Node.js 和 npm 包

> 目前尚未整理 Linux 一键部署流程。后续计划优先迁移服务端到 Linux，客户端仍保留 Windows Qt 版本。

## 待完善

- 服务端 Linux 编译与部署文档
- 顶层 CMake 或统一构建脚本
- 服务端统一日志模块
- 更完善的异常处理和错误码体系
- 消息持久化与离线消息
- 客户端自动重连和会话恢复
- 压测脚本和性能数据
- Docker Compose 启动 MySQL、Redis 和服务端组件
- README 中补充真实运行截图和接口说明

## 后续工程化计划

短期优先级：

1. 将服务端迁移到 Linux 并完成基础编译运行。
2. 整理 README、架构图和核心链路文档。
3. 增加服务端日志持久化，按服务输出日志文件。
4. 编写简单压测脚本，模拟登录、心跳和消息发送。
5. 梳理 Redis key、MySQL 表结构和 gRPC 接口说明。

## 项目收获

通过该项目，系统练习了 C++ 后端开发中的多个核心能力：

- 使用 Qt 实现桌面客户端交互
- 使用 Boost.Asio 维护服务端网络连接
- 使用 gRPC 和 Protobuf 完成服务间通信
- 使用 Redis 维护在线状态和验证码
- 使用 MySQL 持久化用户、好友和资源数据
- 将单体聊天功能拆分为网关、状态、聊天、资源、验证码等多个服务
- 理解 IM 系统中登录、在线状态、长连接、心跳和跨节点消息转发的基础设计

## 说明

该项目是学习型项目，当前重点在于完整实现 IM 系统主链路和分布式服务拆分。项目仍在持续完善中，后续会继续补充 Linux 部署、日志、压测和消息可靠性相关能力。

# 配置、端口与工作目录

## 复制模板

从仓库根目录执行以下 PowerShell 命令。已有配置会跳过，不覆盖个人环境。

```powershell
$components = 'GateServer', 'StatusServer', 'ChatServer', 'ChatServer2', 'ResourceServer', 'TianChat'
foreach ($component in $components) {
    $target = Join-Path $component 'config.ini'
    if (-not (Test-Path -LiteralPath $target)) {
        Copy-Item -LiteralPath (Join-Path $component 'config.ini.example') -Destination $target
    }
}
if (-not (Test-Path -LiteralPath 'VarifyServer/config.json')) {
    Copy-Item -LiteralPath 'VarifyServer/config.json.example' -Destination 'VarifyServer/config.json'
}
```

把 `CHANGE_ME_MYSQL_PASSWORD`、`CHANGE_ME_REDIS_PASSWORD`、`CHANGE_ME_SMTP_AUTH_CODE` 换成本机练习环境的值。模板仅包含占位值，不代表存在可登录的默认账号。各服务的数据库和 Redis 配置需要一致；`VarifyServer` 的 Redis 密码在 `redis.passwd` 字段填写。

## 单机示例端口

| 入口 | 类型 | 端口 | 消费方 |
| --- | --- | --- | --- |
| GateServer | HTTP | 8080 | Qt 客户端 |
| ChatServer | TCP | 8090 | Qt 客户端 |
| ChatServer2 | TCP | 8091 | Qt 客户端 |
| ResourceServer | TCP | 9090 | Qt 客户端 |
| VarifyServer | gRPC | 50051 | GateServer |
| StatusServer | gRPC | 50052 | GateServer、聊天节点 |
| ChatServer | gRPC | 50055 | 另一聊天节点、ResourceServer |
| ChatServer2 | gRPC | 50056 | 另一聊天节点、ResourceServer |
| MySQL | 数据库 | 3306 | C++ 服务 |
| Redis | 缓存 | 6379 | C++ 服务、VarifyServer |

这是模板约定。本机历史测试使用过不同数据库端口，填写配置时以自己的实际环境为准。

`StatusServer` 的 `[chatserver1/2].Port` 是向客户端返回的 TCP 端口。聊天节点 `[PeerServer]` 对应节点的 `Port`、ResourceServer 的 `[chatserver1/2].Port` 则是 gRPC 端口。两种含义不能互换。节点名 `chatserver1` / `chatserver2` 需要在各服务一致，Redis 的在线状态也使用节点名。

网关源码读取的是 `[VarifyServer]`，保留了原工程的拼写；`[VerifyServer]` 不会自动作为别名生效。客户端配置键为 `GateServer/host` 和 `GateServer/port`，大小写按模板填写。

## 配置文件在哪里读取

- C++ 服务：`ConfigMgr` 从**进程工作目录**读取 `config.ini`。在 IDE 中设置工作目录，或先进入对应服务目录再启动可执行文件。可执行文件所在目录并不会自动成为工作目录。
- Qt 客户端：`main.cpp` 从**可执行文件目录**读取 `config.ini`，现有 qmake 后置步骤会复制配置；源码目录仍需先准备配置。
- Node 验证码服务：`config.js` 从**进程工作目录**读取 `config.json`，先 `cd VarifyServer` 再运行。

ResourceServer 的存储目录由工作目录、`[Output].Path` 和 `[Static].Path` 拼接。模板结果是 `ResourceServer/runtime/files`，应预留磁盘空间；它不属于源码。

## 邮件与日志

当前 `email.js` 固定使用 `smtp.163.com:465` 和 TLS，模板邮箱应改为自己可用的对应邮箱及 SMTP 授权码。更换供应商时需同时调整邮件传输设置，当前模板没有提供自动切换供应商的能力。`server.js` 从配置读取发件人；`test-email.js` 必须显式设置 `TIANCHAT_TEST_EMAIL` 才会尝试发送，执行它会产生真实外部邮件，本次整理没有运行发送。

验证码服务的 gRPC 监听地址目前在源码固定为 `0.0.0.0:50051`；网关模板与该端口对应，JSON 不支持修改此监听端口。

`[Logger]` 示例只显式设置目录和服务名，其余容量/轮转参数沿用 `LoggerConfig` 默认值。GateServer、StatusServer、ResourceServer 当前的 ConfigMgr 仍会输出配置字段，不应上传含真实配置的原始控制台日志。后续可在独立改动中统一脱敏；本次只整理模板，没有运行这些服务。

# 两套 ChatServer 统一结果

日期：2026-12-03。范围为 `D:/workSpace/project/ChatServer` 与 `D:/workSpace/project/ChatServer2` **根目录**；不涉及 ChatServer2/ChatServer 旧副本、Qt 客户端或其他服务业务实现。

## 合并取舍

逐文件比较两套当前内容，而非按修改时间选择。共核对45个公共C++源/头、生成协议及工程文件，统一后字节一致（见parity.json）。节点身份、端口、连接配置仍由各自config.ini控制；真实配置文件哈希保持不变。

- 采用ChatServer1较完整的结构化Logger接入，包括会话、业务逻辑、MySQL/Redis调用；保留两套已有的锁内取队列、锁外回调与停止排空修正。
- 采用不完整打印配置值的ConfigMgr，避免把密码等值写入日志。用户确认控制台内容是调试遗留；有排查价值的事件沿用Logger等级，普通诊断使用DEBUG，不将调试遗留描述为业务逻辑差异。
- 入口保留ChatServer2在StopTimer后显式reset本地服务指针的处理；服务对象还有其他shared_ptr持有者，因此这不等于立即析构，也不保证析构日志在Logger停止前出现。实际正常退出另有运行证据。
- CServer统一通用启动/停止/异常记录，节点区别由日志配置和目录表达。
- 工程采用有效的ClCompile C++17配置，保留旧gRPC窄范围诊断兼容宏；移除LogicSystem.pp旧预处理产物登记及额外include追踪。
- 两套.sln的项目GUID与vcxproj对齐；后置复制使用带引号的ProjectDir和OutDir，复制本机现有Connector Debug及SSL/crypto运行库。本次真正经由.sln构建并执行后置步骤，不再绕过它们验证。

初始完整差异：initial-diff.txt；取舍清单：merge-decisions.json。源文件改前备份及SHA256清单位于 `%TEMP%/tianchat-unify-backup-20261203/{ChatServer,ChatServer2}`。未提交或推送；原有不相关未提交工作保留。

## 实际验证

| 检查 | 结果与范围 |
|---|---|
| 根目录公共文件 | 45个一致；实际节点配置保留 |
| 两套.sln Debug/x64重建 | MSVC19.42 / Windows SDK10.0.22621，均编译、链接及配置/DLL复制成功，0错误；现有窄化、未使用变量、第三方PDB等警告仍在 |
| 真实队列方法受控回归 | 两套各3项共6项通过：业务等待时仍可入队、停止FIFO排空/未知ID继续、空队列停止；不是吞吐量测试 |
| 真实ConfigMgr输出检查 | 改前node1通过、node2打印虚构密码标记导致失败；统一后均通过，实际读取仍正确，不使用真实密码作测试数据 |
| 两个真实服务进程 | 使用临时节点名/空闲端口及独立认证Redis，同时启动TCP和RPC监听 |
| 实际TCP聊天登录 | 两套分别验证不存在缓存uid返回1006/1011、已设虚构token但请求不匹配返回1006/1010，共4项正确 |
| 实际gRPC | 两套分别调用NotifyChatFileMsg，对虚构离线接收者返回成功与原message_id，共2项正确；不是上传/下载验证 |
| 正常退出 | 向测试服务各自隐藏控制台发送Ctrl+C，限定20秒等待，两套均退出0；后续只清理本次创建的进程 |
| 数据隔离 | 独立Redis不持久化，不修改正常在线状态；请求在读取业务MySQL前返回，不访问业务表。原始配置哈希保持不变 |
| 独立只读复查 | 对照改前备份确认未遗漏业务分支、无本次引入的阻断项；指出的验证脚本相对路径与配置哈希失败处理已补正 |

安全的运行摘要为runtime-results.json；原始构建、测试与运行日志在 `%TEMP%/tianchat-unify-20261203/`。构建目录中的config.ini是普通后置复制产物，可能含本机凭据，不上传。

最终已实际完整执行 `verify.ps1`，退出0；包装脚本的两节点重建、全部回归及包含RPC的第二轮运行检查均通过。输出入口为该目录下verification-wrapper.log。验证脚本对相对输出路径做了绝对化处理，并将真实配置哈希不一致设为失败，避免摘要标记与退出码矛盾。

## 可重复入口

```powershell
powershell -ExecutionPolicy Bypass -File D:/workSpace/project/tests/chatserver_runtime/verify.ps1
```

脚本说明见 `tests/chatserver_runtime/README.md`。执行顺序为两节点构建→队列回归→配置输出回归→RPC客户端构建→两节点TCP/RPC及退出检查。验证使用当前本机已装的库路径，不代表已完成依赖便携化。

## 结论边界及后续

本次确认两套统一源码在Debug/x64下可编译、可启动、可处理上述真实协议请求并正常停止。未验证Release/Win32、成功用户登录、Qt端到端、同/跨节点消息、MySQL业务写入、文件传输及压力性能，不扩大为全功能已通过。

用户当前要求先统一并验证，暂停之前的登录UI修复和背景复习。此步骤完成后，再从真实功能回归发现的问题选择下一项完善；不把旧的源码疑点直接宣称为运行故障。

# 分享准备检查

从仓库根目录运行：

```powershell
python tools/check_repository.py
node --test tests/share_prep/test_mail_sender.cjs
node --check VarifyServer/server.js
node --check VarifyServer/test-email.js
```

Python检查器只读当前索引和工作目录，核对冗余跟踪、配置占位/端口关系、Qt项目输入/资源与教程链接；不是完整秘密扫描，不编译，也不检查全部历史。

Node测试在隔离VM中执行真实`GetVarifyCode`，提供缓存命中结果、配置邮箱和替代邮件传输，验证发件人来自配置。gRPC/Redis/SMTP边界均隔离，测试不监听端口、不连接数据库/缓存、不发送邮件。它不验证真实SMTP登录或供应商兼容性。

2026-12-07使用Node24.19.0：改前断言发件人不匹配而失败，改后1通过/0失败。新配置模板仅通过语法和字段检查，未启动完整服务或在空库部署。

async function test() {
    const recipient = process.env.TIANCHAT_TEST_EMAIL;
    if (!recipient) {
        console.error('请设置 TIANCHAT_TEST_EMAIL，显式指定测试收件人。');
        process.exitCode = 1;
        return;
    }
    const emailModule = require('./email');
    const config = require('./config');
    console.log("开始测试邮件发送...");
    try {
        const result = await emailModule.SendMail({
            from: config.email_user,
            to: recipient,
            subject: '测试邮件',
            text: '这是一封测试邮件'
        });
        console.log("✅ 测试成功！", result);
    } catch (err) {
        console.error("❌ 测试失败！", err.message);
    }
}

test();

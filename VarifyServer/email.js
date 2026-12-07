const nodemailer = require('nodemailer');
const config_module = require("./config")
const logger = require('./logger');

/**
 * 创建发送邮件的代理
 */
let transport = nodemailer.createTransport({
    host: 'smtp.163.com',
    port: 465,
    secure: true,
    auth: {
        user: config_module.email_user, // 发送方邮箱地址
        pass: config_module.email_pass // 邮箱授权码或者密码
    }
});

/**
 * 发送邮件的函数
 * @param {*} mailOptions_ 发送邮件的参数
 * @returns 
 */

function SendMail(mailOptions_){
    return new Promise(function(resolve, reject){
        //关键：10秒超时强制结束，防止无限等待
        const timeoutId = setTimeout(() => {
            logger.error("email send timeout after 10 seconds");
            reject(new Error("邮件发送超时:连接SMTP服务器超时"));
        }, 10000);

        transport.sendMail(mailOptions_, function(error, info){
            // 清除超时计时器
            clearTimeout(timeoutId);
            
            if (error) {
                logger.error("email send failed", error);
                reject(error);
            } else {
                logger.info('email send succeeded');
                resolve(info.response);
            }
        });
    })
}

module.exports.SendMail = SendMail

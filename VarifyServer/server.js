
const logger = require('./logger');
logger.info("VarifyServer loading dependencies");
const grpc = require('@grpc/grpc-js')
const message_proto = require('./proto')
const const_module = require('./const');
const { v4: uuidv4 } = require('uuid');
const emailModule = require('./email');
const config_module = require('./config');
const redis_module=require('./redis');

async function GetVarifyCode(call, callback) {
    logger.info("verification code request received");
    
    try {
        let query_res=await redis_module.GetRedis(const_module.code_prefix+call.request.email);
        let uniqueId = query_res;
        if(query_res==null){
            uniqueId=uuidv4();
            if(uniqueId.length>4){
                uniqueId=uniqueId.substring(0,4);
            }
            let bres=await redis_module.SetRedisExpire(const_module.code_prefix+call.request.email,uniqueId,600);
            if(!bres){
                callback(null,{email: call.request.email,
                    error:const_module.Errors.RedisErr,
                    email: call.request.email,
                });
                return;
            }
        }

        logger.debug("verification code lookup completed", { cached: query_res !== null });
        
        let text_str = '您的验证码为' + uniqueId + '请三分钟内完成注册';
        let mailOptions = {
            from: config_module.email_user,
            to: call.request.email,
            subject: '验证码',
            text: text_str,
        };

        let send_res = await emailModule.SendMail(mailOptions);
        logger.info("verification email send completed", { success: Boolean(send_res) });
        
        if(!send_res){
            callback(null, { 
                error: const_module.Errors.SendMailError,
                email: call.request.email
            });
        }else{
             callback(null, { 
                error: const_module.Errors.Success,
                email: call.request.email,
                code: uniqueId
            });
        }
        

    } catch(error) {

        logger.error("verification code request failed", error);
        callback(null, { 
            error: const_module.Errors.Exception,
            email: call.request.email
        }); 
    }
}


function main() {
    var server = new grpc.Server()
    server.addService(message_proto.VarifyService.service, { GetVarifyCode: GetVarifyCode })
    server.bindAsync('0.0.0.0:50051', grpc.ServerCredentials.createInsecure(), () => {
        // server.start()
        logger.info('VarifyServer gRPC server started', { address: '0.0.0.0:50051' });
    })
}


main();

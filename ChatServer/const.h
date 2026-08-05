#pragma once
#include <functional>


enum ErrorCodes {
	Success = 0,
	Error_Json = 1001,  //Json解析错误
	RPCFailed = 1002,  //RPC请求错误
	VarifyExpired = 1003, //验证码过期
	VarifyCodeErr = 1004, //验证码错误
	UserExist = 1005,       //用户已经存在
	PasswdErr = 1006,    //密码错误
	EmailNotMatch = 1007,  //邮箱不匹配
	PasswdUpFailed = 1008,  //更新密码失败
	PasswdInvalid = 1009,   //密码更新失败
	TokenInvalid = 1010,   //Token失效
	UidInvalid = 1011,  //uid无效
	CREATE_CHAT_FAILED = 1012, //创建聊天失败
	LOAD_CHAT_FAILED = 1013, //加载聊天失败
};


// Defer类
class Defer {
public:
	// 接受一个lambda表达式或者函数指针
	Defer(std::function<void()> func) : func_(func) {}

	// 析构函数中执行传入的函数
	~Defer() {
		func_();
	}

private:
	std::function<void()> func_;
};

#define MAX_LENGTH  1024*2
//头部总长度
#define HEAD_TOTAL_LEN 4
//头部id长度
#define HEAD_ID_LEN 2
//头部数据长度
#define HEAD_DATA_LEN 2
#define MAX_RECVQUE  10000
#define MAX_SENDQUE 1000


enum MSG_IDS {
    // HTTP 认证与账号操作
    ID_GET_VARIFY_CODE = 1001, //获取验证码
    ID_REG_USER = 1002, //注册用户
    ID_RESET_PWD = 1003, //重置密码
    ID_LOGIN_USER = 1004, //用户登录
    // ChatServer 登录与好友关系
    MSG_CHAT_LOGIN = 1005, //登陆聊天服务器
    MSG_CHAT_LOGIN_RSP = 1006, //登陆聊天服务器回包
    ID_SEARCH_USER_REQ = 1007, //用户搜索请求
    ID_SEARCH_USER_RSP = 1008, //搜索用户回包
    ID_ADD_FRIEND_REQ = 1009,  //添加好友申请
    ID_ADD_FRIEND_RSP = 1010, //申请添加好友回复
    ID_NOTIFY_ADD_FRIEND_REQ = 1011,  //通知用户添加好友申请
    ID_AUTH_FRIEND_REQ = 1013,  //认证好友请求
    ID_AUTH_FRIEND_RSP = 1014,  //认证好友回复
    ID_NOTIFY_AUTH_FRIEND_REQ = 1015, //通知用户认证好友申请
    // 文本聊天与在线状态
    ID_TEXT_CHAT_MSG_REQ = 1017,  //文本聊天信息请求
    ID_TEXT_CHAT_MSG_RSP = 1018,  //文本聊天信息回复
    ID_NOTIFY_TEXT_CHAT_MSG_REQ = 1019, //通知用户文本聊天信息
    ID_NOTIFY_OFF_LINE_REQ = 1021, //通知用户下线
    ID_HEART_BEAT_REQ = 1023,      //心跳请求
    ID_HEART_BEAT_RSP = 1024,       //心跳回复
    // 会话和历史消息
    ID_LOAD_CHAT_THREAD_REQ = 1025,      //加载聊天线程
    ID_LOAD_CHAT_THREAD_RSP = 1026,      //加载聊天线程回复
    ID_CREATE_PRIVATE_CHAT_REQ = 1027, //创建私聊请求
    ID_CREATE_PRIVATE_CHAT_RSP = 1028, //创建私聊回复
    ID_LOAD_CHAT_MSG_REQ = 1029,      //加载聊天消息
    ID_LOAD_CHAT_MSG_RSP = 1030,      //加载聊天消息
    // 通用文件与头像传输
    ID_UPLOAD_HEAD_ICON_REQ = 1031,      //上传头像请求
    ID_UPLOAD_HEAD_ICON_RSP = 1032,      //上传头像回复
    ID_DOWN_LOAD_FILE_REQ = 1033,             //下载文件请求
    ID_DOWN_LOAD_FILE_RSP = 1034,           //下载文件回复
    // 图片聊天记录：ChatServer 侧的消息创建与通知
    ID_IMG_CHAT_MSG_REQ = 1035,            //图片聊天消息请求
    ID_IMG_CHAT_MSG_RSP = 1036,           //图片聊天信息回复
    // 图片/文件资源：ResourceServer 侧的首块同步、分块上传和下载
    ID_IMG_CHAT_UPLOAD_REQ = 1037,        //上传聊天图片资源
    ID_IMG_CHAT_UPLOAD_RSP = 1038,        //上传聊天图片资源回复

    ID_NOTIFY_IMG_CHAT_MSG_REQ = 1039,   //通知用户图片聊天信息

    //这里文件和图片使用统一的逻辑
    ID_FILE_INFO_SYNC_REQ = 1041,    //文件信息同步请求
    ID_FILE_INFO_SYNC_RSP = 1042,     //文件信息同步回复

    //图片相关请求
    ID_IMG_CHAT_CONTINUE_UPLOAD_REQ = 1043,  //续传聊天图片资源请求
    ID_IMG_CHAT_CONTINUE_UPLOAD_RSP = 1044,  //续传聊天图片资源回复
    ID_IMG_CHAT_DOWN_INFO_SYNC_REQ = 1045,  //获取图片下载信息同步请求
    ID_IMG_CHAT_DOWN_INFO_SYNC_RSP = 1046,  //获取图片下载信息同步回复
    ID_IMG_CHAT_DOWN_REQ = 1047,    //聊天图片下载请求
    ID_IMG_CHAT_DOWN_RSP = 1048,     //聊天图片下载回复

    // 文件聊天记录：ChatServer 侧的消息创建与通知
    ID_FILE_CHAT_MSG_REQ = 1049,            //文件聊天消息请求
    ID_FILE_CHAT_MSG_RSP = 1050,           //文件聊天信息回复
    // 文件资源：ResourceServer 侧的首块同步、分块上传和下载
    ID_FILE_CHAT_UPLOAD_REQ = 1051,        //上传聊天文件资源
    ID_FILE_CHAT_UPLOAD_RSP = 1052,        //上传聊天文件资源回复

    // 文件相关请求
    ID_FILE_CHAT_CONTINUE_UPLOAD_REQ = 1053,  //续传聊天文件资源请求
    ID_FILE_CHAT_CONTINUE_UPLOAD_RSP = 1054,  //续传聊天文件资源回复
    ID_FILE_CHAT_DOWN_INFO_SYNC_REQ = 1055,  //获取文件下载信息同步请求
    ID_FILE_CHAT_DOWN_INFO_SYNC_RSP = 1056,  //获取文件下载信息同步回复
    ID_FILE_CHAT_DOWN_REQ = 1057,    //聊天文件下载请求
    ID_FILE_CHAT_DOWN_RSP = 1058,     //聊天文件下载回复
    ID_NOTIFY_FILE_CHAT_MSG_REQ = 1059   //通知用户文件聊天信息
};

#define USERIPPREFIX  "uip_"
#define USERTOKENPREFIX  "utoken_"
#define IPCOUNTPREFIX  "ipcount_"
#define USER_BASE_INFO "ubaseinfo_"
#define LOGIN_COUNT  "logincount"
#define NAME_INFO  "nameinfo_"
#define LOCK_PREFIX "lock_"
#define USER_SESSION_PREFIX "usession_"
#define LOCK_COUNT "lockcount"

//分布式锁的持有时间
#define LOCK_TIME_OUT 10
//分布式锁的重试时间
#define ACQUIRE_TIME_OUT 5

enum MsgStatus {
	UN_READ = 0,  //对方未读
	SEND_FAILED = 1,  //发送失败
	READED = 2,  //对方已读
	UN_UPLOAD = 3 //未上传完成
};



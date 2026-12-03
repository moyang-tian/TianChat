// ChatServer.cpp : 此文件包含 "main" 函数。程序执行将在此处开始并结束。
//

#include "LogicSystem.h"
#include <csignal>
#include <thread>
#include <mutex>
#include <limits>
#include <iostream>
#include "AsioIOServicePool.h"
#include "CServer.h"
#include "ConfigMgr.h"
#include "RedisMgr.h"
#include "ChatServiceImpl.h"
#include "const.h"
#include "Logger.h"

using namespace std;
bool bstop = false;
std::condition_variable cond_quit;
std::mutex mutex_quit;

namespace {
	uint64_t ReadUnsignedConfig(
		SectionInfo section,
		const std::string& key,
		uint64_t default_value)
	{
		const std::string value = section[key];
		if (value.empty()) {
			return default_value;
		}
		try {
			std::size_t parsed_length = 0;
			const auto parsed_value = std::stoull(value, &parsed_length);
			if (parsed_length != value.size()) {
				return default_value;
			}
			return parsed_value;
		}
		catch (...) {
			return default_value;
		}
	}
}

int main()
{
	auto& cfg = ConfigMgr::Inst();
	auto server_name = cfg["SelfServer"]["Name"];
	LoggerConfig logger_config;
	auto logger_section = cfg["Logger"];
	if (!logger_section["Directory"].empty()) {
		logger_config.directory = logger_section["Directory"];
	}
	if (!logger_section["ServiceName"].empty()) {
		logger_config.service_name = logger_section["ServiceName"];
	}
	else if (!server_name.empty()) {
		logger_config.service_name = server_name;
	}
	logger_config.max_file_size_bytes = ReadUnsignedConfig(
		logger_section,
		"MaxFileSizeBytes",
		logger_config.max_file_size_bytes);
	logger_config.max_directory_size_bytes = ReadUnsignedConfig(
		logger_section,
		"MaxDirectorySizeBytes",
		logger_config.max_directory_size_bytes);
	logger_config.retention_days = ReadUnsignedConfig(
		logger_section,
		"RetentionDays",
		logger_config.retention_days);
	logger_config.max_queue_bytes = ReadUnsignedConfig(
		logger_section,
		"MaxQueueBytes",
		logger_config.max_queue_bytes);
	logger_config.max_entry_bytes = ReadUnsignedConfig(
		logger_section,
		"MaxEntryBytes",
		logger_config.max_entry_bytes);
	logger_config.flush_bytes = ReadUnsignedConfig(
		logger_section,
		"FlushBytes",
		logger_config.flush_bytes);
	const auto flush_interval_ms = ReadUnsignedConfig(
		logger_section,
		"FlushIntervalMs",
		logger_config.flush_interval_ms);
	if (flush_interval_ms <= std::numeric_limits<uint32_t>::max()) {
		logger_config.flush_interval_ms =
			static_cast<uint32_t>(flush_interval_ms);
	}

	auto logger = Logger::GetInstance();
	if (!logger->Start(logger_config)) {
		std::cerr << "Logger start failed, ChatServer will not start." << std::endl;
		return 1;
	}
	if (!logger->WriteAndFlush(LogRequest{
		"ChatServer logger started successfully",
		LogLevel::Debug
	})) {
		std::cerr << "Logger initial flush failed, ChatServer will not start."
			<< std::endl;
		logger->Stop();
		return 1;
	}

	try {
		auto pool = AsioIOServicePool::GetInstance();
		//将登录数设置为0
		RedisMgr::GetInstance()->HSet(LOGIN_COUNT, server_name, "0");
		Defer derfer ([server_name]() {
				RedisMgr::GetInstance()->HDel(LOGIN_COUNT, server_name);
				RedisMgr::GetInstance()->Close();
			});

		boost::asio::io_context  io_context;
		auto port_str = cfg["SelfServer"]["Port"];
		//创建Cserver智能指针
		auto pointer_server = std::make_shared<CServer>(io_context, atoi(port_str.c_str()));
		//启动定时器
		pointer_server->StartTimer();

		//定义一个GrpcServer

		std::string server_address(cfg["SelfServer"]["Host"] + ":" + cfg["SelfServer"]["RPCPort"]);
		ChatServiceImpl service;
		grpc::ServerBuilder builder;
		// 监听端口和添加服务
		builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());
		builder.RegisterService(&service);
		service.RegisterServer(pointer_server);
		// 构建并启动gRPC服务器
		std::unique_ptr<grpc::Server> server(builder.BuildAndStart());
		TIANCHAT_LOG_DEBUG("RPC Server listening on " << server_address);

		//单独启动一个线程处理grpc服务
		std::thread  grpc_server_thread([&server]() {
				server->Wait();
			});

	
		boost::asio::signal_set signals(io_context, SIGINT, SIGTERM);
		signals.async_wait([&io_context, pool, &server](auto, auto) {
			io_context.stop();
			pool->Stop();
			server->Shutdown();
			LogicSystem::GetInstance()->SetServer(nullptr);
			});
		
	
		//将Cserver注册给逻辑类方便以后清除连接
		LogicSystem::GetInstance()->SetServer(pointer_server);
		io_context.run();

		grpc_server_thread.join();
		pointer_server->StopTimer();
		pointer_server.reset();
		logger->Stop();
		return 0;
	}
	catch (std::exception& e) {
		TIANCHAT_LOG_FLUSH(LogLevel::Error, "ChatServer exception: " << e.what());
		logger->Stop();
		return 1;
	}

}


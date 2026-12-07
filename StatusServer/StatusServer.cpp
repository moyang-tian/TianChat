// StatusServer.cpp : 此文件包含 "main" 函数。程序执行将在此处开始并结束。
//

#include <iostream>
#include <json/json.h>
#include <json/value.h>
#include <json/reader.h>
#include "const.h"
#include "ConfigMgr.h"
#include "hiredis.h"
#include "RedisMgr.h"
#include "MysqlMgr.h"
#include "AsioIOServicePool.h"
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <limits>
#include <boost/asio.hpp>
#include "StatusServiceImpl.h"
#include "Logger.h"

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

void RunServer() {
	auto & cfg = ConfigMgr::Inst();
	
	std::string server_address(cfg["StatusServer"]["Host"]+":"+ cfg["StatusServer"]["Port"]);
	StatusServiceImpl service;

	grpc::ServerBuilder builder;
	// 监听端口和添加服务
	builder.AddListeningPort(server_address, grpc::InsecureServerCredentials());
	builder.RegisterService(&service);

	// 构建并启动gRPC服务器
	std::unique_ptr<grpc::Server> server(builder.BuildAndStart());
	TIANCHAT_LOG_DEBUG("StatusServer listening on " << server_address);

	// 创建Boost.Asio的io_context
	boost::asio::io_context io_context;
	// 创建signal_set用于捕获SIGINT
	boost::asio::signal_set signals(io_context, SIGINT, SIGTERM);

	// 设置异步等待SIGINT信号
	signals.async_wait([&server, &io_context](const boost::system::error_code& error, int signal_number) {
		if (!error) {
			TIANCHAT_LOG_INFO("StatusServer shutting down");
			server->Shutdown(); // 优雅地关闭服务器
			io_context.stop(); // 停止io_context
		}
		});

	// 在单独的线程中运行io_context
	std::thread([&io_context]() { io_context.run(); }).detach();

	// 等待服务器关闭
	server->Wait();

}

int main(int argc, char** argv) {
	auto& cfg = ConfigMgr::Inst();
	LoggerConfig logger_config;
	auto logger_section = cfg["Logger"];
	if (!logger_section["Directory"].empty()) {
		logger_config.directory = logger_section["Directory"];
	}
	if (!logger_section["ServiceName"].empty()) {
		logger_config.service_name = logger_section["ServiceName"];
	}
	logger_config.max_file_size_bytes = ReadUnsignedConfig(
		logger_section, "MaxFileSizeBytes", logger_config.max_file_size_bytes);
	logger_config.max_directory_size_bytes = ReadUnsignedConfig(
		logger_section, "MaxDirectorySizeBytes", logger_config.max_directory_size_bytes);
	logger_config.retention_days = ReadUnsignedConfig(
		logger_section, "RetentionDays", logger_config.retention_days);
	logger_config.max_queue_bytes = ReadUnsignedConfig(
		logger_section, "MaxQueueBytes", logger_config.max_queue_bytes);
	logger_config.max_entry_bytes = ReadUnsignedConfig(
		logger_section, "MaxEntryBytes", logger_config.max_entry_bytes);
	logger_config.flush_bytes = ReadUnsignedConfig(
		logger_section, "FlushBytes", logger_config.flush_bytes);
	const auto flush_interval_ms = ReadUnsignedConfig(
		logger_section, "FlushIntervalMs", logger_config.flush_interval_ms);
	if (flush_interval_ms <= std::numeric_limits<uint32_t>::max()) {
		logger_config.flush_interval_ms =
			static_cast<uint32_t>(flush_interval_ms);
	}
	auto logger = Logger::GetInstance();
	if (!logger->Start(logger_config)) {
		std::cerr << "Logger start failed, StatusServer will not start." << std::endl;
		return EXIT_FAILURE;
	}
	if (!logger->WriteAndFlush(LogRequest{
		"StatusServer logger started successfully",
		LogLevel::Debug
	})) {
		std::cerr << "Logger initial flush failed, StatusServer will not start."
			<< std::endl;
		logger->Stop();
		return EXIT_FAILURE;
	}

	try {
		RunServer();
		RedisMgr::GetInstance()->Close();
		logger->Stop();
		return EXIT_SUCCESS;
	}
	catch (std::exception const& e) {
		TIANCHAT_LOG_FLUSH(LogLevel::Error, "StatusServer exception: " << e.what());
		logger->Stop();
		RedisMgr::GetInstance()->Close();
		return EXIT_FAILURE;
	}

	return 0;
}



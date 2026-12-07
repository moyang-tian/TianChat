// GateServer.cpp : 此文件包含 "main" 函数。程序执行将在此处开始并结束。
//

#include <iostream>
#include <limits>
#include <json/json.h>
#include <json/value.h>
#include <json/reader.h>
#include "const.h"
#include "CServer.h"
#include "ConfigMgr.h"
#include "hiredis.h"
#include "RedisMgr.h"
#include "MysqlMgr.h"
#include "AsioIOServicePool.h"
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

int main()
{
	auto& gCfgMgr = ConfigMgr::Inst();
	LoggerConfig logger_config;
	auto logger_section = gCfgMgr["Logger"];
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
		std::cerr << "Logger start failed, GateServer will not start." << std::endl;
		return EXIT_FAILURE;
	}
	if (!logger->WriteAndFlush(LogRequest{
		"GateServer logger started successfully",
		LogLevel::Debug
	})) {
		std::cerr << "Logger initial flush failed, GateServer will not start."
			<< std::endl;
		logger->Stop();
		return EXIT_FAILURE;
	}

	try
	{
		MysqlMgr::GetInstance();
		RedisMgr::GetInstance();
		std::string gate_port_str = gCfgMgr["GateServer"]["Port"];
		unsigned short gate_port = atoi(gate_port_str.c_str());
		net::io_context ioc{ 1 };
		boost::asio::signal_set signals(ioc, SIGINT, SIGTERM);
		signals.async_wait([&ioc](const boost::system::error_code& error, int signal_number) {

			if (error) {
				return;
			}
			ioc.stop();
			});
		std::make_shared<CServer>(ioc, gate_port)->Start();
		TIANCHAT_LOG_DEBUG("GateServer listening on port=" << gate_port);
		ioc.run();
		RedisMgr::GetInstance()->Close();
		logger->Stop();
		return EXIT_SUCCESS;
	}
	catch (std::exception const& e)
	{
		TIANCHAT_LOG_FLUSH(LogLevel::Error, "GateServer exception: " << e.what());
		logger->Stop();
		RedisMgr::GetInstance()->Close();
		return EXIT_FAILURE;
	}

}


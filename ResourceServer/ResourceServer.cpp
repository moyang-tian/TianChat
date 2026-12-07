#include "LogicSystem.h"
#include <csignal>
#include <thread>
#include <mutex>
#include <limits>
#include <iostream>
#include "AsioIOServicePool.h"
#include "CServer.h"
#include "ConfigMgr.h"
#include <boost/filesystem.hpp>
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

using namespace std;
bool bstop = false;
std::condition_variable cond_quit;
std::mutex mutex_quit;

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
		std::cerr << "Logger start failed, ResourceServer will not start." << std::endl;
		return 1;
	}
	if (!logger->WriteAndFlush(LogRequest{
		"ResourceServer logger started successfully",
		LogLevel::Debug
	})) {
		std::cerr << "Logger initial flush failed, ResourceServer will not start."
			<< std::endl;
		logger->Stop();
		return 1;
	}

	std::shared_ptr<AsioIOServicePool> pool = nullptr;
	try {
		pool = AsioIOServicePool::GetInstance();

		boost::asio::io_context  io_context;
		boost::asio::signal_set signals(io_context, SIGINT, SIGTERM);
		signals.async_wait([&io_context, pool](auto, auto) {
			io_context.stop();
			pool->Stop();
			});
		auto port_str = cfg["SelfServer"]["Port"];
		{
			CServer s(io_context, atoi(port_str.c_str()));
			io_context.run();
		}
		logger->Stop();
		return 0;
	}
	catch (std::exception& e) {
		if (pool) {
			pool->Stop();
		}
		TIANCHAT_LOG_FLUSH(LogLevel::Error, "ResourceServer exception: " << e.what());
		logger->Stop();
		return 1;
	}

}

#pragma once

#include "Singleton.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <sstream>
#include <string>
#include <thread>
#include <utility>

enum class LogLevel {
	// 日志级别决定最终输出的级别标签，以及是否写入致命独立目录。
	Debug,
	Info,
	Warning,
	Error,
	Fatal
};

enum class LoggerState {
	// 只有 Running 状态接受新的日志请求；状态变化受互斥量保护。
	NotStarted,
	Running,
	Stopping,
	Stopped
};

struct LoggerConfig {
	// 这些阈值分别限制队列内存、单文件大小、日志目录大小和普通日志刷写频率。
	std::string directory = "logs";
	std::string service_name = "chatserver";
	uint64_t max_file_size_bytes = 100ULL * 1024ULL * 1024ULL;
	uint64_t max_directory_size_bytes = 1ULL * 1024ULL * 1024ULL * 1024ULL;
	uint64_t retention_days = 7;
	uint64_t max_queue_bytes = 8ULL * 1024ULL * 1024ULL;
	uint64_t max_entry_bytes = 64ULL * 1024ULL;
	uint64_t flush_bytes = 64ULL * 1024ULL;
	uint32_t flush_interval_ms = 200;
};

// 调用方提供业务内容和调用位置；Logger 入队时补充时间、线程和序列号等运行元数据。
struct LogRequest {
	std::string _content;
	LogLevel _level = LogLevel::Info;
	std::string _file;
	int _line = 0;
	std::string _function;
};

struct LogItem {
	// 队列中保存的是完整且自有数据的记录。字符串移动到这里后，不依赖调用方的生命周期。
	LogItem(
		LogRequest request,
		std::chrono::system_clock::time_point timestamp,
		std::thread::id thread_id,
		uint64_t sequence,
		bool need_flush = false,
		std::shared_ptr<std::promise<bool>> completion = nullptr)
		: _content(std::move(request._content)),
		  _level(request._level),
		  _timestamp(timestamp),
		  _thread_id(thread_id),
		  _file(std::move(request._file)),
		  _line(request._line),
		  _function(std::move(request._function)),
		  _sequence(sequence),
		  _need_flush(need_flush),
		  _completion(std::move(completion))
	{ }

	std::string _content;
	LogLevel _level;
	std::chrono::system_clock::time_point _timestamp;
	std::thread::id _thread_id;
	std::string _file;
	int _line;
	std::string _function;
	uint64_t _sequence;
	bool _need_flush;
	// 只有 WriteAndFlush 携带 promise，工作线程通过它返回真实的写入和刷写结果。
	std::shared_ptr<std::promise<bool>> _completion;
};

class Logger : public Singleton<Logger>
{
public:
	~Logger();

	bool Start(const LoggerConfig& config = LoggerConfig{});
	void Stop();

	// 异步写入。Logger 未运行、单条日志过大或队列没有空间时返回 false。
	bool Write(LogRequest request);

	// FIFO 刷写屏障。只有当前记录写入并完成 fflush 后才返回，之前的记录已经按序处理。
	bool WriteAndFlush(LogRequest request);

	LoggerState GetState() const;

private:
	friend class Singleton<Logger>;

	Logger() = default;
	Logger(const Logger&) = delete;
	Logger& operator=(const Logger&) = delete;

	bool Enqueue(
		LogRequest request,
		bool need_flush,
		bool wait_for_space,
		bool wait_for_completion);

	// 唯一的消费者，也是执行格式化、文件写入和刷写的唯一线程。
	void WorkerLoop();
	bool ProcessItem(const LogItem& item);
	bool FlushFiles();
	void FailPendingItems();

	bool EnsureNormalFile(const std::string& date, std::size_t incoming_bytes);
	bool EnsureFatalFile(const std::string& date, std::size_t incoming_bytes);
	bool OpenNormalFile(const std::string& date);
	bool OpenFatalFile(const std::string& date);
	void CloseFiles();
	void CleanupNormalFiles();
	void EnforceDirectoryLimit();

	bool WriteLine(std::FILE* file, uint64_t& current_size,
		const std::string& line, bool flush);
	bool OpenUniqueFile(const std::filesystem::path& path,
		std::FILE** file, int& error_code);

	void ReportIoFailure(const char* message);
	void WriteFallback(const std::string& line);

	static bool IsValidServiceName(const std::string& service_name);
	static std::string BuildInstanceId();
	static std::string CurrentUtcDate();
	static std::string FormatTimestamp(
		std::chrono::system_clock::time_point timestamp);
	static const char* LevelName(LogLevel level);
	static std::string FormatLine(const LogItem& item);

	mutable std::mutex _mutex;
	std::mutex _lifecycle_mutex;
	std::condition_variable _queue_cv;
	std::condition_variable _space_cv;

	// 业务线程在 _mutex 保护下把新记录放入暂存队列。
	std::queue<LogItem> _staging_queue;
	// 工作线程按 FIFO 消费此队列；刷写屏障和普通记录共用顺序，后续记录不能越过屏障。
	std::queue<LogItem> _processing_queue;
	std::thread _worker_thread;

	LoggerState _state = LoggerState::NotStarted;
	LoggerConfig _config;
	uint64_t _pending_bytes = 0;
	uint64_t _pending_flush_items = 0;
	uint64_t _next_sequence = 0;
	uint64_t _dropped_count = 0;

	// 文件句柄只由工作线程使用，在日期变化或达到大小阈值时轮转替换。
	std::FILE* _normal_file = nullptr;
	std::FILE* _fatal_file = nullptr;
	std::filesystem::path _normal_file_path;
	std::filesystem::path _fatal_file_path;
	std::string _instance_id;
	std::string _normal_file_date;
	std::string _fatal_file_date;
	uint64_t _normal_file_sequence = 0;
	uint64_t _fatal_file_sequence = 0;
	uint64_t _normal_file_size = 0;
	uint64_t _fatal_file_size = 0;
	bool _io_error_reported = false;
};

// 统一构造日志请求，捕获调用位置并把流式表达式转换成字符串。
// 宏不负责写入文件，真正的排队和落盘仍由 Logger 完成。
#define TIANCHAT_LOG(level, expression) do { \
	std::ostringstream tianchat_log_stream; \
	tianchat_log_stream << expression; \
	Logger::GetInstance()->Write(LogRequest{ \
		tianchat_log_stream.str(), level, __FILE__, __LINE__, __FUNCTION__ }); \
} while (false)

// 仅在启动成功、关键错误或退出前等必须确认落盘的场景使用。
#define TIANCHAT_LOG_FLUSH(level, expression) do { \
	std::ostringstream tianchat_log_stream; \
	tianchat_log_stream << expression; \
	Logger::GetInstance()->WriteAndFlush(LogRequest{ \
		tianchat_log_stream.str(), level, __FILE__, __LINE__, __FUNCTION__ }); \
} while (false)

// 下面的快捷宏只固定级别，调用方仍然可以使用 << 拼接结构化上下文。
#define TIANCHAT_LOG_DEBUG(expression) TIANCHAT_LOG(LogLevel::Debug, expression)
#define TIANCHAT_LOG_INFO(expression) TIANCHAT_LOG(LogLevel::Info, expression)
#define TIANCHAT_LOG_WARNING(expression) TIANCHAT_LOG(LogLevel::Warning, expression)
#define TIANCHAT_LOG_ERROR(expression) TIANCHAT_LOG(LogLevel::Error, expression)
#define TIANCHAT_LOG_FATAL(expression) TIANCHAT_LOG_FLUSH(LogLevel::Fatal, expression)

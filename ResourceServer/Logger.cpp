#include "Logger.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <iomanip>
#include <io.h>
#include <process.h>
#include <random>
#include <sstream>
#include <sys/stat.h>
#include <sys/types.h>
#include <share.h>
#include <vector>

namespace {
	// 致命日志使用独立目录，普通日志的保留清理不会误删最高优先级的诊断信息。
	const std::filesystem::path kFatalDirectoryName = "fatal";

	uint64_t ItemSize(const LogItem& item)
	{
		return static_cast<uint64_t>(item._content.size()) + 1ULL;
	}

	bool IsSamePath(const std::filesystem::path& left,
		const std::filesystem::path& right)
	{
		std::error_code error_code;
		auto normalized_left = std::filesystem::weakly_canonical(left, error_code);
		if (error_code) {
			error_code.clear();
		}
		auto normalized_right = std::filesystem::weakly_canonical(right, error_code);
		if (error_code) {
			return left == right;
		}
		return normalized_left == normalized_right;
	}
}

Logger::~Logger()
{
	// Stop 具有幂等性。析构时等待已经接收的记录离开工作线程，再释放文件句柄。
	Stop();
}

bool Logger::Start(const LoggerConfig& config)
{
	// 生命周期操作使用独立互斥量串行化，避免并发 Start/Stop 创建或等待错误的工作线程。
	std::lock_guard<std::mutex> lifecycle_lock(_lifecycle_mutex);

	{
		std::lock_guard<std::mutex> lock(_mutex);
		if (_state != LoggerState::NotStarted) {
			return false;
		}
	}

	if (config.directory.empty() ||
		!IsValidServiceName(config.service_name) ||
		config.max_file_size_bytes == 0 ||
		config.max_directory_size_bytes == 0 ||
		config.max_queue_bytes == 0 ||
		config.max_entry_bytes == 0 ||
		config.flush_bytes == 0 ||
		config.flush_interval_ms == 0 ||
		config.max_entry_bytes >= config.max_file_size_bytes) {
		return false;
	}

	_config = config;
	_instance_id = BuildInstanceId();
	_normal_file_sequence = 0;
	_fatal_file_sequence = 0;
	_normal_file_size = 0;
	_fatal_file_size = 0;
	_normal_file_date.clear();
	_fatal_file_date.clear();
	_io_error_reported = false;

	std::error_code error_code;
	std::filesystem::create_directories(
		std::filesystem::path(_config.directory) / _config.service_name,
		error_code);
	if (error_code) {
		return false;
	}

	const auto date = CurrentUtcDate();
	// 在发布 Running 状态前打开第一个普通日志文件，保证 Start 成功后已有可用的输出路径。
	if (!OpenNormalFile(date)) {
		CloseFiles();
		return false;
	}
	CleanupNormalFiles();

	{
		std::lock_guard<std::mutex> lock(_mutex);
		_state = LoggerState::Running;
	}

	try {
		// 业务线程不执行文件 I/O，所有日志写入都由这个专用工作线程串行完成。
		_worker_thread = std::thread(&Logger::WorkerLoop, this);
	}
	catch (...) {
		{
			std::lock_guard<std::mutex> lock(_mutex);
			_state = LoggerState::NotStarted;
		}
		CloseFiles();
		return false;
	}

	return true;
}

void Logger::Stop()
{
	std::lock_guard<std::mutex> lifecycle_lock(_lifecycle_mutex);

	{
		std::lock_guard<std::mutex> lock(_mutex);
		if (_state == LoggerState::NotStarted ||
			_state == LoggerState::Stopped) {
			return;
		}
		_state = LoggerState::Stopping;
	}

	// 先拒绝新请求并唤醒工作线程，再等待两个队列排空，保留 Stop 调用前已接收记录的顺序。
	_queue_cv.notify_all();
	_space_cv.notify_all();

	if (_worker_thread.joinable() &&
		_worker_thread.get_id() != std::this_thread::get_id()) {
		_worker_thread.join();
	}
}

bool Logger::Write(LogRequest request)
{
	const bool is_fatal = request._level == LogLevel::Fatal;
	return Enqueue(std::move(request), is_fatal, false, false);
}

bool Logger::WriteAndFlush(LogRequest request)
{
	// 刷写请求和普通请求进入同一个 FIFO 队列。promise 完成时，所有更早的记录都已写入并刷写。
	return Enqueue(std::move(request), true, true, true);
}

LoggerState Logger::GetState() const
{
	std::lock_guard<std::mutex> lock(_mutex);
	return _state;
}

bool Logger::Enqueue(
	LogRequest request,
	bool need_flush,
	bool wait_for_space,
	bool wait_for_completion)
{
	// 按字节而不是按条数限制内存。单条大日志不能让队列占用不可控的内存。
	const uint64_t item_bytes =
		static_cast<uint64_t>(request._content.size()) + 1ULL;
	std::shared_ptr<std::promise<bool>> completion;
	std::future<bool> completion_future;
	if (wait_for_completion) {
		completion = std::make_shared<std::promise<bool>>();
		completion_future = completion->get_future();
	}

	{
		std::unique_lock<std::mutex> lock(_mutex);
		if (_state != LoggerState::Running ||
			request._content.size() > _config.max_entry_bytes ||
			item_bytes > _config.max_queue_bytes) {
			++_dropped_count;
			return false;
		}

		auto has_space = [this, item_bytes]() {
			return _state != LoggerState::Running ||
				_pending_bytes <= _config.max_queue_bytes - item_bytes;
		};
		while (!has_space()) {
			if (!wait_for_space) {
				++_dropped_count;
				return false;
			}
			_space_cv.wait(lock, has_space);
		}

		if (_state != LoggerState::Running) {
			++_dropped_count;
			return false;
		}

		_staging_queue.emplace(
			std::move(request),
			std::chrono::system_clock::now(),
			std::this_thread::get_id(),
			++_next_sequence,
			need_flush,
			std::move(completion));
		_pending_bytes += item_bytes;
		if (need_flush) {
			++_pending_flush_items;
		}
	}

	_queue_cv.notify_one();

	if (!wait_for_completion) {
		return true;
	}

	return completion_future.get();
}

void Logger::WorkerLoop()
{
	try {
		for (;;) {
			LogItem item(
				LogRequest{},
				std::chrono::system_clock::now(),
				std::this_thread::get_id(),
				0);

			{
				std::unique_lock<std::mutex> lock(_mutex);
				if (_processing_queue.empty()) {
					// 在停机、出现刷写屏障、达到字节阈值或定时器到期时唤醒；
					// 定时器用于限制低流量普通日志在内存中的停留时间。
					_queue_cv.wait_for(
						lock,
						std::chrono::milliseconds(_config.flush_interval_ms),
						[this]() {
							return _state == LoggerState::Stopping ||
								_pending_bytes >= _config.flush_bytes ||
								_pending_flush_items > 0;
						});

					// 在持有队列锁时一次转移完整批次，保持 FIFO 顺序并减少重复加解锁。
					while (!_staging_queue.empty()) {
						_processing_queue.push(std::move(_staging_queue.front()));
						_staging_queue.pop();
					}
				}

				if (_processing_queue.empty()) {
					if (_state == LoggerState::Stopping) {
						break;
					}
					continue;
				}

				// 取出一条记录后立即释放互斥量，再执行磁盘 I/O，避免慢磁盘阻塞生产者。
				item = std::move(_processing_queue.front());
				_processing_queue.pop();
				_pending_bytes -= std::min<uint64_t>(
					_pending_bytes, ItemSize(item));
				if (item._need_flush && _pending_flush_items > 0) {
					--_pending_flush_items;
				}
			}

			_space_cv.notify_all();

			bool success = false;
			try {
				success = ProcessItem(item);
			}
			catch (...) {
				ReportIoFailure("unexpected logger worker error");
			}

			if (item._completion) {
				try {
					item._completion->set_value(success);
				}
				catch (...) {
					// 调用方可能已经放弃 future；不能因此停止工作线程。
				}
			}

			// 两个队列都没有记录时刷写普通批次。WriteAndFlush 已在 ProcessItem 中刷写，
			// 因此只有完成该屏障后才能设置 promise 的结果。
			bool batch_finished = false;
			{
				std::lock_guard<std::mutex> lock(_mutex);
				batch_finished = _processing_queue.empty() &&
					_staging_queue.empty();
			}
			if (batch_finished && !FlushFiles()) {
				ReportIoFailure("logger batch flush failed");
			}
		}
	}
	catch (...) {
		ReportIoFailure("logger worker stopped unexpectedly");
		FailPendingItems();
	}

	CloseFiles();
	{
		std::lock_guard<std::mutex> lock(_mutex);
		_state = LoggerState::Stopped;
	}
	_queue_cv.notify_all();
	_space_cv.notify_all();
}

bool Logger::ProcessItem(const LogItem& item)
{
	// 根据级别选择输出流，并在日期变化或达到文件大小上限时先执行轮转。
	const std::string line = FormatLine(item);
#ifdef _DEBUG
	// 控制台输出也由日志工作线程执行，保证它与文件日志保持同一消费顺序。
	if (item._level == LogLevel::Debug) {
		std::fputs(line.c_str(), stdout);
		std::fflush(stdout);

	}
#endif

	const bool is_fatal = item._level == LogLevel::Fatal;
	const std::string date = CurrentUtcDate();

	std::FILE* file = nullptr;
	uint64_t* current_size = nullptr;
	bool ready = false;
	if (is_fatal) {
		ready = EnsureFatalFile(date, line.size());
		file = _fatal_file;
		current_size = &_fatal_file_size;
	}
	else {
		ready = EnsureNormalFile(date, line.size());
		file = _normal_file;
		current_size = &_normal_file_size;
	}

	if (!ready || file == nullptr || current_size == nullptr) {
		ReportIoFailure("unable to open logger file");
		WriteFallback(line);
		return false;
	}

	// 致命记录和显式刷写屏障立即 fflush；普通记录可以等到批次完成时统一刷写。
	const bool success = WriteLine(
		file,
		*current_size,
		line,
		item._need_flush || is_fatal);
	if (!success) {
		WriteFallback(line);
	}
	return success;
}

bool Logger::FlushFiles()
{
	// 一个批次可能同时包含普通和致命记录，因此两个流都要刷写；fflush 将 C 运行库缓冲区
	// 的数据提交到操作系统文件句柄，但不等同于断电级持久化。
	bool success = true;
	if (_normal_file != nullptr && std::fflush(_normal_file) != 0) {
		success = false;
	}
	if (_fatal_file != nullptr && std::fflush(_fatal_file) != 0) {
		success = false;
	}
	return success;
}

void Logger::FailPendingItems()
{
	// 工作线程异常时必须唤醒等待 WriteAndFlush 的调用方，不能让 future 永久阻塞；
	// 该路径中的排队记录都不能报告为已经成功持久化。
	std::lock_guard<std::mutex> lock(_mutex);
	while (!_processing_queue.empty()) {
		auto& item = _processing_queue.front();
		if (item._completion) {
			try {
				item._completion->set_value(false);
			}
			catch (...) {
			}
		}
		_processing_queue.pop();
	}
	while (!_staging_queue.empty()) {
		auto& item = _staging_queue.front();
		if (item._completion) {
			try {
				item._completion->set_value(false);
			}
			catch (...) {
			}
		}
		_staging_queue.pop();
	}
	_pending_bytes = 0;
	_pending_flush_items = 0;
}

bool Logger::EnsureNormalFile(const std::string& date, std::size_t incoming_bytes)
{
	// 日期变化会创建新的日期目录和文件序列。只有新文件可用后才清理旧目录，
	// 清理失败不能阻止当前进程继续记录日志。
	if (_normal_file == nullptr || _normal_file_date != date) {
		if (_normal_file != nullptr) {
			std::fclose(_normal_file);
			_normal_file = nullptr;
		}
		_normal_file_size = 0;
		_normal_file_date = date;
		_normal_file_sequence = 0;
		const bool opened = OpenNormalFile(date);
		if (opened) {
			CleanupNormalFiles();
		}
		return opened;
	}

	if (_normal_file_size > 0 &&
		_normal_file_size + incoming_bytes > _config.max_file_size_bytes) {
		// 写入新行前检查轮转。判断使用格式化后的完整行长度，不把一条日志拆到两个文件。
		std::fclose(_normal_file);
		_normal_file = nullptr;
		_normal_file_size = 0;
		++_normal_file_sequence;
		return OpenNormalFile(date);
	}

	return true;
}

bool Logger::EnsureFatalFile(const std::string& date, std::size_t incoming_bytes)
{
	// 致命文件也按日期和大小轮转，但始终位于致命目录，不参与普通日志清理。
	if (_fatal_file == nullptr || _fatal_file_date != date) {
		if (_fatal_file != nullptr) {
			std::fclose(_fatal_file);
			_fatal_file = nullptr;
		}
		_fatal_file_size = 0;
		_fatal_file_date = date;
		_fatal_file_sequence = 0;
		return OpenFatalFile(date);
	}

	if (_fatal_file_size > 0 &&
		_fatal_file_size + incoming_bytes > _config.max_file_size_bytes) {
		std::fclose(_fatal_file);
		_fatal_file = nullptr;
		_fatal_file_size = 0;
		++_fatal_file_sequence;
		return OpenFatalFile(date);
	}

	return true;
}

bool Logger::OpenNormalFile(const std::string& date)
{
	// 目录结构为“根目录/服务名/UTC 日期”。实例 ID 区分不同进程启动，分片序号区分同一进程内
	// 因大小轮转创建的多个文件。
	const std::filesystem::path date_directory =
		std::filesystem::path(_config.directory) /
		_config.service_name /
		date;
	std::error_code error_code;
	std::filesystem::create_directories(date_directory, error_code);
	if (error_code) {
		ReportIoFailure("unable to create normal logger directory");
		return false;
	}

	for (uint64_t attempt = 0; attempt < 10000; ++attempt) {
		const uint64_t sequence = _normal_file_sequence + attempt;
		const std::filesystem::path path = date_directory /
			(_config.service_name + "_" + _instance_id + "_" +
			std::to_string(sequence) + ".log");
		std::FILE* file = nullptr;
		int open_error = 0;
		// O_EXCL 使文件名分配具备跨进程原子性。发生重名时尝试下一个序号，其他错误视为真实 I/O 失败。
		if (OpenUniqueFile(path, &file, open_error)) {
			_normal_file = file;
			_normal_file_path = path;
			_normal_file_date = date;
			_normal_file_sequence = sequence;
			_normal_file_size = 0;
			return true;
		}
		if (open_error != EEXIST) {
			ReportIoFailure("unable to create normal logger file");
			return false;
		}
	}

	ReportIoFailure("unable to choose a unique normal logger file");
	return false;
}

bool Logger::OpenFatalFile(const std::string& date)
{
	// 致命文件使用独立路径和序号，便于运维检索高严重级别记录，也避免被普通清理误删。
	const std::filesystem::path date_directory =
		std::filesystem::path(_config.directory) /
		_config.service_name /
		kFatalDirectoryName /
		date;
	std::error_code error_code;
	std::filesystem::create_directories(date_directory, error_code);
	if (error_code) {
		ReportIoFailure("unable to create fatal logger directory");
		return false;
	}

	for (uint64_t attempt = 0; attempt < 10000; ++attempt) {
		const uint64_t sequence = _fatal_file_sequence + attempt;
		const std::filesystem::path path = date_directory /
			(_config.service_name + "_" + _instance_id + "_fatal_" +
			std::to_string(sequence) + ".log");
		std::FILE* file = nullptr;
		int open_error = 0;
		if (OpenUniqueFile(path, &file, open_error)) {
			_fatal_file = file;
			_fatal_file_path = path;
			_fatal_file_date = date;
			_fatal_file_sequence = sequence;
			_fatal_file_size = 0;
			return true;
		}
		if (open_error != EEXIST) {
			ReportIoFailure("unable to create fatal logger file");
			return false;
		}
	}

	ReportIoFailure("unable to choose a unique fatal logger file");
	return false;
}

void Logger::CloseFiles()
{
	// 只在工作线程或生命周期控制路径关闭文件。关闭前先 fflush，尽可能保存停机前已接收的记录。
	if (_normal_file != nullptr) {
		std::fflush(_normal_file);
		std::fclose(_normal_file);
		_normal_file = nullptr;
	}
	if (_fatal_file != nullptr) {
		std::fflush(_fatal_file);
		std::fclose(_fatal_file);
		_fatal_file = nullptr;
	}
}

void Logger::CleanupNormalFiles()
{
	// 保留天数只作用于普通日志日期目录。致命目录在这里跳过，交给独立运维策略处理。
	const std::filesystem::path service_directory =
		std::filesystem::path(_config.directory) / _config.service_name;
	std::error_code error_code;
	const auto now = std::filesystem::file_time_type::clock::now();
	for (std::filesystem::directory_iterator iterator(
		service_directory, error_code), end;
		iterator != end && !error_code; iterator.increment(error_code)) {
		const auto& entry = *iterator;
		if (!entry.is_directory(error_code) ||
			entry.path().filename() == kFatalDirectoryName) {
			error_code.clear();
			continue;
		}

		if (_config.retention_days == 0) {
			continue;
		}

		const auto last_write =
			std::filesystem::last_write_time(entry.path(), error_code);
		if (error_code) {
			error_code.clear();
			continue;
		}
		const auto retention = std::chrono::hours(
			static_cast<int64_t>(_config.retention_days) * 24);
		if (now - last_write > retention) {
			std::filesystem::remove_all(entry.path(), error_code);
			error_code.clear();
		}
	}
	EnforceDirectoryLimit();
}

void Logger::EnforceDirectoryLimit()
{
	// 收集普通 .log 文件并按最旧优先排序，删除已关闭文件直到满足目录总大小上限；
	// 当前打开的文件受保护，避免活动日志被删除后产生不可解释的写入行为。
	struct FileInfo {
		std::filesystem::path path;
		std::filesystem::file_time_type write_time;
		uint64_t size;
	};

	const std::filesystem::path service_directory =
		std::filesystem::path(_config.directory) / _config.service_name;
	std::vector<FileInfo> files;
	uint64_t total_size = 0;
	std::error_code error_code;

	if (!std::filesystem::exists(service_directory, error_code) || error_code) {
		return;
	}

	for (std::filesystem::recursive_directory_iterator iterator(
		service_directory, error_code), end;
		iterator != end && !error_code; iterator.increment(error_code)) {
		const auto& entry = *iterator;
		const auto entry_path = entry.path();
		if (std::find(entry_path.begin(), entry_path.end(),
			kFatalDirectoryName) != entry_path.end()) {
			iterator.disable_recursion_pending();
			continue;
		}
		if (!entry.is_regular_file(error_code)) {
			error_code.clear();
			continue;
		}
		const std::string filename = entry_path.filename().string();
		if (entry_path.extension().string() != ".log" ||
			filename.rfind(_config.service_name + "_", 0) != 0) {
			continue;
		}
		const auto size = entry.file_size(error_code);
		if (error_code) {
			error_code.clear();
			continue;
		}
		const auto write_time = entry.last_write_time(error_code);
		if (error_code) {
			error_code.clear();
			continue;
		}
		files.push_back({ entry.path(), write_time,
			static_cast<uint64_t>(size) });
		total_size += static_cast<uint64_t>(size);
	}

	if (total_size <= _config.max_directory_size_bytes) {
		return;
	}

	std::sort(files.begin(), files.end(),
		[](const FileInfo& left, const FileInfo& right) {
			return left.write_time < right.write_time;
		});
	for (const auto& file : files) {
		if (total_size <= _config.max_directory_size_bytes) {
			break;
		}
		if (IsSamePath(file.path, _normal_file_path) ||
			IsSamePath(file.path, _fatal_file_path)) {
			continue;
		}
		if (std::filesystem::remove(file.path, error_code)) {
			total_size -= file.size;
		}
		error_code.clear();
	}
}

bool Logger::WriteLine(
	std::FILE* file,
	uint64_t& current_size,
	const std::string& line,
	bool flush)
{
	// fwrite 可能只写入部分字节。部分写入必须视为失败，不能报告为完整持久化，
	// 调用方随后通过备用通道输出已经格式化的日志。
	const std::size_t written =
		std::fwrite(line.data(), 1, line.size(), file);
	current_size += static_cast<uint64_t>(written);
	if (written != line.size()) {
		ReportIoFailure("logger file write failed");
		return false;
	}
	if (flush && std::fflush(file) != 0) {
		ReportIoFailure("logger file flush failed");
		return false;
	}
	return true;
}

bool Logger::OpenUniqueFile(
	const std::filesystem::path& path,
	std::FILE** file,
	int& error_code)
{
	// 使用独占创建，避免两个服务实例静默写入同一个文件。Windows 文件描述符成功占用路径后，
	// 再转换为 FILE 流供后续批量写入。
	int descriptor = -1;
	const errno_t open_result = _wsopen_s(
		&descriptor,
		path.wstring().c_str(),
		_O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY,
		_SH_DENYWR,
		_S_IREAD | _S_IWRITE);
	error_code = static_cast<int>(open_result);
	if (open_result != 0) {
		return false;
	}

	*file = _wfdopen(descriptor, L"wb");
	if (*file == nullptr) {
		_close(descriptor);
		std::error_code remove_error;
		std::filesystem::remove(path, remove_error);
		error_code = errno;
		return false;
	}
	return true;
}

void Logger::ReportIoFailure(const char* message)
{
	// 避免记录日志失败时再次调用 Logger 形成递归。第一次失败直接输出到 stderr，
	// 即使日志目录不可写，标准错误通道通常仍可用于告警。
	if (_io_error_reported) {
		return;
	}
	_io_error_reported = true;
	std::fputs("[Logger] ", stderr);
	std::fputs(message, stderr);
	std::fputc('\n', stderr);
	std::fflush(stderr);
}

void Logger::WriteFallback(const std::string& line)
{
	// 这是已经格式化日志行的最后降级副本，不再次入队，因为队列或日志文件本身可能正是故障点。
	std::fwrite(line.data(), 1, line.size(), stderr);
	std::fflush(stderr);
}

bool Logger::IsValidServiceName(const std::string& service_name)
{
	// 服务名会进入目录和文件名，因此拒绝路径语法，防止配置逃逸出日志根目录。
	if (service_name.empty() || service_name == "." || service_name == "..") {
		return false;
	}
	for (const unsigned char character : service_name) {
		if (!(std::isalnum(character) || character == '_' || character == '-')) {
			return false;
		}
	}
	return true;
}

std::string Logger::BuildInstanceId()
{
	// 进程 ID、毫秒时间戳和随机部分共同构成实例 ID，重启时无需持久化分片序号也能避免重名。
	std::random_device random_device;
	uint64_t random_part = 0;
	try {
		random_part =
			(static_cast<uint64_t>(random_device()) << 32) ^ random_device();
	}
	catch (...) {
		random_part = static_cast<uint64_t>(
			std::chrono::high_resolution_clock::now().time_since_epoch().count());
	}

	const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::system_clock::now().time_since_epoch()).count();
	std::ostringstream stream;
	stream << _getpid() << "_" << now << "_" << std::hex << random_part;
	return stream.str();
}

std::string Logger::CurrentUtcDate()
{
	// 目录边界使用 UTC，避免多个服务仅因本地时区不同而把同一时刻写入不同日期目录。
	const auto now = std::chrono::system_clock::to_time_t(
		std::chrono::system_clock::now());
	std::tm utc_time{};
	gmtime_s(&utc_time, &now);
	char buffer[16] = {};
	std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &utc_time);
	return buffer;
}

std::string Logger::FormatTimestamp(
	std::chrono::system_clock::time_point timestamp)
{
	// 目录日期使用 UTC；详细时间使用服务器本地时间，方便运维人员直接阅读。
	const auto seconds = std::chrono::time_point_cast<std::chrono::seconds>(
		timestamp);
	const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
		timestamp - seconds).count();
	const auto time = std::chrono::system_clock::to_time_t(seconds);
	std::tm local_time{};
	localtime_s(&local_time, &time);
	char buffer[32] = {};
	std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local_time);
	std::ostringstream stream;
	stream << buffer << "." << std::setfill('0') << std::setw(3)
		<< milliseconds;
	return stream.str();
}

const char* Logger::LevelName(LogLevel level)
{
	switch (level) {
	case LogLevel::Debug:
		return "DEBUG";
	case LogLevel::Info:
		return "INFO";
	case LogLevel::Warning:
		return "WARNING";
	case LogLevel::Error:
		return "ERROR";
	case LogLevel::Fatal:
		return "FATAL";
	default:
		return "UNKNOWN";
	}
}

std::string Logger::FormatLine(const LogItem& item)
{
	// 入队时先捕获元数据，工作线程随后统一格式化，因此每行的时间、序号、线程和调用位置稳定可靠。
	std::ostringstream stream;
	stream << "[" << FormatTimestamp(item._timestamp) << "]"
		<< " [" << LevelName(item._level) << "]"
		<< " [seq=" << item._sequence << "]"
		<< " [tid=" << item._thread_id << "]";
	if (!item._file.empty()) {
		stream << " [file=" << item._file << ":" << item._line << "]";
	}
	if (!item._function.empty()) {
		stream << " [function=" << item._function << "]";
	}
	stream << " " << item._content << "\n";
	return stream.str();
}

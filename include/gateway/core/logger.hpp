#pragma once

#include <string>
#include <sstream>
#include <iostream>
#include <chrono>
#include <iomanip>
#include <mutex>
#include <memory>
#include <fstream>
#include <vector>

namespace gateway {

/**
 * @brief 日志级别
 */
enum class LogLevel {
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warning = 3,
    Error = 4,
    Fatal = 5
};

/**
 * @brief 将日志级别转换为字符串
 */
inline const char* log_level_to_string(LogLevel level) {
    switch (level) {
        case LogLevel::Trace:   return "TRACE";
        case LogLevel::Debug:   return "DEBUG";
        case LogLevel::Info:    return "INFO";
        case LogLevel::Warning: return "WARN";
        case LogLevel::Error:   return "ERROR";
        case LogLevel::Fatal:   return "FATAL";
        default:                return "UNKNOWN";
    }
}

/**
 * @brief 日志输出接口
 */
class ILogSink {
public:
    virtual ~ILogSink() = default;
    virtual void write(LogLevel level, const std::string& message) = 0;
};

/**
 * @brief 控制台日志输出
 */
class ConsoleSink : public ILogSink {
public:
    void write(LogLevel level, const std::string& message) override {
        std::ostream& out = (level >= LogLevel::Error) ? std::cerr : std::cout;
        out << message << std::endl;
    }
};

/**
 * @brief 文件日志输出
 */
class FileSink : public ILogSink {
public:
    explicit FileSink(const std::string& filename)
        : file_(filename, std::ios::app)
    {}

    void write(LogLevel /*level*/, const std::string& message) override {
        if (file_.is_open()) {
            file_ << message << std::endl;
            file_.flush();
        }
    }

private:
    std::ofstream file_;
};

/**
 * @brief 日志记录器
 */
class Logger {
public:
    static Logger& instance() {
        static Logger logger;
        return logger;
    }

    void set_level(LogLevel level) {
        level_ = level;
    }

    LogLevel level() const {
        return level_;
    }

    void add_sink(std::shared_ptr<ILogSink> sink) {
        std::lock_guard<std::mutex> lock(mutex_);
        sinks_.push_back(std::move(sink));
    }

    void clear_sinks() {
        std::lock_guard<std::mutex> lock(mutex_);
        sinks_.clear();
    }

    template<typename... Args>
    void log(LogLevel level, const char* file, int line, Args&&... args) {
        if (level < level_) {
            return;
        }

        std::ostringstream oss;
        oss << format_timestamp() << " "
            << "[" << log_level_to_string(level) << "] "
            << "[" << extract_filename(file) << ":" << line << "] ";
        
        ((oss << std::forward<Args>(args)), ...);

        std::string message = oss.str();

        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& sink : sinks_) {
            sink->write(level, message);
        }
    }

private:
    Logger() : level_(LogLevel::Info) {
        // 默认添加控制台输出
        sinks_.push_back(std::make_shared<ConsoleSink>());
    }

    static std::string format_timestamp() {
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()) % 1000;

        std::ostringstream oss;
        oss << std::put_time(std::localtime(&time), "%Y-%m-%d %H:%M:%S")
            << '.' << std::setfill('0') << std::setw(3) << ms.count();
        return oss.str();
    }

    static const char* extract_filename(const char* path) {
        const char* file = path;
        while (*path) {
            if (*path == '/' || *path == '\\') {
                file = path + 1;
            }
            ++path;
        }
        return file;
    }

    LogLevel level_;
    std::mutex mutex_;
    std::vector<std::shared_ptr<ILogSink>> sinks_;
};

// 日志宏
#define LOG_TRACE(...) \
    gateway::Logger::instance().log(gateway::LogLevel::Trace, __FILE__, __LINE__, __VA_ARGS__)

#define LOG_DEBUG(...) \
    gateway::Logger::instance().log(gateway::LogLevel::Debug, __FILE__, __LINE__, __VA_ARGS__)

#define LOG_INFO(...) \
    gateway::Logger::instance().log(gateway::LogLevel::Info, __FILE__, __LINE__, __VA_ARGS__)

#define LOG_WARNING(...) \
    gateway::Logger::instance().log(gateway::LogLevel::Warning, __FILE__, __LINE__, __VA_ARGS__)

#define LOG_ERROR(...) \
    gateway::Logger::instance().log(gateway::LogLevel::Error, __FILE__, __LINE__, __VA_ARGS__)

#define LOG_FATAL(...) \
    gateway::Logger::instance().log(gateway::LogLevel::Fatal, __FILE__, __LINE__, __VA_ARGS__)

} // namespace gateway

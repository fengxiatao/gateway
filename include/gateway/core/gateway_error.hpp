#pragma once

#include <string>
#include <optional>
#include <ostream>

namespace gateway {

/**
 * @brief 网关错误类型枚举
 */
enum class ErrorCode {
    TemplateParseError,      // 模板解析错误
    TemplateValidationError, // 模板验证错误
    ProtocolError,           // 协议通信错误
    DeviceOffline,           // 设备离线
    CloudPlatformError,      // 云平台错误
    DataParseError,          // 数据解析错误
    IoError,                 // IO 错误
    ConfigError,             // 配置错误
    TimeoutError,            // 超时错误
    AuthenticationError,     // 认证错误
    Unknown                  // 未知错误
};

/**
 * @brief 将错误码转换为字符串
 */
inline const char* error_code_to_string(ErrorCode code) {
    switch (code) {
        case ErrorCode::TemplateParseError:      return "TemplateParseError";
        case ErrorCode::TemplateValidationError: return "TemplateValidationError";
        case ErrorCode::ProtocolError:           return "ProtocolError";
        case ErrorCode::DeviceOffline:           return "DeviceOffline";
        case ErrorCode::CloudPlatformError:      return "CloudPlatformError";
        case ErrorCode::DataParseError:          return "DataParseError";
        case ErrorCode::IoError:                 return "IoError";
        case ErrorCode::ConfigError:             return "ConfigError";
        case ErrorCode::TimeoutError:            return "TimeoutError";
        case ErrorCode::AuthenticationError:     return "AuthenticationError";
        case ErrorCode::Unknown:                 return "Unknown";
        default:                                 return "Unknown";
    }
}

/**
 * @brief 网关错误类
 * 
 * 包含错误码、错误消息和可选的位置信息（用于解析错误）
 */
class GatewayError {
public:
    /**
     * @brief 构造函数
     */
    GatewayError(ErrorCode code, std::string message, std::string location = "")
        : code_(code)
        , message_(std::move(message))
        , location_(location.empty() ? std::nullopt : std::make_optional(std::move(location)))
    {}

    // 工厂方法
    static GatewayError templateParseError(const std::string& msg, const std::string& location = "") {
        return GatewayError(ErrorCode::TemplateParseError, msg, location);
    }

    static GatewayError templateValidationError(const std::string& msg, const std::string& location = "") {
        return GatewayError(ErrorCode::TemplateValidationError, msg, location);
    }

    static GatewayError protocolError(const std::string& protocol, const std::string& msg) {
        return GatewayError(ErrorCode::ProtocolError, protocol + ": " + msg);
    }

    static GatewayError deviceOffline(const std::string& deviceId) {
        return GatewayError(ErrorCode::DeviceOffline, "Device offline: " + deviceId);
    }

    static GatewayError cloudPlatformError(const std::string& platform, const std::string& msg) {
        return GatewayError(ErrorCode::CloudPlatformError, platform + ": " + msg);
    }

    static GatewayError dataParseError(const std::string& msg, const std::string& location = "") {
        return GatewayError(ErrorCode::DataParseError, msg, location);
    }

    static GatewayError ioError(const std::string& msg) {
        return GatewayError(ErrorCode::IoError, msg);
    }

    static GatewayError configError(const std::string& msg) {
        return GatewayError(ErrorCode::ConfigError, msg);
    }

    static GatewayError timeoutError(const std::string& msg) {
        return GatewayError(ErrorCode::TimeoutError, msg);
    }

    static GatewayError authenticationError(const std::string& msg) {
        return GatewayError(ErrorCode::AuthenticationError, msg);
    }

    // 访问器
    [[nodiscard]] ErrorCode code() const noexcept { return code_; }
    [[nodiscard]] const std::string& message() const noexcept { return message_; }
    [[nodiscard]] const std::optional<std::string>& location() const noexcept { return location_; }
    [[nodiscard]] bool has_location() const noexcept { return location_.has_value(); }

    // 格式化输出
    [[nodiscard]] std::string to_string() const {
        std::string result = "[" + std::string(error_code_to_string(code_)) + "] " + message_;
        if (location_) {
            result += " at " + *location_;
        }
        return result;
    }

    // 比较操作符
    bool operator==(const GatewayError& other) const {
        return code_ == other.code_ && message_ == other.message_ && location_ == other.location_;
    }

    bool operator!=(const GatewayError& other) const {
        return !(*this == other);
    }

private:
    ErrorCode code_;
    std::string message_;
    std::optional<std::string> location_;
};

// 流输出操作符
inline std::ostream& operator<<(std::ostream& os, ErrorCode code) {
    return os << error_code_to_string(code);
}

inline std::ostream& operator<<(std::ostream& os, const GatewayError& error) {
    return os << error.to_string();
}

} // namespace gateway

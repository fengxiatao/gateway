#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/model/protocol_config.hpp"
#include "gateway/model/data_point.hpp"
#include <memory>
#include <vector>
#include <functional>
#include <string>
#include <unordered_map>
#include <chrono>
#include <optional>

namespace gateway {

/**
 * @brief 云平台类型枚举
 */
enum class CloudPlatformType {
    Xiaomi,     // 小米 IoT
    Tuya,       // 涂鸦
    Unknown
};

inline const char* cloud_platform_type_to_string(CloudPlatformType type) {
    switch (type) {
        case CloudPlatformType::Xiaomi: return "xiaomi";
        case CloudPlatformType::Tuya:   return "tuya";
        default:                        return "unknown";
    }
}

inline std::optional<CloudPlatformType> cloud_platform_type_from_string(const std::string& str) {
    if (str == "xiaomi" || str == "xiaomi_cloud") return CloudPlatformType::Xiaomi;
    if (str == "tuya" || str == "tuya_cloud")     return CloudPlatformType::Tuya;
    return std::nullopt;
}

/**
 * @brief 云平台凭证
 */
struct CloudCredentials {
    CloudPlatformType platform;
    std::string accessId;       // Access ID / App ID
    std::string accessSecret;   // Access Secret / App Secret
    std::string region;         // 区域 (cn, us, eu, etc.)
    
    bool operator==(const CloudCredentials& other) const {
        return platform == other.platform &&
               accessId == other.accessId &&
               accessSecret == other.accessSecret &&
               region == other.region;
    }
};

/**
 * @brief 云端设备信息
 */
struct CloudDevice {
    std::string deviceId;       // 设备 ID
    std::string name;           // 设备名称
    std::string productId;      // 产品 ID
    std::string model;          // 设备型号
    bool online;                // 在线状态
    std::chrono::system_clock::time_point lastActiveTime; // 最后活跃时间
    
    bool operator==(const CloudDevice& other) const {
        return deviceId == other.deviceId &&
               name == other.name &&
               productId == other.productId &&
               model == other.model &&
               online == other.online;
    }
};

/**
 * @brief 设备状态
 */
struct DeviceState {
    std::string deviceId;
    std::unordered_map<std::string, Value> properties; // 属性名 -> 值
    std::chrono::system_clock::time_point timestamp;
    
    bool operator==(const DeviceState& other) const {
        return deviceId == other.deviceId &&
               properties == other.properties;
    }
};

/**
 * @brief 设备控制命令
 */
struct DeviceCommand {
    std::string commandId;      // 命令 ID / DP ID
    Value value;                // 命令值
    
    bool operator==(const DeviceCommand& other) const {
        return commandId == other.commandId &&
               value == other.value;
    }
};


/**
 * @brief 云平台桥接器接口
 * 第三方云平台集成的统一接口
 */
class ICloudBridge {
public:
    virtual ~ICloudBridge() = default;

    /// 云平台类型
    virtual CloudPlatformType platformType() const = 0;

    /// 初始化连接
    virtual Result<void, GatewayError> initialize(const CloudCredentials& credentials) = 0;

    /// 关闭连接
    virtual Result<void, GatewayError> shutdown() = 0;

    /// 检查是否已初始化
    virtual bool isInitialized() const = 0;

    /// 获取设备列表
    virtual Result<std::vector<CloudDevice>, GatewayError> listDevices() = 0;

    /// 获取设备状态
    virtual Result<DeviceState, GatewayError> getDeviceState(const std::string& deviceId) = 0;

    /// 控制设备
    virtual Result<void, GatewayError> controlDevice(
        const std::string& deviceId, const DeviceCommand& command) = 0;

    /// 批量控制设备
    virtual Result<void, GatewayError> controlDeviceBatch(
        const std::string& deviceId, const std::vector<DeviceCommand>& commands) = 0;

    /// 订阅设备状态变化
    using StateChangeCallback = std::function<void(const std::string& deviceId, const DeviceState& state)>;
    virtual Result<void, GatewayError> subscribeStateChanges(StateChangeCallback callback) = 0;

    /// 取消订阅
    virtual Result<void, GatewayError> unsubscribeStateChanges() = 0;

    /// 刷新访问令牌（如果需要）
    virtual Result<void, GatewayError> refreshToken() = 0;

    /// 获取最后一次错误信息
    virtual std::string lastError() const = 0;
};

/**
 * @brief 云平台桥接器创建函数类型
 */
using CloudBridgeCreator = std::function<std::unique_ptr<ICloudBridge>()>;

/**
 * @brief 云平台桥接器工厂
 * 负责创建和管理云平台桥接器实例
 */
class CloudBridgeFactory {
public:
    static CloudBridgeFactory& instance();

    /// 注册云平台桥接器
    void registerBridge(CloudPlatformType type, CloudBridgeCreator creator);

    /// 创建云平台桥接器
    std::unique_ptr<ICloudBridge> createBridge(CloudPlatformType type);

    /// 检查云平台是否已注册
    bool hasBridge(CloudPlatformType type) const;

    /// 获取已注册的云平台类型列表
    std::vector<CloudPlatformType> registeredTypes() const;

private:
    CloudBridgeFactory() = default;
    std::unordered_map<CloudPlatformType, CloudBridgeCreator> creators_;
};

/**
 * @brief 凭证安全存储接口
 */
class ICredentialStore {
public:
    virtual ~ICredentialStore() = default;

    /// 存储凭证
    virtual Result<void, GatewayError> store(const std::string& key, const CloudCredentials& credentials) = 0;

    /// 获取凭证
    virtual Result<CloudCredentials, GatewayError> retrieve(const std::string& key) = 0;

    /// 删除凭证
    virtual Result<void, GatewayError> remove(const std::string& key) = 0;

    /// 检查凭证是否存在
    virtual bool exists(const std::string& key) const = 0;

    /// 列出所有凭证键
    virtual std::vector<std::string> listKeys() const = 0;
};

/**
 * @brief 简单的内存凭证存储实现
 * 注意：生产环境应使用加密存储
 */
class InMemoryCredentialStore : public ICredentialStore {
public:
    Result<void, GatewayError> store(const std::string& key, const CloudCredentials& credentials) override;
    Result<CloudCredentials, GatewayError> retrieve(const std::string& key) override;
    Result<void, GatewayError> remove(const std::string& key) override;
    bool exists(const std::string& key) const override;
    std::vector<std::string> listKeys() const override;

private:
    std::unordered_map<std::string, CloudCredentials> credentials_;
};

/**
 * @brief 文件凭证存储实现（带简单加密）
 */
class FileCredentialStore : public ICredentialStore {
public:
    explicit FileCredentialStore(const std::string& storagePath, const std::string& encryptionKey = "");

    Result<void, GatewayError> store(const std::string& key, const CloudCredentials& credentials) override;
    Result<CloudCredentials, GatewayError> retrieve(const std::string& key) override;
    Result<void, GatewayError> remove(const std::string& key) override;
    bool exists(const std::string& key) const override;
    std::vector<std::string> listKeys() const override;

    /// 从文件加载凭证
    Result<void, GatewayError> load();

    /// 保存凭证到文件
    Result<void, GatewayError> save();

private:
    std::string storagePath_;
    std::string encryptionKey_;
    std::unordered_map<std::string, CloudCredentials> credentials_;

    std::string encrypt(const std::string& data) const;
    std::string decrypt(const std::string& data) const;
};

} // namespace gateway

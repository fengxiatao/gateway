#pragma once

#include "gateway/model/data_point.hpp"
#include "gateway/model/device_template.hpp"
#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <thread>
#include <atomic>
#include <condition_variable>
#include <vector>

namespace gateway {

/**
 * @brief 北向通信配置
 */
struct NorthClientConfig {
    std::string broker;                      // MQTT Broker 地址
    uint16_t port = 1883;                    // MQTT 端口
    std::string clientId;                    // 客户端 ID
    std::optional<std::string> username;     // 用户名
    std::optional<std::string> password;     // 密码
    bool useTls = false;                     // 是否使用 TLS
    std::string caCertPath;                  // CA 证书路径
    std::string clientCertPath;              // 客户端证书路径
    std::string clientKeyPath;               // 客户端私钥路径
    
    // 主题配置
    std::string dataUploadTopic = "gateway/{clientId}/data/upload";
    std::string controlDownTopic = "gateway/{clientId}/control/down";
    std::string templateDownTopic = "gateway/{clientId}/template/down";
    std::string statusTopic = "gateway/{clientId}/status";
    
    // 连接参数
    uint32_t keepAliveSeconds = 60;
    uint32_t connectTimeoutMs = 30000;
    uint32_t reconnectDelayMs = 5000;
    uint32_t maxReconnectAttempts = 0;       // 0 表示无限重试
    
    bool operator==(const NorthClientConfig& other) const {
        return broker == other.broker &&
               port == other.port &&
               clientId == other.clientId &&
               username == other.username &&
               password == other.password &&
               useTls == other.useTls;
    }
};

/**
 * @brief 控制指令
 */
struct ControlCommand {
    std::string commandId;                   // 指令 ID
    std::string deviceId;                    // 目标设备 ID
    std::string pointId;                     // 目标数据点 ID
    Value value;                             // 控制值
    std::chrono::system_clock::time_point timestamp;
    
    bool operator==(const ControlCommand& other) const {
        return commandId == other.commandId &&
               deviceId == other.deviceId &&
               pointId == other.pointId &&
               value == other.value;
    }
};

/**
 * @brief 模板下发消息
 */
struct TemplateDownload {
    std::string templateId;                  // 模板 ID
    std::string action;                      // 动作: "add", "update", "delete"
    std::string templateJson;                // 模板 JSON 内容
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief 数据上报消息
 */
struct DataUploadMessage {
    std::string deviceId;
    std::vector<DataPointValue> dataPoints;
    std::chrono::system_clock::time_point timestamp;
    uint32_t retryCount = 0;
};

// 回调类型定义
using ControlCommandCallback = std::function<void(const ControlCommand&)>;
using TemplateDownloadCallback = std::function<void(const TemplateDownload&)>;
using ConnectionStateCallback = std::function<void(bool connected, const std::string& reason)>;

/**
 * @brief 北向云平台通信客户端接口
 * 
 * 需求: 4.1 - WHEN Gateway 启动后 THEN Gateway SHALL 在 30 秒内与云平台建立 MQTT 连接
 * 需求: 4.2 - WHEN 数据点值发生变化 THEN Gateway SHALL 在 1 秒内将变化数据上报云平台
 * 需求: 4.3 - WHEN 云平台下发控制指令 THEN Gateway SHALL 在 500 毫秒内将指令转发给目标南向设备
 * 需求: 4.6 - WHEN 云平台下发设备模板 THEN Gateway SHALL 通过 MQTT 主题接收并触发模板更新流程
 */
class INorthClient {
public:
    virtual ~INorthClient() = default;
    
    /// 连接到云平台
    virtual Result<void, GatewayError> connect(const NorthClientConfig& config) = 0;
    
    /// 断开连接
    virtual Result<void, GatewayError> disconnect() = 0;
    
    /// 检查连接状态
    virtual bool isConnected() const = 0;
    
    /// 上报数据点值
    virtual Result<void, GatewayError> uploadData(const std::string& deviceId,
                                                   const std::vector<DataPointValue>& dataPoints) = 0;
    
    /// 上报设备状态
    virtual Result<void, GatewayError> uploadDeviceStatus(const std::string& deviceId,
                                                           bool online,
                                                           const std::string& message = "") = 0;
    
    /// 上报网关状态
    virtual Result<void, GatewayError> uploadGatewayStatus(const std::string& status,
                                                            const nlohmann::json& metrics = {}) = 0;
    
    /// 设置控制指令回调
    virtual void setControlCommandCallback(ControlCommandCallback callback) = 0;
    
    /// 设置模板下发回调
    virtual void setTemplateDownloadCallback(TemplateDownloadCallback callback) = 0;
    
    /// 设置连接状态回调
    virtual void setConnectionStateCallback(ConnectionStateCallback callback) = 0;
    
    /// 获取待发送消息数量
    virtual size_t pendingMessageCount() const = 0;
};


/**
 * @brief 北向云平台通信客户端实现
 */
class NorthClient : public INorthClient {
public:
    NorthClient();
    ~NorthClient() override;
    
    // INorthClient 接口实现
    Result<void, GatewayError> connect(const NorthClientConfig& config) override;
    Result<void, GatewayError> disconnect() override;
    bool isConnected() const override;
    
    Result<void, GatewayError> uploadData(const std::string& deviceId,
                                           const std::vector<DataPointValue>& dataPoints) override;
    Result<void, GatewayError> uploadDeviceStatus(const std::string& deviceId,
                                                   bool online,
                                                   const std::string& message = "") override;
    Result<void, GatewayError> uploadGatewayStatus(const std::string& status,
                                                    const nlohmann::json& metrics = {}) override;
    
    void setControlCommandCallback(ControlCommandCallback callback) override;
    void setTemplateDownloadCallback(TemplateDownloadCallback callback) override;
    void setConnectionStateCallback(ConnectionStateCallback callback) override;
    
    size_t pendingMessageCount() const override;
    
    // 测试辅助功能
    void setSimulationMode(bool enabled) { simulationMode_ = enabled; }
    bool isSimulationMode() const { return simulationMode_; }
    
    /// 模拟接收控制指令（仅在模拟模式下有效）
    void simulateControlCommand(const ControlCommand& cmd);
    
    /// 模拟接收模板下发（仅在模拟模式下有效）
    void simulateTemplateDownload(const TemplateDownload& tmpl);
    
    /// 获取最后上报的数据（用于测试）
    std::optional<DataUploadMessage> lastUploadedData() const;
    
    /// 获取配置
    const NorthClientConfig& config() const { return config_; }

private:
    // 内部方法
    void reconnectLoop();
    void startReconnect();
    void stopReconnect();
    
    std::string formatTopic(const std::string& topicTemplate) const;
    Result<void, GatewayError> publishMessage(const std::string& topic,
                                               const std::string& payload,
                                               int qos = 1);
    void handleControlMessage(const std::string& payload);
    void handleTemplateMessage(const std::string& payload);
    
    std::string serializeDataPoints(const std::string& deviceId,
                                     const std::vector<DataPointValue>& dataPoints);
    
    // 配置
    NorthClientConfig config_;
    
    // 连接状态
    std::atomic<bool> connected_{false};
    std::string lastError_;
    mutable std::mutex mutex_;
    
    // 回调
    ControlCommandCallback controlCallback_;
    TemplateDownloadCallback templateCallback_;
    ConnectionStateCallback connectionCallback_;
    
    // 自动重连
    std::atomic<bool> reconnecting_{false};
    std::atomic<bool> stopReconnect_{false};
    std::thread reconnectThread_;
    std::condition_variable reconnectCv_;
    std::mutex reconnectMutex_;
    uint32_t reconnectAttempts_ = 0;
    
    // 模拟模式
    bool simulationMode_ = true;
    std::optional<DataUploadMessage> lastUploaded_;
    
    // 待发送消息队列
    std::queue<DataUploadMessage> pendingMessages_;
    mutable std::mutex queueMutex_;
};

} // namespace gateway

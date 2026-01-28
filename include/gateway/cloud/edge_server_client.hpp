#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/model/data_types.hpp"

#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <atomic>
#include <thread>
#include <functional>
#include <queue>
#include <unordered_map>
#include <chrono>
#include <nlohmann/json.hpp>

namespace gateway {

/**
 * @brief 边缘服务器连接状态
 */
enum class EdgeServerStatus {
    Disconnected,
    Connecting,
    Connected,
    Reconnecting,
    Error
};

/**
 * @brief 设备上报数据
 */
struct DeviceReport {
    std::string deviceId;
    std::string deviceType;
    nlohmann::json properties;              // 设备属性/状态
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief 告警数据
 */
struct AlarmReport {
    std::string alarmId;
    std::string deviceId;
    std::string alarmType;
    std::string level;                      // info, warning, error, critical
    std::string message;
    nlohmann::json data;
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief 设备控制命令
 */
struct DeviceCommand {
    std::string commandId;
    std::string deviceId;
    std::string action;
    nlohmann::json params;
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief 命令执行结果
 */
struct CommandResult {
    std::string commandId;
    bool success;
    std::string message;
    nlohmann::json data;
};

/**
 * @brief 设备命令回调
 */
using DeviceCommandCallback = std::function<CommandResult(const DeviceCommand&)>;

/**
 * @brief 连接状态回调
 */
using ConnectionStatusCallback = std::function<void(EdgeServerStatus)>;

/**
 * @brief 边缘算力服务器客户端
 * 
 * 功能:
 * - 与本地边缘算力服务器通信
 * - 设备状态上报
 * - 接收并执行控制命令
 * - 告警上报
 * - 数据缓存和断线重连
 */
class EdgeServerClient {
public:
    EdgeServerClient();
    ~EdgeServerClient();
    
    // ========================================================================
    // 连接管理
    // ========================================================================
    
    /**
     * @brief 初始化并配置
     * @param config 配置 (JSON 格式)
     */
    Result<void, GatewayError> initialize(const nlohmann::json& config);
    
    /**
     * @brief 连接服务器
     */
    Result<void, GatewayError> connect();
    
    /**
     * @brief 断开连接
     */
    void disconnect();
    
    /**
     * @brief 获取连接状态
     */
    EdgeServerStatus getStatus() const;
    
    /**
     * @brief 检查是否已连接
     */
    bool isConnected() const;
    
    /**
     * @brief 设置连接状态回调
     */
    void setStatusCallback(ConnectionStatusCallback callback);
    
    // ========================================================================
    // 数据上报
    // ========================================================================
    
    /**
     * @brief 上报设备状态
     * @param report 设备报告
     */
    Result<void, GatewayError> reportDeviceStatus(const DeviceReport& report);
    
    /**
     * @brief 批量上报设备状态
     * @param reports 设备报告列表
     */
    Result<void, GatewayError> reportDeviceStatusBatch(const std::vector<DeviceReport>& reports);
    
    /**
     * @brief 上报告警
     * @param alarm 告警数据
     */
    Result<void, GatewayError> reportAlarm(const AlarmReport& alarm);
    
    /**
     * @brief 上报事件
     * @param eventType 事件类型
     * @param eventData 事件数据
     */
    Result<void, GatewayError> reportEvent(const std::string& eventType, const nlohmann::json& eventData);
    
    // ========================================================================
    // 命令处理
    // ========================================================================
    
    /**
     * @brief 设置设备命令回调
     * @param callback 命令处理回调
     */
    void setDeviceCommandCallback(DeviceCommandCallback callback);
    
    /**
     * @brief 上报命令执行结果
     * @param result 执行结果
     */
    Result<void, GatewayError> reportCommandResult(const CommandResult& result);
    
    // ========================================================================
    // 数据同步
    // ========================================================================
    
    /**
     * @brief 同步设备列表
     * @param devices 设备列表 (JSON 数组)
     */
    Result<void, GatewayError> syncDeviceList(const nlohmann::json& devices);
    
    /**
     * @brief 获取云端配置
     */
    Result<nlohmann::json, GatewayError> fetchCloudConfig();
    
    /**
     * @brief 获取场景列表
     */
    Result<nlohmann::json, GatewayError> fetchScenes();
    
    // ========================================================================
    // 配置
    // ========================================================================
    
    /**
     * @brief 设置服务器地址
     */
    void setServerUrl(const std::string& url) { serverUrl_ = url; }
    
    /**
     * @brief 设置网关 ID
     */
    void setGatewayId(const std::string& id) { gatewayId_ = id; }
    
    /**
     * @brief 设置认证 Token
     */
    void setAuthToken(const std::string& token) { authToken_ = token; }
    
    /**
     * @brief 设置上报间隔 (秒)
     */
    void setReportInterval(uint32_t seconds) { reportIntervalSeconds_ = seconds; }
    
    /**
     * @brief 设置重连间隔 (秒)
     */
    void setReconnectInterval(uint32_t seconds) { reconnectIntervalSeconds_ = seconds; }
    
    /**
     * @brief 设置是否启用数据缓存
     */
    void setEnableCache(bool enable) { enableCache_ = enable; }

private:
    // HTTP 请求方法
    Result<nlohmann::json, GatewayError> httpGet(const std::string& path);
    Result<nlohmann::json, GatewayError> httpPost(const std::string& path, const nlohmann::json& body);
    
    // WebSocket 连接 (用于实时命令)
    Result<void, GatewayError> connectWebSocket();
    void disconnectWebSocket();
    
    // 消息处理
    void handleWebSocketMessage(const std::string& message);
    
    // 心跳线程
    void heartbeatThread();
    
    // 数据上报线程
    void reportThread();
    
    // 重连线程
    void reconnectThread();
    
    // 处理缓存数据
    void flushCache();
    
    // 添加到缓存
    void addToCache(const nlohmann::json& data);
    
    // 更新连接状态
    void updateStatus(EdgeServerStatus status);
    
    // 配置
    std::string serverUrl_;                 // 服务器 URL
    std::string gatewayId_;                 // 网关 ID
    std::string authToken_;                 // 认证 Token
    uint32_t reportIntervalSeconds_ = 10;   // 上报间隔
    uint32_t reconnectIntervalSeconds_ = 5; // 重连间隔
    uint32_t heartbeatIntervalSeconds_ = 30; // 心跳间隔
    bool enableCache_ = true;               // 启用缓存
    
    // 状态
    std::atomic<EdgeServerStatus> status_{EdgeServerStatus::Disconnected};
    mutable std::mutex statusMutex_;
    ConnectionStatusCallback statusCallback_;
    
    // 命令回调
    DeviceCommandCallback commandCallback_;
    mutable std::mutex callbackMutex_;
    
    // 数据缓存
    mutable std::mutex cacheMutex_;
    std::queue<nlohmann::json> reportCache_;
    static constexpr size_t MAX_CACHE_SIZE = 1000;
    
    // 线程
    std::thread heartbeatThread_;
    std::thread reportThread_;
    std::thread reconnectThread_;
    std::atomic<bool> running_{false};
    
    // WebSocket 连接 (实际实现需要 websocketpp 或类似库)
    // void* wsConnection_ = nullptr;
};

} // namespace gateway

#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include <string>
#include <functional>
#include <memory>
#include <vector>
#include <cstdint>
#include <nlohmann/json.hpp>

namespace gateway {

// WebSocket 连接 ID
using WsConnectionId = uint64_t;

// WebSocket 消息类型
enum class WsMessageType {
    Text,
    Binary,
    Ping,
    Pong,
    Close
};

// WebSocket 消息
struct WsMessage {
    WsMessageType type;
    std::string data;
    WsConnectionId connectionId;
};

// WebSocket 连接信息
struct WsConnectionInfo {
    WsConnectionId id;
    std::string clientIp;
    std::string path;
    std::string userId;      // 认证后的用户ID
    std::string deviceId;    // 关联的设备ID（如果是设备连接）
    bool authenticated = false;
};

// WebSocket 服务器配置
struct WebSocketServerConfig {
    std::string host = "0.0.0.0";
    uint16_t port = 8081;
    uint32_t maxConnections = 1000;
    uint32_t pingIntervalSeconds = 30;
    uint32_t timeoutSeconds = 60;
    bool requireAuth = true;
    std::string jwtSecret;
};

// WebSocket 事件回调
using WsOpenCallback = std::function<void(WsConnectionId, const WsConnectionInfo&)>;
using WsMessageCallback = std::function<void(WsConnectionId, const WsMessage&)>;
using WsCloseCallback = std::function<void(WsConnectionId, int code, const std::string& reason)>;
using WsErrorCallback = std::function<void(WsConnectionId, const std::string& error)>;

// 主题订阅
struct WsSubscription {
    std::string topic;        // 主题名称，支持通配符 device/+/status, device/#
    WsConnectionId connectionId;
};

// WebSocket 服务器接口
class IWebSocketServer {
public:
    virtual ~IWebSocketServer() = default;
    
    virtual Result<void, GatewayError> initialize(const WebSocketServerConfig& config) = 0;
    virtual Result<void, GatewayError> start() = 0;
    virtual void stop() = 0;
    virtual bool isRunning() const = 0;
    
    // 连接管理
    virtual std::vector<WsConnectionInfo> getConnections() const = 0;
    virtual Result<void, GatewayError> closeConnection(WsConnectionId id, 
                                                       int code = 1000, 
                                                       const std::string& reason = "") = 0;
    
    // 消息发送
    virtual Result<void, GatewayError> send(WsConnectionId id, const std::string& message) = 0;
    virtual Result<void, GatewayError> send(WsConnectionId id, const nlohmann::json& message) = 0;
    virtual Result<void, GatewayError> broadcast(const std::string& message) = 0;
    virtual Result<void, GatewayError> broadcast(const nlohmann::json& message) = 0;
    
    // 主题订阅/发布
    virtual void subscribe(WsConnectionId id, const std::string& topic) = 0;
    virtual void unsubscribe(WsConnectionId id, const std::string& topic) = 0;
    virtual Result<void, GatewayError> publish(const std::string& topic, const nlohmann::json& message) = 0;
    
    // 事件回调设置
    virtual void setOnOpen(WsOpenCallback callback) = 0;
    virtual void setOnMessage(WsMessageCallback callback) = 0;
    virtual void setOnClose(WsCloseCallback callback) = 0;
    virtual void setOnError(WsErrorCallback callback) = 0;
};

// 基于 libwebsockets 的 WebSocket 服务器实现
class LibWebSocketServer : public IWebSocketServer {
public:
    LibWebSocketServer();
    ~LibWebSocketServer() override;
    
    Result<void, GatewayError> initialize(const WebSocketServerConfig& config) override;
    Result<void, GatewayError> start() override;
    void stop() override;
    bool isRunning() const override;
    
    std::vector<WsConnectionInfo> getConnections() const override;
    Result<void, GatewayError> closeConnection(WsConnectionId id, 
                                               int code = 1000, 
                                               const std::string& reason = "") override;
    
    Result<void, GatewayError> send(WsConnectionId id, const std::string& message) override;
    Result<void, GatewayError> send(WsConnectionId id, const nlohmann::json& message) override;
    Result<void, GatewayError> broadcast(const std::string& message) override;
    Result<void, GatewayError> broadcast(const nlohmann::json& message) override;
    
    void subscribe(WsConnectionId id, const std::string& topic) override;
    void unsubscribe(WsConnectionId id, const std::string& topic) override;
    Result<void, GatewayError> publish(const std::string& topic, const nlohmann::json& message) override;
    
    void setOnOpen(WsOpenCallback callback) override;
    void setOnMessage(WsMessageCallback callback) override;
    void setOnClose(WsCloseCallback callback) override;
    void setOnError(WsErrorCallback callback) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ========== WebSocket 消息协议定义 ==========

// 客户端 -> 网关 消息类型
namespace WsClientMsgType {
    constexpr const char* AUTH = "auth";              // 认证
    constexpr const char* SUBSCRIBE = "subscribe";    // 订阅主题
    constexpr const char* UNSUBSCRIBE = "unsubscribe";// 取消订阅
    constexpr const char* DEVICE_CONTROL = "device_control";  // 设备控制
    constexpr const char* SCENE_EXECUTE = "scene_execute";    // 执行场景
    constexpr const char* PING = "ping";              // 心跳
}

// 网关 -> 客户端 消息类型
namespace WsServerMsgType {
    constexpr const char* AUTH_RESULT = "auth_result";        // 认证结果
    constexpr const char* DEVICE_STATUS = "device_status";    // 设备状态更新
    constexpr const char* DEVICE_EVENT = "device_event";      // 设备事件
    constexpr const char* ALARM = "alarm";                    // 告警
    constexpr const char* SCENE_RESULT = "scene_result";      // 场景执行结果
    constexpr const char* COMMAND_RESULT = "command_result";  // 命令执行结果
    constexpr const char* PONG = "pong";                      // 心跳响应
    constexpr const char* ERROR = "error";                    // 错误
}

} // namespace gateway

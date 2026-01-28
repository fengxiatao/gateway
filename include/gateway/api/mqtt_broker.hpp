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

// MQTT QoS 等级
enum class MqttQoS {
    AtMostOnce = 0,   // QoS 0
    AtLeastOnce = 1,  // QoS 1
    ExactlyOnce = 2   // QoS 2
};

// MQTT 客户端 ID
using MqttClientId = std::string;

// MQTT 消息
struct MqttMessage {
    std::string topic;
    std::string payload;
    MqttQoS qos;
    bool retain;
    MqttClientId clientId;
};

// MQTT 客户端信息
struct MqttClientInfo {
    MqttClientId clientId;
    std::string username;
    std::string clientIp;
    bool connected;
    std::vector<std::string> subscriptions;
    uint64_t connectedAt;
    uint64_t lastActivity;
};

// MQTT Broker 配置
struct MqttBrokerConfig {
    std::string host = "0.0.0.0";
    uint16_t port = 1883;
    uint16_t wsPort = 9001;       // WebSocket MQTT 端口
    uint32_t maxConnections = 1000;
    uint32_t maxMessageSize = 65536;
    uint32_t keepAliveSeconds = 60;
    
    // 认证配置
    bool requireAuth = true;
    std::string aclFile;          // 访问控制列表文件
    
    // TLS 配置
    bool enableTls = false;
    std::string certFile;
    std::string keyFile;
    uint16_t tlsPort = 8883;
};

// MQTT 事件回调
using MqttConnectCallback = std::function<bool(const MqttClientId&, const std::string& username, const std::string& password)>;
using MqttDisconnectCallback = std::function<void(const MqttClientId&)>;
using MqttPublishCallback = std::function<void(const MqttMessage&)>;
using MqttSubscribeCallback = std::function<bool(const MqttClientId&, const std::string& topic, MqttQoS qos)>;

// MQTT Broker 接口
class IMqttBroker {
public:
    virtual ~IMqttBroker() = default;
    
    virtual Result<void, GatewayError> initialize(const MqttBrokerConfig& config) = 0;
    virtual Result<void, GatewayError> start() = 0;
    virtual void stop() = 0;
    virtual bool isRunning() const = 0;
    
    // 客户端管理
    virtual std::vector<MqttClientInfo> getClients() const = 0;
    virtual Result<void, GatewayError> disconnectClient(const MqttClientId& clientId) = 0;
    
    // 消息发布（网关主动推送）
    virtual Result<void, GatewayError> publish(const std::string& topic, 
                                               const std::string& payload,
                                               MqttQoS qos = MqttQoS::AtLeastOnce,
                                               bool retain = false) = 0;
    virtual Result<void, GatewayError> publish(const std::string& topic,
                                               const nlohmann::json& payload,
                                               MqttQoS qos = MqttQoS::AtLeastOnce,
                                               bool retain = false) = 0;
    
    // 事件回调设置
    virtual void setOnConnect(MqttConnectCallback callback) = 0;
    virtual void setOnDisconnect(MqttDisconnectCallback callback) = 0;
    virtual void setOnPublish(MqttPublishCallback callback) = 0;
    virtual void setOnSubscribe(MqttSubscribeCallback callback) = 0;
};

// 基于 Mosquitto 的 MQTT Broker 实现
class MosquittoMqttBroker : public IMqttBroker {
public:
    MosquittoMqttBroker();
    ~MosquittoMqttBroker() override;
    
    Result<void, GatewayError> initialize(const MqttBrokerConfig& config) override;
    Result<void, GatewayError> start() override;
    void stop() override;
    bool isRunning() const override;
    
    std::vector<MqttClientInfo> getClients() const override;
    Result<void, GatewayError> disconnectClient(const MqttClientId& clientId) override;
    
    Result<void, GatewayError> publish(const std::string& topic, 
                                       const std::string& payload,
                                       MqttQoS qos = MqttQoS::AtLeastOnce,
                                       bool retain = false) override;
    Result<void, GatewayError> publish(const std::string& topic,
                                       const nlohmann::json& payload,
                                       MqttQoS qos = MqttQoS::AtLeastOnce,
                                       bool retain = false) override;
    
    void setOnConnect(MqttConnectCallback callback) override;
    void setOnDisconnect(MqttDisconnectCallback callback) override;
    void setOnPublish(MqttPublishCallback callback) override;
    void setOnSubscribe(MqttSubscribeCallback callback) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ========== MQTT 主题规范 ==========
// 
// 设备状态主题（网关发布）:
//   gateway/{gateway_id}/device/{device_id}/status
//   gateway/{gateway_id}/device/{device_id}/event
//
// 设备控制主题（客户端发布）:
//   gateway/{gateway_id}/device/{device_id}/control
//
// 场景执行主题:
//   gateway/{gateway_id}/scene/{scene_id}/execute
//   gateway/{gateway_id}/scene/{scene_id}/result
//
// 告警主题:
//   gateway/{gateway_id}/alarm
//
// 系统状态:
//   gateway/{gateway_id}/system/status
//   gateway/{gateway_id}/system/config
//

namespace MqttTopics {
    
inline std::string deviceStatus(const std::string& gatewayId, const std::string& deviceId) {
    return "gateway/" + gatewayId + "/device/" + deviceId + "/status";
}

inline std::string deviceEvent(const std::string& gatewayId, const std::string& deviceId) {
    return "gateway/" + gatewayId + "/device/" + deviceId + "/event";
}

inline std::string deviceControl(const std::string& gatewayId, const std::string& deviceId) {
    return "gateway/" + gatewayId + "/device/" + deviceId + "/control";
}

inline std::string sceneExecute(const std::string& gatewayId, const std::string& sceneId) {
    return "gateway/" + gatewayId + "/scene/" + sceneId + "/execute";
}

inline std::string sceneResult(const std::string& gatewayId, const std::string& sceneId) {
    return "gateway/" + gatewayId + "/scene/" + sceneId + "/result";
}

inline std::string alarm(const std::string& gatewayId) {
    return "gateway/" + gatewayId + "/alarm";
}

inline std::string systemStatus(const std::string& gatewayId) {
    return "gateway/" + gatewayId + "/system/status";
}

} // namespace MqttTopics

} // namespace gateway

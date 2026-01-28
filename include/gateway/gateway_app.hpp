#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/api/http_server.hpp"
#include "gateway/api/websocket_server.hpp"
#include "gateway/api/mqtt_broker.hpp"
#include "gateway/edge/scene_manager.hpp"
#include "gateway/cloud/edge_server_client.hpp"
#include "gateway/serial/usb_rs485_manager.hpp"
#include <memory>
#include <string>
#include <nlohmann/json.hpp>

namespace gateway {

// 网关应用配置
struct GatewayAppConfig {
    // 基本信息
    std::string gatewayId = "GW001";
    std::string gatewayName = "智能楼宇网关";
    
    // HTTP 服务配置
    bool enableHttpServer = true;
    uint16_t httpPort = 8080;
    std::string staticFilesPath = "/var/www/gateway";
    
    // WebSocket 服务配置
    bool enableWebSocket = true;
    uint16_t wsPort = 8081;
    
    // MQTT 服务配置
    bool enableMqtt = true;
    uint16_t mqttPort = 1883;
    uint16_t mqttWsPort = 9001;
    
    // 边缘服务器配置
    bool enableEdgeServer = true;
    std::string edgeServerUrl;
    std::string edgeAuthToken;
    
    // 数据存储配置
    std::string dataDir = "/var/lib/gateway";
    std::string configFile = "/etc/gateway/config.json";
    std::string deviceConfigFile = "/etc/gateway/devices.json";
    std::string sceneConfigFile = "/etc/gateway/scenes.json";
    
    // 从 JSON 加载配置
    static GatewayAppConfig fromJson(const nlohmann::json& json);
    nlohmann::json toJson() const;
};

// 网关应用主类
// 负责协调所有子系统的生命周期
class GatewayApp {
public:
    GatewayApp();
    ~GatewayApp();
    
    // 禁止拷贝
    GatewayApp(const GatewayApp&) = delete;
    GatewayApp& operator=(const GatewayApp&) = delete;
    
    // 初始化
    Result<void, GatewayError> initialize(const GatewayAppConfig& config);
    Result<void, GatewayError> initialize(const std::string& configFile);
    
    // 启动/停止
    Result<void, GatewayError> start();
    void stop();
    
    // 运行（阻塞直到收到停止信号）
    void run();
    
    // 状态查询
    bool isRunning() const;
    GatewayAppConfig getConfig() const;
    
    // 获取子系统（供 API 使用）
    std::shared_ptr<IHttpServer> getHttpServer() const;
    std::shared_ptr<IWebSocketServer> getWebSocketServer() const;
    std::shared_ptr<IMqttBroker> getMqttBroker() const;
    std::shared_ptr<SceneManager> getSceneManager() const;
    std::shared_ptr<EdgeServerClient> getEdgeServerClient() const;
    std::shared_ptr<UsbRs485Manager> getUsbRs485Manager() const;

private:
    // 加载设备配置
    Result<void, GatewayError> loadDeviceConfig();
    
    // 加载场景配置
    Result<void, GatewayError> loadSceneConfig();
    
    // 设置信号处理
    void setupSignalHandlers();
    
    // 设置设备状态变更推送
    void setupDeviceStatusPublish();
    
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gateway

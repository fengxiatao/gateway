#include "gateway/gateway_app.hpp"
#include "gateway/api/api_routes.hpp"
#include <fstream>
#include <csignal>
#include <atomic>
#include <condition_variable>
#include <mutex>

namespace gateway {

// 全局停止标志（用于信号处理）
static std::atomic<bool> g_stopRequested{false};
static std::condition_variable g_stopCondition;
static std::mutex g_stopMutex;

static void signalHandler(int signum) {
    if (signum == SIGINT || signum == SIGTERM) {
        g_stopRequested = true;
        g_stopCondition.notify_all();
    }
}

// ========== GatewayAppConfig ==========

GatewayAppConfig GatewayAppConfig::fromJson(const nlohmann::json& json) {
    GatewayAppConfig config;
    
    if (json.contains("gateway_id")) {
        config.gatewayId = json["gateway_id"].get<std::string>();
    }
    if (json.contains("gateway_name")) {
        config.gatewayName = json["gateway_name"].get<std::string>();
    }
    
    if (json.contains("http")) {
        const auto& http = json["http"];
        config.enableHttpServer = http.value("enabled", true);
        config.httpPort = http.value("port", 8080);
        config.staticFilesPath = http.value("static_path", "/var/www/gateway");
    }
    
    if (json.contains("websocket")) {
        const auto& ws = json["websocket"];
        config.enableWebSocket = ws.value("enabled", true);
        config.wsPort = ws.value("port", 8081);
    }
    
    if (json.contains("mqtt")) {
        const auto& mqtt = json["mqtt"];
        config.enableMqtt = mqtt.value("enabled", true);
        config.mqttPort = mqtt.value("port", 1883);
        config.mqttWsPort = mqtt.value("ws_port", 9001);
    }
    
    if (json.contains("edge_server")) {
        const auto& edge = json["edge_server"];
        config.enableEdgeServer = edge.value("enabled", false);
        config.edgeServerUrl = edge.value("url", "");
        config.edgeAuthToken = edge.value("auth_token", "");
    }
    
    if (json.contains("data_dir")) {
        config.dataDir = json["data_dir"].get<std::string>();
    }
    if (json.contains("device_config")) {
        config.deviceConfigFile = json["device_config"].get<std::string>();
    }
    if (json.contains("scene_config")) {
        config.sceneConfigFile = json["scene_config"].get<std::string>();
    }
    
    return config;
}

nlohmann::json GatewayAppConfig::toJson() const {
    return {
        {"gateway_id", gatewayId},
        {"gateway_name", gatewayName},
        {"http", {
            {"enabled", enableHttpServer},
            {"port", httpPort},
            {"static_path", staticFilesPath}
        }},
        {"websocket", {
            {"enabled", enableWebSocket},
            {"port", wsPort}
        }},
        {"mqtt", {
            {"enabled", enableMqtt},
            {"port", mqttPort},
            {"ws_port", mqttWsPort}
        }},
        {"edge_server", {
            {"enabled", enableEdgeServer},
            {"url", edgeServerUrl},
            {"auth_token", edgeAuthToken}
        }},
        {"data_dir", dataDir},
        {"device_config", deviceConfigFile},
        {"scene_config", sceneConfigFile}
    };
}

// ========== GatewayApp::Impl ==========

struct GatewayApp::Impl {
    GatewayAppConfig config;
    std::atomic<bool> running{false};
    
    // 子系统
    std::shared_ptr<MicroHttpServer> httpServer;
    std::shared_ptr<LibWebSocketServer> wsServer;
    std::shared_ptr<MosquittoMqttBroker> mqttBroker;
    std::shared_ptr<SceneManager> sceneManager;
    std::shared_ptr<EdgeServerClient> edgeClient;
    std::shared_ptr<UsbRs485Manager> rs485Manager;
    
    // API 路由
    std::unique_ptr<ApiRoutes> apiRoutes;
};

// ========== GatewayApp ==========

GatewayApp::GatewayApp() : impl_(std::make_unique<Impl>()) {
}

GatewayApp::~GatewayApp() {
    stop();
}

Result<void, GatewayError> GatewayApp::initialize(const GatewayAppConfig& config) {
    impl_->config = config;
    
    // 创建子系统
    impl_->rs485Manager = std::make_shared<UsbRs485Manager>();
    impl_->sceneManager = std::make_shared<SceneManager>();
    impl_->edgeClient = std::make_shared<EdgeServerClient>();
    
    // 初始化 HTTP 服务器
    if (config.enableHttpServer) {
        impl_->httpServer = std::make_shared<MicroHttpServer>();
        
        HttpServerConfig httpConfig;
        httpConfig.port = config.httpPort;
        httpConfig.staticFilesPath = config.staticFilesPath;
        httpConfig.enableCors = true;
        httpConfig.enableStaticFiles = true;
        
        auto result = impl_->httpServer->initialize(httpConfig);
        if (!result.is_ok()) {
            return result;
        }
        
        // 注册 API 路由
        // 注意：这里需要一个真实的 DeviceManager，这里先用 nullptr
        impl_->apiRoutes = std::make_unique<ApiRoutes>(
            impl_->httpServer, nullptr, impl_->sceneManager);
        impl_->apiRoutes->registerAll();
    }
    
    // 初始化 WebSocket 服务器
    if (config.enableWebSocket) {
        impl_->wsServer = std::make_shared<LibWebSocketServer>();
        
        WebSocketServerConfig wsConfig;
        wsConfig.port = config.wsPort;
        
        auto result = impl_->wsServer->initialize(wsConfig);
        if (!result.is_ok()) {
            return result;
        }
        
        // 设置 WebSocket 消息处理
        impl_->wsServer->setOnMessage([](WsConnectionId id, const WsMessage& msg) {
            // TODO: 处理 WebSocket 消息
            (void)id;
            (void)msg;
        });
    }
    
    // 初始化 MQTT Broker
    if (config.enableMqtt) {
        impl_->mqttBroker = std::make_shared<MosquittoMqttBroker>();
        
        MqttBrokerConfig mqttConfig;
        mqttConfig.port = config.mqttPort;
        mqttConfig.wsPort = config.mqttWsPort;
        
        auto result = impl_->mqttBroker->initialize(mqttConfig);
        if (!result.is_ok()) {
            return result;
        }
        
        // 设置 MQTT 消息处理
        impl_->mqttBroker->setOnPublish([](const MqttMessage& msg) {
            // TODO: 处理 MQTT 消息
            (void)msg;
        });
    }
    
    // 初始化边缘服务器客户端
    if (config.enableEdgeServer && !config.edgeServerUrl.empty()) {
        nlohmann::json edgeConfig;
        edgeConfig["server_url"] = config.edgeServerUrl;
        edgeConfig["gateway_id"] = config.gatewayId;
        edgeConfig["auth_token"] = config.edgeAuthToken;
        
        auto result = impl_->edgeClient->initialize(edgeConfig);
        if (!result.is_ok()) {
            // 边缘服务器连接失败不影响网关启动
        }
    }
    
    // 启动串口发现
    // TODO: UsbRs485Manager::startDiscovery 需要实现
    // impl_->rs485Manager->startDiscovery(5000);
    
    // 加载设备和场景配置
    loadDeviceConfig();
    loadSceneConfig();
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> GatewayApp::initialize(const std::string& configFile) {
    std::ifstream file(configFile);
    if (!file.is_open()) {
        // 使用默认配置
        return initialize(GatewayAppConfig{});
    }
    
    try {
        nlohmann::json json;
        file >> json;
        
        auto config = GatewayAppConfig::fromJson(json);
        config.configFile = configFile;
        
        return initialize(config);
    } catch (const std::exception& e) {
        return Result<void, GatewayError>::err(
            GatewayError::configError(std::string("Failed to parse config: ") + e.what()));
    }
}

Result<void, GatewayError> GatewayApp::start() {
    if (impl_->running) {
        return Result<void, GatewayError>::ok();
    }
    
    impl_->running = true;
    
    // 启动 HTTP 服务器
    if (impl_->httpServer) {
        auto result = impl_->httpServer->start();
        if (!result.is_ok()) {
            return result;
        }
    }
    
    // 启动 WebSocket 服务器
    if (impl_->wsServer) {
        auto result = impl_->wsServer->start();
        if (!result.is_ok()) {
            return result;
        }
    }
    
    // 启动 MQTT Broker
    if (impl_->mqttBroker) {
        auto result = impl_->mqttBroker->start();
        if (!result.is_ok()) {
            return result;
        }
    }
    
    // 连接边缘服务器
    if (impl_->edgeClient && impl_->config.enableEdgeServer) {
        impl_->edgeClient->connect();
    }
    
    // 设置设备状态推送
    setupDeviceStatusPublish();
    
    return Result<void, GatewayError>::ok();
}

void GatewayApp::stop() {
    if (!impl_->running) {
        return;
    }
    
    impl_->running = false;
    
    // 停止边缘服务器连接
    if (impl_->edgeClient) {
        impl_->edgeClient->disconnect();
    }
    
    // 停止 MQTT Broker
    if (impl_->mqttBroker) {
        impl_->mqttBroker->stop();
    }
    
    // 停止 WebSocket 服务器
    if (impl_->wsServer) {
        impl_->wsServer->stop();
    }
    
    // 停止 HTTP 服务器
    if (impl_->httpServer) {
        impl_->httpServer->stop();
    }
    
    // 停止串口发现
    // TODO: UsbRs485Manager::stopDiscovery 需要实现
    // impl_->rs485Manager->stopDiscovery();
}

void GatewayApp::run() {
    setupSignalHandlers();
    
    // 等待停止信号
    std::unique_lock<std::mutex> lock(g_stopMutex);
    g_stopCondition.wait(lock, []() { return g_stopRequested.load(); });
    
    stop();
}

bool GatewayApp::isRunning() const {
    return impl_->running;
}

GatewayAppConfig GatewayApp::getConfig() const {
    return impl_->config;
}

std::shared_ptr<IHttpServer> GatewayApp::getHttpServer() const {
    return impl_->httpServer;
}

std::shared_ptr<IWebSocketServer> GatewayApp::getWebSocketServer() const {
    return impl_->wsServer;
}

std::shared_ptr<IMqttBroker> GatewayApp::getMqttBroker() const {
    return impl_->mqttBroker;
}

std::shared_ptr<SceneManager> GatewayApp::getSceneManager() const {
    return impl_->sceneManager;
}

std::shared_ptr<EdgeServerClient> GatewayApp::getEdgeServerClient() const {
    return impl_->edgeClient;
}

std::shared_ptr<UsbRs485Manager> GatewayApp::getUsbRs485Manager() const {
    return impl_->rs485Manager;
}

Result<void, GatewayError> GatewayApp::loadDeviceConfig() {
    std::ifstream file(impl_->config.deviceConfigFile);
    if (!file.is_open()) {
        return Result<void, GatewayError>::ok();  // 配置文件不存在不是错误
    }
    
    try {
        nlohmann::json json;
        file >> json;
        
        // TODO: 根据配置创建设备实例
        
        return Result<void, GatewayError>::ok();
    } catch (const std::exception& e) {
        return Result<void, GatewayError>::err(
            GatewayError::configError(std::string("Failed to load device config: ") + e.what()));
    }
}

Result<void, GatewayError> GatewayApp::loadSceneConfig() {
    std::ifstream file(impl_->config.sceneConfigFile);
    if (!file.is_open()) {
        return Result<void, GatewayError>::ok();
    }
    
    try {
        nlohmann::json json;
        file >> json;
        
        // TODO: 加载场景规则到 sceneManager
        
        return Result<void, GatewayError>::ok();
    } catch (const std::exception& e) {
        return Result<void, GatewayError>::err(
            GatewayError::configError(std::string("Failed to load scene config: ") + e.what()));
    }
}

void GatewayApp::setupSignalHandlers() {
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
}

void GatewayApp::setupDeviceStatusPublish() {
    // TODO: 订阅设备状态变更事件，推送到 WebSocket 和 MQTT
}

} // namespace gateway

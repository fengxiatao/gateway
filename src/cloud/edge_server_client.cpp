#include "gateway/cloud/edge_server_client.hpp"
#include <thread>

namespace gateway {

EdgeServerClient::EdgeServerClient() = default;

EdgeServerClient::~EdgeServerClient() {
    disconnect();
}

Result<void, GatewayError> EdgeServerClient::initialize(const nlohmann::json& config) {
    try {
        if (config.contains("server_url")) {
            serverUrl_ = config["server_url"].get<std::string>();
        }
        if (config.contains("gateway_id")) {
            gatewayId_ = config["gateway_id"].get<std::string>();
        }
        if (config.contains("auth_token")) {
            authToken_ = config["auth_token"].get<std::string>();
        }
        if (config.contains("report_interval")) {
            reportIntervalSeconds_ = config["report_interval"].get<uint32_t>();
        }
        if (config.contains("reconnect_interval")) {
            reconnectIntervalSeconds_ = config["reconnect_interval"].get<uint32_t>();
        }
        if (config.contains("heartbeat_interval")) {
            heartbeatIntervalSeconds_ = config["heartbeat_interval"].get<uint32_t>();
        }
        if (config.contains("enable_cache")) {
            enableCache_ = config["enable_cache"].get<bool>();
        }
        
        return Result<void, GatewayError>::ok();
    } catch (const std::exception& e) {
        return Result<void, GatewayError>::err(
            GatewayError::configError(std::string("Failed to parse config: ") + e.what()));
    }
}

Result<void, GatewayError> EdgeServerClient::connect() {
    if (running_) {
        return Result<void, GatewayError>::ok();
    }
    
    updateStatus(EdgeServerStatus::Connecting);
    
    // 尝试 HTTP 连接测试
    auto testResult = httpGet("/api/v1/health");
    if (!testResult.is_ok()) {
        updateStatus(EdgeServerStatus::Error);
        return Result<void, GatewayError>::err(testResult.error());
    }
    
    // 启动 WebSocket 连接
    auto wsResult = connectWebSocket();
    if (!wsResult.is_ok()) {
        // WebSocket 连接失败不影响 HTTP API
    }
    
    running_ = true;
    updateStatus(EdgeServerStatus::Connected);
    
    // 启动工作线程
    heartbeatThread_ = std::thread(&EdgeServerClient::heartbeatThread, this);
    reportThread_ = std::thread(&EdgeServerClient::reportThread, this);
    
    // 刷新缓存数据
    if (enableCache_) {
        flushCache();
    }
    
    return Result<void, GatewayError>::ok();
}

void EdgeServerClient::disconnect() {
    if (!running_) {
        return;
    }
    
    running_ = false;
    updateStatus(EdgeServerStatus::Disconnected);
    
    disconnectWebSocket();
    
    if (heartbeatThread_.joinable()) {
        heartbeatThread_.join();
    }
    if (reportThread_.joinable()) {
        reportThread_.join();
    }
    if (reconnectThread_.joinable()) {
        reconnectThread_.join();
    }
}

EdgeServerStatus EdgeServerClient::getStatus() const {
    return status_.load();
}

bool EdgeServerClient::isConnected() const {
    return status_.load() == EdgeServerStatus::Connected;
}

void EdgeServerClient::setStatusCallback(ConnectionStatusCallback callback) {
    std::lock_guard<std::mutex> lock(statusMutex_);
    statusCallback_ = std::move(callback);
}

Result<void, GatewayError> EdgeServerClient::reportDeviceStatus(const DeviceReport& report) {
    nlohmann::json body;
    body["gateway_id"] = gatewayId_;
    body["device_id"] = report.deviceId;
    body["device_type"] = report.deviceType;
    body["properties"] = report.properties;
    body["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
        report.timestamp.time_since_epoch()).count();
    
    if (!isConnected()) {
        if (enableCache_) {
            addToCache(body);
            return Result<void, GatewayError>::ok();
        }
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("EdgeServer", "Not connected"));
    }
    
    auto result = httpPost("/api/v1/device/status", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> EdgeServerClient::reportDeviceStatusBatch(const std::vector<DeviceReport>& reports) {
    nlohmann::json body;
    body["gateway_id"] = gatewayId_;
    
    nlohmann::json devices = nlohmann::json::array();
    for (const auto& report : reports) {
        nlohmann::json device;
        device["device_id"] = report.deviceId;
        device["device_type"] = report.deviceType;
        device["properties"] = report.properties;
        device["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
            report.timestamp.time_since_epoch()).count();
        devices.push_back(device);
    }
    body["devices"] = devices;
    
    if (!isConnected()) {
        if (enableCache_) {
            addToCache(body);
            return Result<void, GatewayError>::ok();
        }
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("EdgeServer", "Not connected"));
    }
    
    auto result = httpPost("/api/v1/device/status/batch", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> EdgeServerClient::reportAlarm(const AlarmReport& alarm) {
    nlohmann::json body;
    body["gateway_id"] = gatewayId_;
    body["alarm_id"] = alarm.alarmId;
    body["device_id"] = alarm.deviceId;
    body["alarm_type"] = alarm.alarmType;
    body["level"] = alarm.level;
    body["message"] = alarm.message;
    body["data"] = alarm.data;
    body["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
        alarm.timestamp.time_since_epoch()).count();
    
    if (!isConnected()) {
        if (enableCache_) {
            addToCache(body);
            return Result<void, GatewayError>::ok();
        }
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("EdgeServer", "Not connected"));
    }
    
    auto result = httpPost("/api/v1/alarm", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> EdgeServerClient::reportEvent(const std::string& eventType, const nlohmann::json& eventData) {
    nlohmann::json body;
    body["gateway_id"] = gatewayId_;
    body["event_type"] = eventType;
    body["event_data"] = eventData;
    body["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    if (!isConnected()) {
        if (enableCache_) {
            addToCache(body);
            return Result<void, GatewayError>::ok();
        }
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("EdgeServer", "Not connected"));
    }
    
    auto result = httpPost("/api/v1/event", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    return Result<void, GatewayError>::ok();
}

void EdgeServerClient::setDeviceCommandCallback(DeviceCommandCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    commandCallback_ = std::move(callback);
}

Result<void, GatewayError> EdgeServerClient::reportCommandResult(const CommandResult& result) {
    nlohmann::json body;
    body["gateway_id"] = gatewayId_;
    body["command_id"] = result.commandId;
    body["success"] = result.success;
    body["message"] = result.message;
    body["data"] = result.data;
    
    auto httpResult = httpPost("/api/v1/command/result", body);
    if (!httpResult.is_ok()) {
        return Result<void, GatewayError>::err(httpResult.error());
    }
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> EdgeServerClient::syncDeviceList(const nlohmann::json& devices) {
    nlohmann::json body;
    body["gateway_id"] = gatewayId_;
    body["devices"] = devices;
    
    auto result = httpPost("/api/v1/device/sync", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    return Result<void, GatewayError>::ok();
}

Result<nlohmann::json, GatewayError> EdgeServerClient::fetchCloudConfig() {
    return httpGet("/api/v1/gateway/" + gatewayId_ + "/config");
}

Result<nlohmann::json, GatewayError> EdgeServerClient::fetchScenes() {
    return httpGet("/api/v1/gateway/" + gatewayId_ + "/scenes");
}

Result<nlohmann::json, GatewayError> EdgeServerClient::httpGet(const std::string& path) {
    // TODO: 实际实现需要使用 libcurl 或其他 HTTP 客户端库
    (void)path;
    
    // 模拟实现
    nlohmann::json response;
    response["status"] = "ok";
    
    return Result<nlohmann::json, GatewayError>::ok(response);
}

Result<nlohmann::json, GatewayError> EdgeServerClient::httpPost(const std::string& path, const nlohmann::json& body) {
    // TODO: 实际实现需要使用 libcurl
    (void)path;
    (void)body;
    
    nlohmann::json response;
    response["status"] = "ok";
    
    return Result<nlohmann::json, GatewayError>::ok(response);
}

Result<void, GatewayError> EdgeServerClient::connectWebSocket() {
    // TODO: 实际实现需要使用 websocketpp 或类似库
    // 连接到 ws://server/api/v1/gateway/{gatewayId}/ws
    
    return Result<void, GatewayError>::ok();
}

void EdgeServerClient::disconnectWebSocket() {
    // TODO: 断开 WebSocket 连接
}

void EdgeServerClient::handleWebSocketMessage(const std::string& message) {
    try {
        auto json = nlohmann::json::parse(message);
        
        std::string msgType = json.value("type", "");
        
        if (msgType == "command") {
            // 处理设备控制命令
            DeviceCommand command;
            command.commandId = json.value("command_id", "");
            command.deviceId = json.value("device_id", "");
            command.action = json.value("action", "");
            command.params = json.value("params", nlohmann::json::object());
            command.timestamp = std::chrono::system_clock::now();
            
            CommandResult result;
            {
                std::lock_guard<std::mutex> lock(callbackMutex_);
                if (commandCallback_) {
                    result = commandCallback_(command);
                } else {
                    result.commandId = command.commandId;
                    result.success = false;
                    result.message = "No command handler";
                }
            }
            
            // 上报执行结果
            reportCommandResult(result);
        } else if (msgType == "ping") {
            // 回复 pong
        }
    } catch (...) {
        // 解析失败
    }
}

void EdgeServerClient::heartbeatThread() {
    while (running_) {
        // 等待心跳间隔
        for (uint32_t i = 0; i < heartbeatIntervalSeconds_ * 10 && running_; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        
        if (!running_) break;
        
        // 发送心跳
        nlohmann::json heartbeat;
        heartbeat["gateway_id"] = gatewayId_;
        heartbeat["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        
        auto result = httpPost("/api/v1/heartbeat", heartbeat);
        if (!result.is_ok()) {
            // 心跳失败，可能需要重连
            if (status_.load() == EdgeServerStatus::Connected) {
                updateStatus(EdgeServerStatus::Reconnecting);
                // 启动重连
            }
        }
    }
}

void EdgeServerClient::reportThread() {
    while (running_) {
        // 等待上报间隔
        for (uint32_t i = 0; i < reportIntervalSeconds_ * 10 && running_; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        
        if (!running_) break;
        
        // 刷新缓存
        if (enableCache_ && isConnected()) {
            flushCache();
        }
    }
}

void EdgeServerClient::reconnectThread() {
    while (running_ && status_.load() == EdgeServerStatus::Reconnecting) {
        std::this_thread::sleep_for(std::chrono::seconds(reconnectIntervalSeconds_));
        
        if (!running_) break;
        
        auto result = connect();
        if (result.is_ok()) {
            break;
        }
    }
}

void EdgeServerClient::flushCache() {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    while (!reportCache_.empty()) {
        auto& data = reportCache_.front();
        
        // 尝试发送
        auto result = httpPost("/api/v1/batch", data);
        if (!result.is_ok()) {
            // 发送失败，停止刷新
            break;
        }
        
        reportCache_.pop();
    }
}

void EdgeServerClient::addToCache(const nlohmann::json& data) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    if (reportCache_.size() >= MAX_CACHE_SIZE) {
        // 缓存已满，丢弃最旧的数据
        reportCache_.pop();
    }
    
    reportCache_.push(data);
}

void EdgeServerClient::updateStatus(EdgeServerStatus status) {
    status_.store(status);
    
    std::lock_guard<std::mutex> lock(statusMutex_);
    if (statusCallback_) {
        statusCallback_(status);
    }
}

} // namespace gateway

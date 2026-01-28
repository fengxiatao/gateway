#include "gateway/north/north_client.hpp"
#include <nlohmann/json.hpp>
#include <sstream>
#include <iomanip>
#include <regex>

namespace gateway {

NorthClient::NorthClient() = default;

NorthClient::~NorthClient() {
    if (connected_) {
        disconnect();
    }
    stopReconnect();
}

Result<void, GatewayError> NorthClient::connect(const NorthClientConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("NorthClient", "Already connected"));
    }
    
    // 验证配置
    if (config.broker.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("MQTT broker address is empty"));
    }
    
    if (config.clientId.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Client ID is empty"));
    }
    
    config_ = config;
    
    if (simulationMode_) {
        // 模拟模式：直接标记为已连接
        connected_ = true;
        reconnectAttempts_ = 0;
        
        // 通知连接成功
        if (connectionCallback_) {
            connectionCallback_(true, "Connected (simulation mode)");
        }
        
        return Result<void, GatewayError>::ok();
    }
    
    // 真实 MQTT 连接（需要 Paho MQTT 库）
    // TODO: 实现真实的 MQTT 连接
    lastError_ = "Real MQTT connection not implemented - Paho MQTT library required";
    return Result<void, GatewayError>::err(
        GatewayError::protocolError("NorthClient", lastError_));
}

Result<void, GatewayError> NorthClient::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!connected_) {
        return Result<void, GatewayError>::ok();
    }
    
    // 停止自动重连
    stopReconnect();
    
    connected_ = false;
    
    // 通知断开连接
    if (connectionCallback_) {
        connectionCallback_(false, "Disconnected");
    }
    
    return Result<void, GatewayError>::ok();
}

bool NorthClient::isConnected() const {
    return connected_;
}

Result<void, GatewayError> NorthClient::uploadData(
    const std::string& deviceId,
    const std::vector<DataPointValue>& dataPoints) {
    
    if (!connected_) {
        // 如果未连接，将消息加入待发送队列
        std::lock_guard<std::mutex> lock(queueMutex_);
        DataUploadMessage msg;
        msg.deviceId = deviceId;
        msg.dataPoints = dataPoints;
        msg.timestamp = std::chrono::system_clock::now();
        pendingMessages_.push(msg);
        
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("NorthClient", "Not connected, message queued"));
    }
    
    // 序列化数据
    std::string payload = serializeDataPoints(deviceId, dataPoints);
    
    // 发布到数据上报主题
    std::string topic = formatTopic(config_.dataUploadTopic);
    
    auto result = publishMessage(topic, payload, 1);
    
    if (result.is_ok()) {
        // 记录最后上报的数据（用于测试）
        std::lock_guard<std::mutex> lock(mutex_);
        DataUploadMessage msg;
        msg.deviceId = deviceId;
        msg.dataPoints = dataPoints;
        msg.timestamp = std::chrono::system_clock::now();
        lastUploaded_ = msg;
    }
    
    return result;
}

Result<void, GatewayError> NorthClient::uploadDeviceStatus(
    const std::string& deviceId,
    bool online,
    const std::string& message) {
    
    if (!connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("NorthClient", "Not connected"));
    }
    
    nlohmann::json payload;
    payload["device_id"] = deviceId;
    payload["online"] = online;
    payload["message"] = message;
    payload["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    std::string topic = formatTopic(config_.statusTopic) + "/device/" + deviceId;
    
    return publishMessage(topic, payload.dump(), 1);
}


Result<void, GatewayError> NorthClient::uploadGatewayStatus(
    const std::string& status,
    const nlohmann::json& metrics) {
    
    if (!connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("NorthClient", "Not connected"));
    }
    
    nlohmann::json payload;
    payload["status"] = status;
    payload["client_id"] = config_.clientId;
    payload["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    if (!metrics.empty()) {
        payload["metrics"] = metrics;
    }
    
    std::string topic = formatTopic(config_.statusTopic);
    
    return publishMessage(topic, payload.dump(), 1);
}

void NorthClient::setControlCommandCallback(ControlCommandCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    controlCallback_ = std::move(callback);
}

void NorthClient::setTemplateDownloadCallback(TemplateDownloadCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    templateCallback_ = std::move(callback);
}

void NorthClient::setConnectionStateCallback(ConnectionStateCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    connectionCallback_ = std::move(callback);
}

size_t NorthClient::pendingMessageCount() const {
    std::lock_guard<std::mutex> lock(queueMutex_);
    return pendingMessages_.size();
}

void NorthClient::simulateControlCommand(const ControlCommand& cmd) {
    if (!simulationMode_ || !connected_) {
        return;
    }
    
    if (controlCallback_) {
        controlCallback_(cmd);
    }
}

void NorthClient::simulateTemplateDownload(const TemplateDownload& tmpl) {
    if (!simulationMode_ || !connected_) {
        return;
    }
    
    if (templateCallback_) {
        templateCallback_(tmpl);
    }
}

std::optional<DataUploadMessage> NorthClient::lastUploadedData() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastUploaded_;
}

void NorthClient::reconnectLoop() {
    while (!stopReconnect_) {
        std::unique_lock<std::mutex> lock(reconnectMutex_);
        reconnectCv_.wait_for(lock, std::chrono::milliseconds(config_.reconnectDelayMs),
                              [this] { return stopReconnect_.load(); });
        
        if (stopReconnect_) {
            break;
        }
        
        if (!connected_) {
            reconnectAttempts_++;
            
            // 检查是否超过最大重试次数
            if (config_.maxReconnectAttempts > 0 && 
                reconnectAttempts_ > config_.maxReconnectAttempts) {
                reconnecting_ = false;
                if (connectionCallback_) {
                    connectionCallback_(false, "Max reconnect attempts reached");
                }
                break;
            }
            
            // 尝试重新连接
            auto result = connect(config_);
            if (result.is_ok()) {
                reconnecting_ = false;
                break;
            }
        }
    }
    reconnecting_ = false;
}

void NorthClient::startReconnect() {
    if (reconnecting_) {
        return;
    }
    
    stopReconnect_ = false;
    reconnecting_ = true;
    
    if (reconnectThread_.joinable()) {
        reconnectThread_.join();
    }
    
    reconnectThread_ = std::thread(&NorthClient::reconnectLoop, this);
}

void NorthClient::stopReconnect() {
    stopReconnect_ = true;
    reconnectCv_.notify_all();
    
    if (reconnectThread_.joinable()) {
        reconnectThread_.join();
    }
    
    reconnecting_ = false;
}

std::string NorthClient::formatTopic(const std::string& topicTemplate) const {
    std::string result = topicTemplate;
    
    // 替换 {clientId} 占位符
    std::regex clientIdRegex("\\{clientId\\}");
    result = std::regex_replace(result, clientIdRegex, config_.clientId);
    
    return result;
}

Result<void, GatewayError> NorthClient::publishMessage(
    const std::string& topic,
    const std::string& payload,
    int qos) {
    
    if (!connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("NorthClient", "Not connected"));
    }
    
    if (topic.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Topic cannot be empty"));
    }
    
    if (simulationMode_) {
        // 模拟模式：直接返回成功
        return Result<void, GatewayError>::ok();
    }
    
    // 真实 MQTT 发布
    // TODO: 实现真实的 MQTT 发布
    lastError_ = "Real MQTT publish not implemented";
    return Result<void, GatewayError>::err(
        GatewayError::protocolError("NorthClient", lastError_));
}

void NorthClient::handleControlMessage(const std::string& payload) {
    try {
        auto json = nlohmann::json::parse(payload);
        
        ControlCommand cmd;
        cmd.commandId = json.value("command_id", "");
        cmd.deviceId = json.value("device_id", "");
        cmd.pointId = json.value("point_id", "");
        cmd.timestamp = std::chrono::system_clock::now();
        
        // 解析控制值
        if (json.contains("value")) {
            auto& valueJson = json["value"];
            if (valueJson.is_boolean()) {
                cmd.value = valueJson.get<bool>();
            } else if (valueJson.is_number_integer()) {
                cmd.value = valueJson.get<int64_t>();
            } else if (valueJson.is_number_float()) {
                cmd.value = valueJson.get<double>();
            } else if (valueJson.is_string()) {
                cmd.value = valueJson.get<std::string>();
            }
        }
        
        if (controlCallback_) {
            controlCallback_(cmd);
        }
    } catch (const nlohmann::json::exception& e) {
        // 解析失败，忽略
    }
}

void NorthClient::handleTemplateMessage(const std::string& payload) {
    try {
        auto json = nlohmann::json::parse(payload);
        
        TemplateDownload tmpl;
        tmpl.templateId = json.value("template_id", "");
        tmpl.action = json.value("action", "add");
        tmpl.timestamp = std::chrono::system_clock::now();
        
        // 模板内容可能是嵌套的 JSON 对象或字符串
        if (json.contains("template")) {
            if (json["template"].is_string()) {
                tmpl.templateJson = json["template"].get<std::string>();
            } else {
                tmpl.templateJson = json["template"].dump();
            }
        }
        
        if (templateCallback_) {
            templateCallback_(tmpl);
        }
    } catch (const nlohmann::json::exception& e) {
        // 解析失败，忽略
    }
}

std::string NorthClient::serializeDataPoints(
    const std::string& deviceId,
    const std::vector<DataPointValue>& dataPoints) {
    
    nlohmann::json json;
    json["device_id"] = deviceId;
    json["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    nlohmann::json pointsArray = nlohmann::json::array();
    
    for (const auto& dp : dataPoints) {
        nlohmann::json pointJson;
        pointJson["point_id"] = dp.pointId;
        pointJson["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
            dp.timestamp.time_since_epoch()).count();
        pointJson["quality"] = static_cast<int>(dp.quality);
        
        // 序列化值
        std::visit([&pointJson](auto&& v) {
            pointJson["value"] = v;
        }, dp.value);
        
        pointsArray.push_back(pointJson);
    }
    
    json["data_points"] = pointsArray;
    
    return json.dump();
}

} // namespace gateway

#include "gateway/protocol/mqtt_driver.hpp"
#include <nlohmann/json.hpp>
#include <sstream>
#include <iomanip>

namespace gateway {

MqttDriver::MqttDriver() = default;

MqttDriver::~MqttDriver() {
    if (connected_) {
        disconnect();
    }
    stopReconnect();
}

Result<void, GatewayError> MqttDriver::connect(const ConnectionConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("Mqtt", "Already connected"));
    }

    if (!std::holds_alternative<MqttConfig>(config.protocol)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid protocol config for MQTT"));
    }

    config_ = std::get<MqttConfig>(config.protocol);
    connConfig_ = config;

    // 验证配置
    if (config_.broker.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("MQTT broker address is empty"));
    }

    if (config_.clientId.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("MQTT client ID is empty"));
    }

    if (simulationMode_) {
        // 模拟模式：直接标记为已连接
        connected_ = true;
        
        // 自动订阅配置中的主题
        for (const auto& topic : config_.topics) {
            if (topic.subscribe) {
                subscriptions_[topic.topic] = topic.qos;
            }
        }
        
        // 通知连接成功
        if (connectionCallback_) {
            connectionCallback_(true, "Connected (simulation mode)");
        }
        
        return Result<void, GatewayError>::ok();
    }

    // 真实 MQTT 连接（需要 Paho MQTT 库）
    lastError_ = "Real MQTT connection not implemented - Paho MQTT library required";
    return Result<void, GatewayError>::err(
        GatewayError::protocolError("Mqtt", lastError_));
}

Result<void, GatewayError> MqttDriver::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<void, GatewayError>::ok();
    }

    // 停止自动重连
    stopReconnect();

    connected_ = false;
    
    // 清理订阅
    subscriptions_.clear();
    
    // 通知断开连接
    if (connectionCallback_) {
        connectionCallback_(false, "Disconnected");
    }

    return Result<void, GatewayError>::ok();
}

Result<std::vector<DataPointValue>, GatewayError> MqttDriver::readPoints(
    const std::vector<DataPointDef>& points) {
    
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<std::vector<DataPointValue>, GatewayError>::err(
            GatewayError::protocolError("Mqtt", "Not connected"));
    }

    std::vector<DataPointValue> results;
    results.reserve(points.size());

    std::lock_guard<std::mutex> cacheLock(cacheMutex_);
    
    for (const auto& point : points) {
        // 从缓存中获取数据点值
        auto it = dataPointCache_.find(point.id);
        if (it != dataPointCache_.end()) {
            results.push_back(it->second);
        } else {
            // 没有缓存的值，返回默认值
            DataPointValue dpv;
            dpv.pointId = point.id;
            dpv.value = int64_t(0);
            dpv.timestamp = std::chrono::system_clock::now();
            dpv.quality = Quality::Uncertain;
            results.push_back(dpv);
        }
    }

    return Result<std::vector<DataPointValue>, GatewayError>::ok(std::move(results));
}

Result<void, GatewayError> MqttDriver::writePoint(const DataPointDef& point, const Value& value) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("Mqtt", "Not connected"));
    }

    if (point.access == AccessMode::Read) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("Mqtt", "Data point is read-only"));
    }

    // 获取发布主题
    std::string topic = getTopicForDataPoint(point);
    if (topic.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("No topic configured for data point"));
    }

    // 编码数据点值为消息负载
    auto payloadResult = encodeDataPointToPayload(point, value);
    if (!payloadResult.is_ok()) {
        return Result<void, GatewayError>::err(payloadResult.error());
    }

    // 发布消息
    return publish(topic, payloadResult.value(), 1, false);
}

bool MqttDriver::isConnected() const {
    return connected_;
}

std::string MqttDriver::lastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

Result<void, GatewayError> MqttDriver::publish(const std::string& topic, 
                                                const std::string& payload,
                                                int qos, bool retained) {
    if (!connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("Mqtt", "Not connected"));
    }

    if (topic.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Topic cannot be empty"));
    }

    if (qos < 0 || qos > 2) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("QoS must be 0, 1, or 2"));
    }

    if (simulationMode_) {
        // 模拟模式：记录发布的消息
        MqttMessage msg;
        msg.topic = topic;
        msg.payload = payload;
        msg.qos = qos;
        msg.retained = retained;
        msg.timestamp = std::chrono::system_clock::now();
        
        lastPublished_ = msg;
        return Result<void, GatewayError>::ok();
    }

    // 真实 MQTT 发布
    lastError_ = "Real MQTT publish not implemented";
    return Result<void, GatewayError>::err(
        GatewayError::protocolError("Mqtt", lastError_));
}

Result<void, GatewayError> MqttDriver::subscribe(const std::string& topic, int qos) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("Mqtt", "Not connected"));
    }

    if (topic.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Topic cannot be empty"));
    }

    if (qos < 0 || qos > 2) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("QoS must be 0, 1, or 2"));
    }

    if (simulationMode_) {
        subscriptions_[topic] = qos;
        return Result<void, GatewayError>::ok();
    }

    lastError_ = "Real MQTT subscribe not implemented";
    return Result<void, GatewayError>::err(
        GatewayError::protocolError("Mqtt", lastError_));
}

Result<void, GatewayError> MqttDriver::unsubscribe(const std::string& topic) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("Mqtt", "Not connected"));
    }

    if (topic.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Topic cannot be empty"));
    }

    if (simulationMode_) {
        subscriptions_.erase(topic);
        return Result<void, GatewayError>::ok();
    }

    lastError_ = "Real MQTT unsubscribe not implemented";
    return Result<void, GatewayError>::err(
        GatewayError::protocolError("Mqtt", lastError_));
}

void MqttDriver::setMessageCallback(MqttMessageCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    messageCallback_ = std::move(callback);
}

void MqttDriver::setConnectionCallback(MqttConnectionCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    connectionCallback_ = std::move(callback);
}

std::vector<std::string> MqttDriver::subscribedTopics() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> topics;
    topics.reserve(subscriptions_.size());
    for (const auto& [topic, qos] : subscriptions_) {
        topics.push_back(topic);
    }
    return topics;
}

size_t MqttDriver::pendingMessageCount() const {
    std::lock_guard<std::mutex> lock(queueMutex_);
    return messageQueue_.size();
}

std::optional<MqttMessage> MqttDriver::popMessage() {
    std::lock_guard<std::mutex> lock(queueMutex_);
    if (messageQueue_.empty()) {
        return std::nullopt;
    }
    MqttMessage msg = std::move(messageQueue_.front());
    messageQueue_.pop();
    return msg;
}

void MqttDriver::clearMessages() {
    std::lock_guard<std::mutex> lock(queueMutex_);
    std::queue<MqttMessage> empty;
    std::swap(messageQueue_, empty);
}

void MqttDriver::simulateMessage(const MqttMessage& message) {
    if (!simulationMode_ || !connected_) {
        return;
    }
    handleMessage(message);
}

std::optional<MqttMessage> MqttDriver::lastPublishedMessage() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastPublished_;
}

void MqttDriver::handleMessage(const MqttMessage& message) {
    // 添加到消息队列
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        if (messageQueue_.size() >= MAX_QUEUE_SIZE) {
            messageQueue_.pop();  // 丢弃最旧的消息
        }
        messageQueue_.push(message);
    }

    // 尝试解析消息并更新数据点缓存
    // 查找匹配的数据点定义
    for (const auto& topicConfig : config_.topics) {
        if (topicMatches(topicConfig.topic, message.topic)) {
            // 尝试解析 JSON 负载
            try {
                auto json = nlohmann::json::parse(message.payload);
                
                // 更新数据点缓存
                std::lock_guard<std::mutex> cacheLock(cacheMutex_);
                
                if (json.is_object()) {
                    for (auto& [key, value] : json.items()) {
                        DataPointValue dpv;
                        dpv.pointId = key;
                        dpv.timestamp = message.timestamp;
                        dpv.quality = Quality::Good;
                        
                        if (value.is_boolean()) {
                            dpv.value = value.get<bool>();
                        } else if (value.is_number_integer()) {
                            dpv.value = value.get<int64_t>();
                        } else if (value.is_number_float()) {
                            dpv.value = value.get<double>();
                        } else if (value.is_string()) {
                            dpv.value = value.get<std::string>();
                        }
                        
                        dataPointCache_[key] = dpv;
                    }
                }
            } catch (const nlohmann::json::exception&) {
                // 非 JSON 格式，忽略
            }
        }
    }

    // 调用消息回调
    if (messageCallback_) {
        messageCallback_(message);
    }
}

Result<DataPointValue, GatewayError> MqttDriver::parseMessageToDataPoint(
    const MqttMessage& message, const DataPointDef& point) {
    
    DataPointValue dpv;
    dpv.pointId = point.id;
    dpv.timestamp = message.timestamp;
    dpv.quality = Quality::Good;

    try {
        auto json = nlohmann::json::parse(message.payload);
        
        // 获取数据点对应的 JSON 路径
        std::string jsonPath = point.id;
        if (point.address.contains("json_path")) {
            jsonPath = point.address["json_path"].get<std::string>();
        }

        // 从 JSON 中提取值
        nlohmann::json value;
        if (json.is_object() && json.contains(jsonPath)) {
            value = json[jsonPath];
        } else {
            value = json;
        }

        // 根据数据类型转换值
        switch (point.dataType) {
            case DataType::Bool:
                if (value.is_boolean()) {
                    dpv.value = value.get<bool>();
                } else if (value.is_number()) {
                    dpv.value = value.get<int>() != 0;
                } else {
                    dpv.value = false;
                }
                break;
            case DataType::Int8:
            case DataType::Int16:
            case DataType::Int32:
            case DataType::Int64:
            case DataType::UInt8:
            case DataType::UInt16:
            case DataType::UInt32:
            case DataType::UInt64:
                if (value.is_number_integer()) {
                    dpv.value = value.get<int64_t>();
                } else if (value.is_number_float()) {
                    dpv.value = static_cast<int64_t>(value.get<double>());
                } else {
                    dpv.value = int64_t(0);
                }
                break;
            case DataType::Float32:
            case DataType::Float64:
                if (value.is_number()) {
                    dpv.value = value.get<double>();
                } else {
                    dpv.value = 0.0;
                }
                break;
            case DataType::String:
                if (value.is_string()) {
                    dpv.value = value.get<std::string>();
                } else {
                    dpv.value = value.dump();
                }
                break;
        }

        // 应用线性变换
        if (point.transform.has_value()) {
            const auto& tf = point.transform.value();
            if (std::holds_alternative<int64_t>(dpv.value)) {
                double transformed = tf.scale * std::get<int64_t>(dpv.value) + tf.offset;
                dpv.value = transformed;
            } else if (std::holds_alternative<double>(dpv.value)) {
                double transformed = tf.scale * std::get<double>(dpv.value) + tf.offset;
                dpv.value = transformed;
            }
        }

    } catch (const nlohmann::json::exception& e) {
        dpv.quality = Quality::Bad;
        dpv.value = int64_t(0);
    }

    return Result<DataPointValue, GatewayError>::ok(std::move(dpv));
}

Result<std::string, GatewayError> MqttDriver::encodeDataPointToPayload(
    const DataPointDef& point, const Value& value) {
    
    nlohmann::json json;
    
    // 获取要使用的 JSON 键
    std::string jsonKey = point.id;
    if (point.address.contains("json_path")) {
        jsonKey = point.address["json_path"].get<std::string>();
    }

    // 应用逆变换
    Value transformedValue = value;
    if (point.transform.has_value()) {
        const auto& tf = point.transform.value();
        if (tf.scale != 0.0) {
            if (std::holds_alternative<int64_t>(value)) {
                double v = (static_cast<double>(std::get<int64_t>(value)) - tf.offset) / tf.scale;
                transformedValue = static_cast<int64_t>(v);
            } else if (std::holds_alternative<double>(value)) {
                double v = (std::get<double>(value) - tf.offset) / tf.scale;
                transformedValue = v;
            }
        }
    }

    // 转换为 JSON
    std::visit([&json, &jsonKey](auto&& v) {
        json[jsonKey] = v;
    }, transformedValue);

    return Result<std::string, GatewayError>::ok(json.dump());
}

std::string MqttDriver::getTopicForDataPoint(const DataPointDef& point) const {
    // 首先检查数据点地址中是否指定了主题
    if (point.address.contains("topic")) {
        return point.address["topic"].get<std::string>();
    }

    // 查找配置中的写入主题
    for (const auto& topic : config_.topics) {
        if (!topic.subscribe) {
            return topic.topic;
        }
    }

    // 如果没有找到写入主题，使用第一个主题
    if (!config_.topics.empty()) {
        return config_.topics[0].topic;
    }

    return "";
}

void MqttDriver::reconnectLoop() {
    while (!stopReconnect_) {
        std::unique_lock<std::mutex> lock(reconnectMutex_);
        reconnectCv_.wait_for(lock, std::chrono::milliseconds(reconnectDelayMs_),
                              [this] { return stopReconnect_.load(); });
        
        if (stopReconnect_) {
            break;
        }

        if (!connected_) {
            // 尝试重新连接
            auto result = connect(connConfig_);
            if (result.is_ok()) {
                reconnecting_ = false;
                break;
            }
        }
    }
    reconnecting_ = false;
}

void MqttDriver::startReconnect() {
    if (reconnecting_) {
        return;
    }
    
    stopReconnect_ = false;
    reconnecting_ = true;
    
    if (reconnectThread_.joinable()) {
        reconnectThread_.join();
    }
    
    reconnectThread_ = std::thread(&MqttDriver::reconnectLoop, this);
}

void MqttDriver::stopReconnect() {
    stopReconnect_ = true;
    reconnectCv_.notify_all();
    
    if (reconnectThread_.joinable()) {
        reconnectThread_.join();
    }
    
    reconnecting_ = false;
}

// 辅助函数：检查主题是否匹配（支持通配符）
bool topicMatches(const std::string& pattern, const std::string& topic) {
    // 简单实现：精确匹配或 # 通配符
    if (pattern == topic) {
        return true;
    }
    
    // 处理 # 通配符（匹配多级）
    if (pattern.size() > 0 && pattern.back() == '#') {
        std::string prefix = pattern.substr(0, pattern.size() - 1);
        return topic.compare(0, prefix.size(), prefix) == 0;
    }
    
    // 处理 + 通配符（匹配单级）
    size_t patternPos = 0;
    size_t topicPos = 0;
    
    while (patternPos < pattern.size() && topicPos < topic.size()) {
        if (pattern[patternPos] == '+') {
            // 跳过主题中的一级
            while (topicPos < topic.size() && topic[topicPos] != '/') {
                topicPos++;
            }
            patternPos++;
        } else if (pattern[patternPos] == topic[topicPos]) {
            patternPos++;
            topicPos++;
        } else {
            return false;
        }
    }
    
    return patternPos == pattern.size() && topicPos == topic.size();
}

void registerMqttDriver() {
    ProtocolDriverFactory::instance().registerDriver(
        ProtocolType::Mqtt,
        []() { return std::make_unique<MqttDriver>(); }
    );
}

} // namespace gateway

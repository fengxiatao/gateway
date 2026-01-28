#pragma once

#include "gateway/protocol/protocol_driver.hpp"
#include <mutex>
#include <map>
#include <queue>
#include <functional>
#include <atomic>
#include <thread>
#include <condition_variable>

namespace gateway {

/**
 * @brief MQTT 消息结构
 */
struct MqttMessage {
    std::string topic;
    std::string payload;
    int qos = 0;
    bool retained = false;
    std::chrono::system_clock::time_point timestamp;
    
    bool operator==(const MqttMessage& other) const {
        return topic == other.topic &&
               payload == other.payload &&
               qos == other.qos &&
               retained == other.retained;
    }
};

/**
 * @brief MQTT 消息回调类型
 */
using MqttMessageCallback = std::function<void(const MqttMessage&)>;

/**
 * @brief MQTT 连接状态回调类型
 */
using MqttConnectionCallback = std::function<void(bool connected, const std::string& reason)>;

/**
 * @brief MQTT 客户端驱动
 * 实现 MQTT 协议通信，支持主题订阅和消息发布
 * 
 * 需求: 2.3 - WHEN 设备模板指定 MQTT 协议 THEN Gateway SHALL 作为 MQTT 客户端订阅和发布设备数据
 */
class MqttDriver : public IProtocolDriver {
public:
    MqttDriver();
    ~MqttDriver() override;

    // IProtocolDriver 接口实现
    ProtocolType protocolType() const override { return ProtocolType::Mqtt; }
    Result<void, GatewayError> connect(const ConnectionConfig& config) override;
    Result<void, GatewayError> disconnect() override;
    Result<std::vector<DataPointValue>, GatewayError> readPoints(const std::vector<DataPointDef>& points) override;
    Result<void, GatewayError> writePoint(const DataPointDef& point, const Value& value) override;
    bool isConnected() const override;
    std::string lastError() const override;

    /// 获取当前配置
    const MqttConfig& config() const { return config_; }

    // MQTT 特有功能
    
    /// 发布消息到指定主题
    Result<void, GatewayError> publish(const std::string& topic, const std::string& payload, 
                                        int qos = 0, bool retained = false);
    
    /// 订阅主题
    Result<void, GatewayError> subscribe(const std::string& topic, int qos = 0);
    
    /// 取消订阅主题
    Result<void, GatewayError> unsubscribe(const std::string& topic);
    
    /// 设置消息接收回调
    void setMessageCallback(MqttMessageCallback callback);
    
    /// 设置连接状态回调
    void setConnectionCallback(MqttConnectionCallback callback);
    
    /// 获取已订阅的主题列表
    std::vector<std::string> subscribedTopics() const;
    
    /// 获取接收到的消息队列中的消息数量
    size_t pendingMessageCount() const;
    
    /// 获取下一条接收到的消息（如果有）
    std::optional<MqttMessage> popMessage();
    
    /// 清空消息队列
    void clearMessages();

    // 测试辅助功能
    
    /// 启用/禁用模拟模式
    void setSimulationMode(bool enabled) { simulationMode_ = enabled; }
    
    /// 模拟接收消息（仅在模拟模式下有效）
    void simulateMessage(const MqttMessage& message);
    
    /// 获取最后发布的消息（用于测试）
    std::optional<MqttMessage> lastPublishedMessage() const;

private:
    // 内部方法
    
    /// 处理接收到的消息
    void handleMessage(const MqttMessage& message);
    
    /// 解析消息为数据点值
    Result<DataPointValue, GatewayError> parseMessageToDataPoint(
        const MqttMessage& message, const DataPointDef& point);
    
    /// 将数据点值编码为消息负载
    Result<std::string, GatewayError> encodeDataPointToPayload(
        const DataPointDef& point, const Value& value);
    
    /// 获取数据点对应的主题
    std::string getTopicForDataPoint(const DataPointDef& point) const;
    
    /// 自动重连线程函数
    void reconnectLoop();
    
    /// 启动自动重连
    void startReconnect();
    
    /// 停止自动重连
    void stopReconnect();

    // 配置
    MqttConfig config_;
    ConnectionConfig connConfig_;
    
    // 连接状态
    std::atomic<bool> connected_{false};
    std::string lastError_;
    mutable std::mutex mutex_;
    
    // 订阅管理
    std::map<std::string, int> subscriptions_;  // topic -> qos
    
    // 消息队列
    std::queue<MqttMessage> messageQueue_;
    static constexpr size_t MAX_QUEUE_SIZE = 1000;
    mutable std::mutex queueMutex_;
    
    // 回调
    MqttMessageCallback messageCallback_;
    MqttConnectionCallback connectionCallback_;
    
    // 数据点缓存（存储最新接收到的数据点值）
    std::map<std::string, DataPointValue> dataPointCache_;
    mutable std::mutex cacheMutex_;
    
    // 自动重连
    std::atomic<bool> reconnecting_{false};
    std::atomic<bool> stopReconnect_{false};
    std::thread reconnectThread_;
    std::condition_variable reconnectCv_;
    std::mutex reconnectMutex_;
    uint32_t reconnectDelayMs_ = 5000;
    uint32_t maxReconnectAttempts_ = 10;
    
    // 模拟模式
    bool simulationMode_ = true;
    std::optional<MqttMessage> lastPublished_;
};

/// 注册 MQTT 驱动到工厂
void registerMqttDriver();

/// 检查主题是否匹配（支持 MQTT 通配符 + 和 #）
bool topicMatches(const std::string& pattern, const std::string& topic);

} // namespace gateway

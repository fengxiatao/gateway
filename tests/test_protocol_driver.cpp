/**
 * @file test_protocol_driver.cpp
 * @brief 协议驱动单元测试
 * 
 * 测试协议驱动接口、工厂和 Modbus RTU/TCP/MQTT 驱动实现
 */

#include "gateway/test/test_framework.hpp"
#include "gateway/protocol/protocol_driver.hpp"
#include "gateway/protocol/modbus_rtu_driver.hpp"
#include "gateway/protocol/modbus_tcp_driver.hpp"
#include "gateway/protocol/mqtt_driver.hpp"
#include "gateway/model/data_point.hpp"
#include <iostream>

using namespace gateway;
using namespace gateway::test;

// ============================================================================
// 协议驱动工厂测试
// ============================================================================

TEST(ProtocolDriverFactory, RegisterAndCreate) {
    auto& factory = ProtocolDriverFactory::instance();
    
    // 注册驱动
    registerModbusRtuDriver();
    registerModbusTcpDriver();
    registerMqttDriver();
    
    // 验证驱动已注册
    EXPECT_TRUE(factory.hasDriver(ProtocolType::ModbusRtu));
    EXPECT_TRUE(factory.hasDriver(ProtocolType::ModbusTcp));
    EXPECT_TRUE(factory.hasDriver(ProtocolType::Mqtt));
    
    // 创建驱动
    auto rtuDriver = factory.createDriver(ProtocolType::ModbusRtu);
    EXPECT_TRUE(rtuDriver != nullptr);
    EXPECT_TRUE(rtuDriver->protocolType() == ProtocolType::ModbusRtu);
    
    auto tcpDriver = factory.createDriver(ProtocolType::ModbusTcp);
    EXPECT_TRUE(tcpDriver != nullptr);
    EXPECT_TRUE(tcpDriver->protocolType() == ProtocolType::ModbusTcp);
    
    auto mqttDriver = factory.createDriver(ProtocolType::Mqtt);
    EXPECT_TRUE(mqttDriver != nullptr);
    EXPECT_TRUE(mqttDriver->protocolType() == ProtocolType::Mqtt);
}

TEST(ProtocolDriverFactory, CreateUnregisteredDriver) {
    auto& factory = ProtocolDriverFactory::instance();
    
    // 尝试创建未注册的驱动
    auto driver = factory.createDriver(ProtocolType::OpcUa);
    EXPECT_TRUE(driver == nullptr);
}

TEST(ProtocolDriverFactory, ListRegisteredTypes) {
    auto& factory = ProtocolDriverFactory::instance();
    
    // 确保驱动已注册
    registerModbusRtuDriver();
    registerModbusTcpDriver();
    registerMqttDriver();
    
    auto types = factory.registeredTypes();
    EXPECT_TRUE(types.size() >= 3);
    
    bool hasRtu = false, hasTcp = false, hasMqtt = false;
    for (auto type : types) {
        if (type == ProtocolType::ModbusRtu) hasRtu = true;
        if (type == ProtocolType::ModbusTcp) hasTcp = true;
        if (type == ProtocolType::Mqtt) hasMqtt = true;
    }
    EXPECT_TRUE(hasRtu);
    EXPECT_TRUE(hasTcp);
    EXPECT_TRUE(hasMqtt);
}

// ============================================================================
// Modbus RTU 驱动测试
// ============================================================================

TEST(ModbusRtuDriver, ConnectAndDisconnect) {
    ModbusRtuDriver driver;
    
    // 初始状态未连接
    EXPECT_FALSE(driver.isConnected());
    
    // 创建连接配置
    ModbusRtuConfig rtuConfig;
    rtuConfig.port = "/dev/ttyS0";
    rtuConfig.baudRate = 9600;
    rtuConfig.slaveId = 1;
    
    ConnectionConfig config;
    config.protocol = rtuConfig;
    config.timeoutMs = 3000;
    
    // 连接
    auto connectResult = driver.connect(config);
    EXPECT_TRUE(connectResult.is_ok());
    EXPECT_TRUE(driver.isConnected());
    
    // 重复连接应失败
    auto reconnectResult = driver.connect(config);
    EXPECT_FALSE(reconnectResult.is_ok());
    
    // 断开连接
    auto disconnectResult = driver.disconnect();
    EXPECT_TRUE(disconnectResult.is_ok());
    EXPECT_FALSE(driver.isConnected());
}

TEST(ModbusRtuDriver, InvalidConfig) {
    ModbusRtuDriver driver;
    
    // 使用错误的配置类型
    ModbusTcpConfig tcpConfig;
    tcpConfig.host = "192.168.1.1";
    tcpConfig.port = 502;
    
    ConnectionConfig config;
    config.protocol = tcpConfig;
    
    auto result = driver.connect(config);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
}

TEST(ModbusRtuDriver, ReadHoldingRegisters) {
    ModbusRtuDriver driver;
    
    // 连接
    ModbusRtuConfig rtuConfig;
    rtuConfig.port = "/dev/ttyS0";
    rtuConfig.slaveId = 1;
    
    ConnectionConfig config;
    config.protocol = rtuConfig;
    driver.connect(config);
    
    // 创建数据点定义
    DataPointDef point;
    point.id = "temperature";
    point.name = "温度";
    point.dataType = DataType::Int16;
    point.access = AccessMode::Read;
    point.address = {{"function_code", 3}, {"register", 0}, {"count", 1}};
    point.byteOrder = ByteOrder::BigEndian;
    
    // 读取数据点
    auto result = driver.readPoints({point});
    EXPECT_TRUE(result.is_ok());
    EXPECT_EQ(result.value().size(), 1u);
    EXPECT_EQ(result.value()[0].pointId, "temperature");
    EXPECT_EQ(result.value()[0].quality, Quality::Good);
}

TEST(ModbusRtuDriver, ReadWithTransform) {
    ModbusRtuDriver driver;
    
    ModbusRtuConfig rtuConfig;
    rtuConfig.port = "/dev/ttyS0";
    rtuConfig.slaveId = 1;
    
    ConnectionConfig config;
    config.protocol = rtuConfig;
    driver.connect(config);
    
    // 创建带线性变换的数据点
    DataPointDef point;
    point.id = "temperature";
    point.name = "温度";
    point.dataType = DataType::Int16;
    point.access = AccessMode::Read;
    point.address = {{"function_code", 3}, {"register", 0}, {"count", 1}};
    point.byteOrder = ByteOrder::BigEndian;
    point.transform = TransformConfig{0.1, 0.0};  // scale=0.1, offset=0
    
    auto result = driver.readPoints({point});
    EXPECT_TRUE(result.is_ok());
    EXPECT_EQ(result.value().size(), 1u);
    
    // 值应该是 double 类型（因为应用了变换）
    EXPECT_TRUE(std::holds_alternative<double>(result.value()[0].value));
}

TEST(ModbusRtuDriver, ReadWithBitField) {
    ModbusRtuDriver driver;
    
    ModbusRtuConfig rtuConfig;
    rtuConfig.port = "/dev/ttyS0";
    rtuConfig.slaveId = 1;
    
    ConnectionConfig config;
    config.protocol = rtuConfig;
    driver.connect(config);
    
    // 创建带位域提取的数据点
    DataPointDef point;
    point.id = "status_bit";
    point.name = "状态位";
    point.dataType = DataType::Bool;
    point.access = AccessMode::Read;
    point.address = {{"function_code", 3}, {"register", 0}, {"count", 1}};
    point.bitField = BitFieldConfig{0, 1};  // 提取第0位
    
    auto result = driver.readPoints({point});
    EXPECT_TRUE(result.is_ok());
    EXPECT_EQ(result.value().size(), 1u);
    EXPECT_TRUE(std::holds_alternative<bool>(result.value()[0].value));
}

TEST(ModbusRtuDriver, WriteHoldingRegister) {
    ModbusRtuDriver driver;
    
    ModbusRtuConfig rtuConfig;
    rtuConfig.port = "/dev/ttyS0";
    rtuConfig.slaveId = 1;
    
    ConnectionConfig config;
    config.protocol = rtuConfig;
    driver.connect(config);
    
    // 创建可写数据点
    DataPointDef point;
    point.id = "setpoint";
    point.name = "设定值";
    point.dataType = DataType::Int16;
    point.access = AccessMode::ReadWrite;
    point.address = {{"function_code", 6}, {"register", 10}};
    point.byteOrder = ByteOrder::BigEndian;
    
    // 写入值
    Value writeValue = int64_t(100);
    auto writeResult = driver.writePoint(point, writeValue);
    EXPECT_TRUE(writeResult.is_ok());
    
    // 读取验证
    point.address["function_code"] = 3;
    auto readResult = driver.readPoints({point});
    EXPECT_TRUE(readResult.is_ok());
    EXPECT_EQ(std::get<int64_t>(readResult.value()[0].value), 100);
}

TEST(ModbusRtuDriver, WriteReadOnlyPoint) {
    ModbusRtuDriver driver;
    
    ModbusRtuConfig rtuConfig;
    rtuConfig.port = "/dev/ttyS0";
    rtuConfig.slaveId = 1;
    
    ConnectionConfig config;
    config.protocol = rtuConfig;
    driver.connect(config);
    
    // 创建只读数据点
    DataPointDef point;
    point.id = "readonly";
    point.name = "只读点";
    point.dataType = DataType::Int16;
    point.access = AccessMode::Read;
    point.address = {{"register", 0}};
    
    // 尝试写入应失败
    Value writeValue = int64_t(100);
    auto result = driver.writePoint(point, writeValue);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ProtocolError);
}

TEST(ModbusRtuDriver, ReadNotConnected) {
    ModbusRtuDriver driver;
    
    DataPointDef point;
    point.id = "test";
    point.address = {{"function_code", 3}, {"register", 0}, {"count", 1}};
    
    // 未连接时读取应失败
    auto result = driver.readPoints({point});
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ProtocolError);
}


// ============================================================================
// Modbus TCP 驱动测试
// ============================================================================

TEST(ModbusTcpDriver, ConnectAndDisconnect) {
    ModbusTcpDriver driver;
    
    // 初始状态未连接
    EXPECT_FALSE(driver.isConnected());
    
    // 创建连接配置
    ModbusTcpConfig tcpConfig;
    tcpConfig.host = "192.168.1.100";
    tcpConfig.port = 502;
    tcpConfig.unitId = 1;
    
    ConnectionConfig config;
    config.protocol = tcpConfig;
    config.timeoutMs = 3000;
    
    // 连接
    auto connectResult = driver.connect(config);
    EXPECT_TRUE(connectResult.is_ok());
    EXPECT_TRUE(driver.isConnected());
    
    // 重复连接应失败
    auto reconnectResult = driver.connect(config);
    EXPECT_FALSE(reconnectResult.is_ok());
    
    // 断开连接
    auto disconnectResult = driver.disconnect();
    EXPECT_TRUE(disconnectResult.is_ok());
    EXPECT_FALSE(driver.isConnected());
}

TEST(ModbusTcpDriver, InvalidConfig) {
    ModbusTcpDriver driver;
    
    // 使用错误的配置类型
    ModbusRtuConfig rtuConfig;
    rtuConfig.port = "/dev/ttyS0";
    
    ConnectionConfig config;
    config.protocol = rtuConfig;
    
    auto result = driver.connect(config);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
}

TEST(ModbusTcpDriver, ReadHoldingRegisters) {
    ModbusTcpDriver driver;
    
    // 连接
    ModbusTcpConfig tcpConfig;
    tcpConfig.host = "192.168.1.100";
    tcpConfig.port = 502;
    tcpConfig.unitId = 1;
    
    ConnectionConfig config;
    config.protocol = tcpConfig;
    driver.connect(config);
    
    // 创建数据点定义
    DataPointDef point;
    point.id = "temperature";
    point.name = "温度";
    point.dataType = DataType::Int16;
    point.access = AccessMode::Read;
    point.address = {{"function_code", 3}, {"register", 0}, {"count", 1}};
    point.byteOrder = ByteOrder::BigEndian;
    
    // 读取数据点
    auto result = driver.readPoints({point});
    EXPECT_TRUE(result.is_ok());
    EXPECT_EQ(result.value().size(), 1u);
    EXPECT_EQ(result.value()[0].pointId, "temperature");
    EXPECT_EQ(result.value()[0].quality, Quality::Good);
}

TEST(ModbusTcpDriver, ReadMultiplePoints) {
    ModbusTcpDriver driver;
    
    ModbusTcpConfig tcpConfig;
    tcpConfig.host = "192.168.1.100";
    tcpConfig.port = 502;
    tcpConfig.unitId = 1;
    
    ConnectionConfig config;
    config.protocol = tcpConfig;
    driver.connect(config);
    
    // 创建多个数据点
    std::vector<DataPointDef> points;
    
    DataPointDef point1;
    point1.id = "temp";
    point1.dataType = DataType::Int16;
    point1.access = AccessMode::Read;
    point1.address = {{"function_code", 3}, {"register", 0}, {"count", 1}};
    points.push_back(point1);
    
    DataPointDef point2;
    point2.id = "humidity";
    point2.dataType = DataType::Int16;
    point2.access = AccessMode::Read;
    point2.address = {{"function_code", 3}, {"register", 1}, {"count", 1}};
    points.push_back(point2);
    
    DataPointDef point3;
    point3.id = "pressure";
    point3.dataType = DataType::Int16;
    point3.access = AccessMode::Read;
    point3.address = {{"function_code", 3}, {"register", 2}, {"count", 1}};
    points.push_back(point3);
    
    auto result = driver.readPoints(points);
    EXPECT_TRUE(result.is_ok());
    EXPECT_EQ(result.value().size(), 3u);
    EXPECT_EQ(result.value()[0].pointId, "temp");
    EXPECT_EQ(result.value()[1].pointId, "humidity");
    EXPECT_EQ(result.value()[2].pointId, "pressure");
}

TEST(ModbusTcpDriver, WriteHoldingRegister) {
    ModbusTcpDriver driver;
    
    ModbusTcpConfig tcpConfig;
    tcpConfig.host = "192.168.1.100";
    tcpConfig.port = 502;
    tcpConfig.unitId = 1;
    
    ConnectionConfig config;
    config.protocol = tcpConfig;
    driver.connect(config);
    
    // 创建可写数据点
    DataPointDef point;
    point.id = "setpoint";
    point.name = "设定值";
    point.dataType = DataType::Int16;
    point.access = AccessMode::ReadWrite;
    point.address = {{"function_code", 6}, {"register", 10}};
    point.byteOrder = ByteOrder::BigEndian;
    
    // 写入值
    Value writeValue = int64_t(200);
    auto writeResult = driver.writePoint(point, writeValue);
    EXPECT_TRUE(writeResult.is_ok());
    
    // 读取验证
    point.address["function_code"] = 3;
    auto readResult = driver.readPoints({point});
    EXPECT_TRUE(readResult.is_ok());
    EXPECT_EQ(std::get<int64_t>(readResult.value()[0].value), 200);
}

TEST(ModbusTcpDriver, WriteCoil) {
    ModbusTcpDriver driver;
    
    ModbusTcpConfig tcpConfig;
    tcpConfig.host = "192.168.1.100";
    tcpConfig.port = 502;
    tcpConfig.unitId = 1;
    
    ConnectionConfig config;
    config.protocol = tcpConfig;
    driver.connect(config);
    
    // 创建线圈数据点
    DataPointDef point;
    point.id = "switch";
    point.name = "开关";
    point.dataType = DataType::Bool;
    point.access = AccessMode::ReadWrite;
    point.address = {{"function_code", 5}, {"register", 0}};
    
    // 写入 true
    Value writeValue = true;
    auto writeResult = driver.writePoint(point, writeValue);
    EXPECT_TRUE(writeResult.is_ok());
    
    // 读取验证
    point.address["function_code"] = 1;
    auto readResult = driver.readPoints({point});
    EXPECT_TRUE(readResult.is_ok());
    EXPECT_TRUE(std::get<bool>(readResult.value()[0].value));
    
    // 写入 false
    writeValue = false;
    point.address["function_code"] = 5;
    writeResult = driver.writePoint(point, writeValue);
    EXPECT_TRUE(writeResult.is_ok());
    
    // 读取验证
    point.address["function_code"] = 1;
    readResult = driver.readPoints({point});
    EXPECT_TRUE(readResult.is_ok());
    EXPECT_FALSE(std::get<bool>(readResult.value()[0].value));
}

TEST(ModbusTcpDriver, ReadNotConnected) {
    ModbusTcpDriver driver;
    
    DataPointDef point;
    point.id = "test";
    point.address = {{"function_code", 3}, {"register", 0}, {"count", 1}};
    
    // 未连接时读取应失败
    auto result = driver.readPoints({point});
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ProtocolError);
}

TEST(ModbusTcpDriver, ReadWithTransform) {
    ModbusTcpDriver driver;
    
    ModbusTcpConfig tcpConfig;
    tcpConfig.host = "192.168.1.100";
    tcpConfig.port = 502;
    tcpConfig.unitId = 1;
    
    ConnectionConfig config;
    config.protocol = tcpConfig;
    driver.connect(config);
    
    // 创建带线性变换的数据点
    DataPointDef point;
    point.id = "temperature";
    point.name = "温度";
    point.dataType = DataType::Int16;
    point.access = AccessMode::Read;
    point.address = {{"function_code", 3}, {"register", 0}, {"count", 1}};
    point.byteOrder = ByteOrder::BigEndian;
    point.transform = TransformConfig{0.1, -10.0};  // scale=0.1, offset=-10
    
    auto result = driver.readPoints({point});
    EXPECT_TRUE(result.is_ok());
    EXPECT_EQ(result.value().size(), 1u);
    
    // 值应该是 double 类型
    EXPECT_TRUE(std::holds_alternative<double>(result.value()[0].value));
}

// ============================================================================
// MQTT 驱动测试
// ============================================================================

TEST(MqttDriver, ConnectAndDisconnect) {
    MqttDriver driver;
    
    // 初始状态未连接
    EXPECT_FALSE(driver.isConnected());
    
    // 创建连接配置
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.port = 1883;
    mqttConfig.clientId = "test_client";
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    config.timeoutMs = 3000;
    
    // 连接
    auto connectResult = driver.connect(config);
    EXPECT_TRUE(connectResult.is_ok());
    EXPECT_TRUE(driver.isConnected());
    
    // 重复连接应失败
    auto reconnectResult = driver.connect(config);
    EXPECT_FALSE(reconnectResult.is_ok());
    
    // 断开连接
    auto disconnectResult = driver.disconnect();
    EXPECT_TRUE(disconnectResult.is_ok());
    EXPECT_FALSE(driver.isConnected());
}

TEST(MqttDriver, InvalidConfig) {
    MqttDriver driver;
    
    // 使用错误的配置类型
    ModbusTcpConfig tcpConfig;
    tcpConfig.host = "192.168.1.1";
    tcpConfig.port = 502;
    
    ConnectionConfig config;
    config.protocol = tcpConfig;
    
    auto result = driver.connect(config);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
}

TEST(MqttDriver, EmptyBrokerConfig) {
    MqttDriver driver;
    
    // 空 broker 地址
    MqttConfig mqttConfig;
    mqttConfig.broker = "";
    mqttConfig.clientId = "test_client";
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    
    auto result = driver.connect(config);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
}

TEST(MqttDriver, EmptyClientIdConfig) {
    MqttDriver driver;
    
    // 空 clientId
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.clientId = "";
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    
    auto result = driver.connect(config);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
}

TEST(MqttDriver, SubscribeAndUnsubscribe) {
    MqttDriver driver;
    
    // 连接
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.port = 1883;
    mqttConfig.clientId = "test_client";
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 订阅主题
    auto subResult = driver.subscribe("sensors/temperature", 1);
    EXPECT_TRUE(subResult.is_ok());
    
    // 验证订阅列表
    auto topics = driver.subscribedTopics();
    EXPECT_EQ(topics.size(), 1u);
    EXPECT_EQ(topics[0], "sensors/temperature");
    
    // 订阅另一个主题
    subResult = driver.subscribe("sensors/humidity", 0);
    EXPECT_TRUE(subResult.is_ok());
    
    topics = driver.subscribedTopics();
    EXPECT_EQ(topics.size(), 2u);
    
    // 取消订阅
    auto unsubResult = driver.unsubscribe("sensors/temperature");
    EXPECT_TRUE(unsubResult.is_ok());
    
    topics = driver.subscribedTopics();
    EXPECT_EQ(topics.size(), 1u);
    EXPECT_EQ(topics[0], "sensors/humidity");
}

TEST(MqttDriver, SubscribeNotConnected) {
    MqttDriver driver;
    
    // 未连接时订阅应失败
    auto result = driver.subscribe("test/topic", 0);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ProtocolError);
}

TEST(MqttDriver, PublishMessage) {
    MqttDriver driver;
    
    // 连接
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.port = 1883;
    mqttConfig.clientId = "test_client";
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 发布消息
    auto pubResult = driver.publish("sensors/data", "{\"temperature\": 25.5}", 1, false);
    EXPECT_TRUE(pubResult.is_ok());
    
    // 验证最后发布的消息
    auto lastMsg = driver.lastPublishedMessage();
    EXPECT_TRUE(lastMsg.has_value());
    EXPECT_EQ(lastMsg->topic, "sensors/data");
    EXPECT_EQ(lastMsg->payload, "{\"temperature\": 25.5}");
    EXPECT_EQ(lastMsg->qos, 1);
    EXPECT_FALSE(lastMsg->retained);
}

TEST(MqttDriver, PublishNotConnected) {
    MqttDriver driver;
    
    // 未连接时发布应失败
    auto result = driver.publish("test/topic", "test payload", 0, false);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ProtocolError);
}

TEST(MqttDriver, PublishInvalidQos) {
    MqttDriver driver;
    
    // 连接
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.clientId = "test_client";
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 无效的 QoS
    auto result = driver.publish("test/topic", "test payload", 3, false);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
}

TEST(MqttDriver, SimulateMessageReceive) {
    MqttDriver driver;
    
    // 连接
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.clientId = "test_client";
    mqttConfig.topics.push_back({"sensors/#", 0, true});
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 初始消息队列为空
    EXPECT_EQ(driver.pendingMessageCount(), 0u);
    
    // 模拟接收消息
    MqttMessage msg;
    msg.topic = "sensors/temperature";
    msg.payload = "{\"value\": 25.5}";
    msg.qos = 0;
    msg.timestamp = std::chrono::system_clock::now();
    
    driver.simulateMessage(msg);
    
    // 验证消息队列
    EXPECT_EQ(driver.pendingMessageCount(), 1u);
    
    // 获取消息
    auto receivedMsg = driver.popMessage();
    EXPECT_TRUE(receivedMsg.has_value());
    EXPECT_EQ(receivedMsg->topic, "sensors/temperature");
    EXPECT_EQ(receivedMsg->payload, "{\"value\": 25.5}");
    
    // 队列应为空
    EXPECT_EQ(driver.pendingMessageCount(), 0u);
}

TEST(MqttDriver, MessageCallback) {
    MqttDriver driver;
    
    // 连接
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.clientId = "test_client";
    mqttConfig.topics.push_back({"sensors/#", 0, true});
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 设置消息回调
    bool callbackCalled = false;
    std::string receivedTopic;
    std::string receivedPayload;
    
    driver.setMessageCallback([&](const MqttMessage& msg) {
        callbackCalled = true;
        receivedTopic = msg.topic;
        receivedPayload = msg.payload;
    });
    
    // 模拟接收消息
    MqttMessage msg;
    msg.topic = "sensors/humidity";
    msg.payload = "{\"value\": 60}";
    msg.timestamp = std::chrono::system_clock::now();
    
    driver.simulateMessage(msg);
    
    // 验证回调被调用
    EXPECT_TRUE(callbackCalled);
    EXPECT_EQ(receivedTopic, "sensors/humidity");
    EXPECT_EQ(receivedPayload, "{\"value\": 60}");
}

TEST(MqttDriver, ReadPointsFromCache) {
    MqttDriver driver;
    
    // 连接
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.clientId = "test_client";
    mqttConfig.topics.push_back({"sensors/#", 0, true});
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 模拟接收包含数据点的消息
    MqttMessage msg;
    msg.topic = "sensors/data";
    msg.payload = "{\"temperature\": 25.5, \"humidity\": 60}";
    msg.timestamp = std::chrono::system_clock::now();
    
    driver.simulateMessage(msg);
    
    // 创建数据点定义
    DataPointDef tempPoint;
    tempPoint.id = "temperature";
    tempPoint.name = "温度";
    tempPoint.dataType = DataType::Float64;
    tempPoint.access = AccessMode::Read;
    
    DataPointDef humidPoint;
    humidPoint.id = "humidity";
    humidPoint.name = "湿度";
    humidPoint.dataType = DataType::Int64;
    humidPoint.access = AccessMode::Read;
    
    // 读取数据点
    auto result = driver.readPoints({tempPoint, humidPoint});
    EXPECT_TRUE(result.is_ok());
    EXPECT_EQ(result.value().size(), 2u);
    
    // 验证温度值
    EXPECT_EQ(result.value()[0].pointId, "temperature");
    EXPECT_EQ(result.value()[0].quality, Quality::Good);
    EXPECT_TRUE(std::holds_alternative<double>(result.value()[0].value));
    double tempValue = std::get<double>(result.value()[0].value);
    EXPECT_TRUE(std::abs(tempValue - 25.5) < 0.001);
    
    // 验证湿度值
    EXPECT_EQ(result.value()[1].pointId, "humidity");
    EXPECT_EQ(result.value()[1].quality, Quality::Good);
    EXPECT_TRUE(std::holds_alternative<int64_t>(result.value()[1].value));
    EXPECT_EQ(std::get<int64_t>(result.value()[1].value), 60);
}

TEST(MqttDriver, ReadPointsNotConnected) {
    MqttDriver driver;
    
    DataPointDef point;
    point.id = "test";
    
    // 未连接时读取应失败
    auto result = driver.readPoints({point});
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ProtocolError);
}

TEST(MqttDriver, ReadPointsNoCache) {
    MqttDriver driver;
    
    // 连接
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.clientId = "test_client";
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 创建数据点定义（没有缓存数据）
    DataPointDef point;
    point.id = "unknown_point";
    point.dataType = DataType::Int64;
    point.access = AccessMode::Read;
    
    // 读取数据点
    auto result = driver.readPoints({point});
    EXPECT_TRUE(result.is_ok());
    EXPECT_EQ(result.value().size(), 1u);
    
    // 没有缓存时应返回 Uncertain 质量
    EXPECT_EQ(result.value()[0].pointId, "unknown_point");
    EXPECT_EQ(result.value()[0].quality, Quality::Uncertain);
}

TEST(MqttDriver, WritePoint) {
    MqttDriver driver;
    
    // 连接
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.clientId = "test_client";
    mqttConfig.topics.push_back({"devices/control", 1, false});  // 写入主题
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 创建可写数据点
    DataPointDef point;
    point.id = "switch";
    point.name = "开关";
    point.dataType = DataType::Bool;
    point.access = AccessMode::ReadWrite;
    point.address = {{"topic", "devices/control"}};
    
    // 写入值
    Value writeValue = true;
    auto writeResult = driver.writePoint(point, writeValue);
    EXPECT_TRUE(writeResult.is_ok());
    
    // 验证发布的消息
    auto lastMsg = driver.lastPublishedMessage();
    EXPECT_TRUE(lastMsg.has_value());
    EXPECT_EQ(lastMsg->topic, "devices/control");
    // 消息应包含 JSON 格式的数据
    EXPECT_TRUE(lastMsg->payload.find("switch") != std::string::npos);
}

TEST(MqttDriver, WriteReadOnlyPoint) {
    MqttDriver driver;
    
    // 连接
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.clientId = "test_client";
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 创建只读数据点
    DataPointDef point;
    point.id = "readonly";
    point.name = "只读点";
    point.dataType = DataType::Int16;
    point.access = AccessMode::Read;
    
    // 尝试写入应失败
    Value writeValue = int64_t(100);
    auto result = driver.writePoint(point, writeValue);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ProtocolError);
}

TEST(MqttDriver, ClearMessages) {
    MqttDriver driver;
    
    // 连接
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.clientId = "test_client";
    mqttConfig.topics.push_back({"sensors/#", 0, true});
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 模拟接收多条消息
    for (int i = 0; i < 5; i++) {
        MqttMessage msg;
        msg.topic = "sensors/data";
        msg.payload = "{\"value\": " + std::to_string(i) + "}";
        msg.timestamp = std::chrono::system_clock::now();
        driver.simulateMessage(msg);
    }
    
    EXPECT_EQ(driver.pendingMessageCount(), 5u);
    
    // 清空消息队列
    driver.clearMessages();
    EXPECT_EQ(driver.pendingMessageCount(), 0u);
}

TEST(MqttDriver, AutoSubscribeOnConnect) {
    MqttDriver driver;
    
    // 配置中包含订阅主题
    MqttConfig mqttConfig;
    mqttConfig.broker = "mqtt.example.com";
    mqttConfig.clientId = "test_client";
    mqttConfig.topics.push_back({"sensors/temperature", 1, true});
    mqttConfig.topics.push_back({"sensors/humidity", 0, true});
    mqttConfig.topics.push_back({"devices/control", 1, false});  // 不订阅
    
    ConnectionConfig config;
    config.protocol = mqttConfig;
    driver.connect(config);
    
    // 验证自动订阅的主题
    auto topics = driver.subscribedTopics();
    EXPECT_EQ(topics.size(), 2u);
    
    bool hasTemp = false, hasHumid = false;
    for (const auto& topic : topics) {
        if (topic == "sensors/temperature") hasTemp = true;
        if (topic == "sensors/humidity") hasHumid = true;
    }
    EXPECT_TRUE(hasTemp);
    EXPECT_TRUE(hasHumid);
}

TEST(MqttDriver, TopicMatching) {
    // 测试主题匹配函数
    
    // 精确匹配
    EXPECT_TRUE(topicMatches("sensors/temperature", "sensors/temperature"));
    EXPECT_FALSE(topicMatches("sensors/temperature", "sensors/humidity"));
    
    // # 通配符
    EXPECT_TRUE(topicMatches("sensors/#", "sensors/temperature"));
    EXPECT_TRUE(topicMatches("sensors/#", "sensors/temperature/value"));
    EXPECT_FALSE(topicMatches("sensors/#", "devices/switch"));
    
    // + 通配符
    EXPECT_TRUE(topicMatches("sensors/+/value", "sensors/temperature/value"));
    EXPECT_TRUE(topicMatches("sensors/+/value", "sensors/humidity/value"));
    EXPECT_FALSE(topicMatches("sensors/+/value", "sensors/temperature/raw"));
}

// ============================================================================
// 主函数
// ============================================================================

int main() {
    std::cout << "=== Protocol Driver Tests ===\n\n";
    return RUN_ALL_TESTS();
}

#include "gateway/test/test_framework.hpp"
#include "gateway/north/north_client.hpp"
#include <nlohmann/json.hpp>

using namespace gateway;

// ============================================================================
// 北向客户端基础测试
// ============================================================================

TEST(NorthClientTest, DefaultConstruction) {
    NorthClient client;
    EXPECT_FALSE(client.isConnected());
    EXPECT_EQ(client.pendingMessageCount(), 0u);
}

TEST(NorthClientTest, ConnectWithValidConfig) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.port = 1883;
    config.clientId = "test-gateway-001";
    
    auto result = client.connect(config);
    EXPECT_TRUE(result.is_ok());
    EXPECT_TRUE(client.isConnected());
}

TEST(NorthClientTest, ConnectWithEmptyBroker) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "";
    config.clientId = "test-gateway-001";
    
    auto result = client.connect(config);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
}

TEST(NorthClientTest, ConnectWithEmptyClientId) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "";
    
    auto result = client.connect(config);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
}

TEST(NorthClientTest, DoubleConnect) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    
    auto result1 = client.connect(config);
    EXPECT_TRUE(result1.is_ok());
    
    auto result2 = client.connect(config);
    EXPECT_FALSE(result2.is_ok());
    EXPECT_EQ(result2.error().code(), ErrorCode::ProtocolError);
}

TEST(NorthClientTest, Disconnect) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    
    client.connect(config);
    EXPECT_TRUE(client.isConnected());
    
    auto result = client.disconnect();
    EXPECT_TRUE(result.is_ok());
    EXPECT_FALSE(client.isConnected());
}

TEST(NorthClientTest, DisconnectWhenNotConnected) {
    NorthClient client;
    client.setSimulationMode(true);
    
    auto result = client.disconnect();
    EXPECT_TRUE(result.is_ok());  // 断开未连接的客户端应该成功
}

// ============================================================================
// 数据上报测试
// ============================================================================

TEST(NorthClientTest, UploadDataWhenConnected) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    std::vector<DataPointValue> dataPoints;
    DataPointValue dp1;
    dp1.pointId = "temperature";
    dp1.value = 25.5;
    dp1.timestamp = std::chrono::system_clock::now();
    dp1.quality = Quality::Good;
    dataPoints.push_back(dp1);
    
    auto result = client.uploadData("device-001", dataPoints);
    EXPECT_TRUE(result.is_ok());
    
    auto lastUploaded = client.lastUploadedData();
    EXPECT_TRUE(lastUploaded.has_value());
    EXPECT_EQ(lastUploaded->deviceId, "device-001");
    EXPECT_EQ(lastUploaded->dataPoints.size(), 1u);
}

TEST(NorthClientTest, UploadDataWhenNotConnected) {
    NorthClient client;
    client.setSimulationMode(true);
    
    std::vector<DataPointValue> dataPoints;
    DataPointValue dp1;
    dp1.pointId = "temperature";
    dp1.value = 25.5;
    dp1.timestamp = std::chrono::system_clock::now();
    dataPoints.push_back(dp1);
    
    auto result = client.uploadData("device-001", dataPoints);
    EXPECT_FALSE(result.is_ok());
    
    // 消息应该被加入待发送队列
    EXPECT_EQ(client.pendingMessageCount(), 1u);
}


TEST(NorthClientTest, UploadDeviceStatus) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    auto result = client.uploadDeviceStatus("device-001", true, "Device online");
    EXPECT_TRUE(result.is_ok());
}

TEST(NorthClientTest, UploadGatewayStatus) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    nlohmann::json metrics;
    metrics["cpu_usage"] = 25.5;
    metrics["memory_usage"] = 512;
    
    auto result = client.uploadGatewayStatus("running", metrics);
    EXPECT_TRUE(result.is_ok());
}

// ============================================================================
// 控制指令回调测试
// ============================================================================

TEST(NorthClientTest, ControlCommandCallback) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    bool callbackCalled = false;
    ControlCommand receivedCmd;
    
    client.setControlCommandCallback([&](const ControlCommand& cmd) {
        callbackCalled = true;
        receivedCmd = cmd;
    });
    
    ControlCommand cmd;
    cmd.commandId = "cmd-001";
    cmd.deviceId = "device-001";
    cmd.pointId = "switch";
    cmd.value = true;
    
    client.simulateControlCommand(cmd);
    
    EXPECT_TRUE(callbackCalled);
    EXPECT_EQ(receivedCmd.commandId, "cmd-001");
    EXPECT_EQ(receivedCmd.deviceId, "device-001");
    EXPECT_EQ(receivedCmd.pointId, "switch");
    EXPECT_TRUE(std::get<bool>(receivedCmd.value));
}

TEST(NorthClientTest, ControlCommandCallbackNotCalledWhenDisconnected) {
    NorthClient client;
    client.setSimulationMode(true);
    
    bool callbackCalled = false;
    client.setControlCommandCallback([&](const ControlCommand&) {
        callbackCalled = true;
    });
    
    ControlCommand cmd;
    cmd.commandId = "cmd-001";
    client.simulateControlCommand(cmd);
    
    EXPECT_FALSE(callbackCalled);  // 未连接时不应调用回调
}

// ============================================================================
// 模板下发回调测试
// ============================================================================

TEST(NorthClientTest, TemplateDownloadCallback) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    bool callbackCalled = false;
    TemplateDownload receivedTmpl;
    
    client.setTemplateDownloadCallback([&](const TemplateDownload& tmpl) {
        callbackCalled = true;
        receivedTmpl = tmpl;
    });
    
    TemplateDownload tmpl;
    tmpl.templateId = "template-001";
    tmpl.action = "add";
    tmpl.templateJson = R"({"id": "template-001", "name": "Test Template"})";
    
    client.simulateTemplateDownload(tmpl);
    
    EXPECT_TRUE(callbackCalled);
    EXPECT_EQ(receivedTmpl.templateId, "template-001");
    EXPECT_EQ(receivedTmpl.action, "add");
}

// ============================================================================
// 连接状态回调测试
// ============================================================================

TEST(NorthClientTest, ConnectionStateCallback) {
    NorthClient client;
    client.setSimulationMode(true);
    
    bool callbackCalled = false;
    bool connectedState = false;
    std::string reason;
    
    client.setConnectionStateCallback([&](bool connected, const std::string& r) {
        callbackCalled = true;
        connectedState = connected;
        reason = r;
    });
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    EXPECT_TRUE(callbackCalled);
    EXPECT_TRUE(connectedState);
    
    callbackCalled = false;
    client.disconnect();
    
    EXPECT_TRUE(callbackCalled);
    EXPECT_FALSE(connectedState);
}

// ============================================================================
// 配置测试
// ============================================================================

TEST(NorthClientTest, ConfigRetrieval) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.port = 8883;
    config.clientId = "test-gateway-001";
    config.username = "user";
    config.password = "pass";
    config.useTls = true;
    
    client.connect(config);
    
    const auto& retrievedConfig = client.config();
    EXPECT_EQ(retrievedConfig.broker, "mqtt.example.com");
    EXPECT_EQ(retrievedConfig.port, 8883);
    EXPECT_EQ(retrievedConfig.clientId, "test-gateway-001");
    EXPECT_EQ(retrievedConfig.username.value(), "user");
    EXPECT_EQ(retrievedConfig.password.value(), "pass");
    EXPECT_TRUE(retrievedConfig.useTls);
}

// ============================================================================
// 主函数
// ============================================================================

int main(int argc, char** argv) {
    return RUN_ALL_TESTS();
}

// ============================================================================
// 数据上报格式测试
// ============================================================================

TEST(NorthClientTest, DataUploadFormat) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    std::vector<DataPointValue> dataPoints;
    
    // 添加不同类型的数据点
    DataPointValue dp1;
    dp1.pointId = "temperature";
    dp1.value = 25.5;
    dp1.timestamp = std::chrono::system_clock::now();
    dp1.quality = Quality::Good;
    dataPoints.push_back(dp1);
    
    DataPointValue dp2;
    dp2.pointId = "switch";
    dp2.value = true;
    dp2.timestamp = std::chrono::system_clock::now();
    dp2.quality = Quality::Good;
    dataPoints.push_back(dp2);
    
    DataPointValue dp3;
    dp3.pointId = "count";
    dp3.value = int64_t(100);
    dp3.timestamp = std::chrono::system_clock::now();
    dp3.quality = Quality::Good;
    dataPoints.push_back(dp3);
    
    auto result = client.uploadData("device-001", dataPoints);
    EXPECT_TRUE(result.is_ok());
    
    auto lastUploaded = client.lastUploadedData();
    EXPECT_TRUE(lastUploaded.has_value());
    EXPECT_EQ(lastUploaded->dataPoints.size(), 3u);
}

TEST(NorthClientTest, MultipleDataUploads) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    // 上报多个设备的数据
    for (int i = 0; i < 5; i++) {
        std::vector<DataPointValue> dataPoints;
        DataPointValue dp;
        dp.pointId = "value";
        dp.value = double(i * 10);
        dp.timestamp = std::chrono::system_clock::now();
        dataPoints.push_back(dp);
        
        auto result = client.uploadData("device-" + std::to_string(i), dataPoints);
        EXPECT_TRUE(result.is_ok());
    }
    
    // 最后上报的应该是 device-4
    auto lastUploaded = client.lastUploadedData();
    EXPECT_TRUE(lastUploaded.has_value());
    EXPECT_EQ(lastUploaded->deviceId, "device-4");
}

// ============================================================================
// 控制指令解析测试
// ============================================================================

TEST(NorthClientTest, ControlCommandWithIntValue) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    ControlCommand receivedCmd;
    client.setControlCommandCallback([&](const ControlCommand& cmd) {
        receivedCmd = cmd;
    });
    
    ControlCommand cmd;
    cmd.commandId = "cmd-001";
    cmd.deviceId = "device-001";
    cmd.pointId = "brightness";
    cmd.value = int64_t(75);
    
    client.simulateControlCommand(cmd);
    
    EXPECT_EQ(std::get<int64_t>(receivedCmd.value), 75);
}

TEST(NorthClientTest, ControlCommandWithDoubleValue) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    ControlCommand receivedCmd;
    client.setControlCommandCallback([&](const ControlCommand& cmd) {
        receivedCmd = cmd;
    });
    
    ControlCommand cmd;
    cmd.commandId = "cmd-001";
    cmd.deviceId = "device-001";
    cmd.pointId = "setpoint";
    cmd.value = 36.5;
    
    client.simulateControlCommand(cmd);
    
    EXPECT_DOUBLE_EQ(std::get<double>(receivedCmd.value), 36.5);
}

TEST(NorthClientTest, ControlCommandWithStringValue) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    ControlCommand receivedCmd;
    client.setControlCommandCallback([&](const ControlCommand& cmd) {
        receivedCmd = cmd;
    });
    
    ControlCommand cmd;
    cmd.commandId = "cmd-001";
    cmd.deviceId = "device-001";
    cmd.pointId = "mode";
    cmd.value = std::string("auto");
    
    client.simulateControlCommand(cmd);
    
    EXPECT_EQ(std::get<std::string>(receivedCmd.value), "auto");
}

// ============================================================================
// 模板下发解析测试
// ============================================================================

TEST(NorthClientTest, TemplateDownloadAdd) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    TemplateDownload receivedTmpl;
    client.setTemplateDownloadCallback([&](const TemplateDownload& tmpl) {
        receivedTmpl = tmpl;
    });
    
    TemplateDownload tmpl;
    tmpl.templateId = "template-001";
    tmpl.action = "add";
    tmpl.templateJson = R"({
        "id": "template-001",
        "version": "1.0.0",
        "name": "Temperature Sensor",
        "protocol": {"type": "modbus_rtu"}
    })";
    
    client.simulateTemplateDownload(tmpl);
    
    EXPECT_EQ(receivedTmpl.templateId, "template-001");
    EXPECT_EQ(receivedTmpl.action, "add");
    EXPECT_FALSE(receivedTmpl.templateJson.empty());
}

TEST(NorthClientTest, TemplateDownloadUpdate) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    TemplateDownload receivedTmpl;
    client.setTemplateDownloadCallback([&](const TemplateDownload& tmpl) {
        receivedTmpl = tmpl;
    });
    
    TemplateDownload tmpl;
    tmpl.templateId = "template-001";
    tmpl.action = "update";
    tmpl.templateJson = R"({"id": "template-001", "version": "1.1.0"})";
    
    client.simulateTemplateDownload(tmpl);
    
    EXPECT_EQ(receivedTmpl.action, "update");
}

TEST(NorthClientTest, TemplateDownloadDelete) {
    NorthClient client;
    client.setSimulationMode(true);
    
    NorthClientConfig config;
    config.broker = "mqtt.example.com";
    config.clientId = "test-gateway-001";
    client.connect(config);
    
    TemplateDownload receivedTmpl;
    client.setTemplateDownloadCallback([&](const TemplateDownload& tmpl) {
        receivedTmpl = tmpl;
    });
    
    TemplateDownload tmpl;
    tmpl.templateId = "template-001";
    tmpl.action = "delete";
    
    client.simulateTemplateDownload(tmpl);
    
    EXPECT_EQ(receivedTmpl.action, "delete");
}

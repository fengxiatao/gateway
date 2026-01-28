#include "gateway/test/test_framework.hpp"
#include "gateway/cloud/cloud_bridge.hpp"
#include "gateway/cloud/tuya_bridge.hpp"
#include "gateway/cloud/xiaomi_bridge.hpp"
#include <thread>
#include <chrono>

using namespace gateway;
using namespace gateway::test;

// ============================================================================
// CloudBridgeFactory 测试
// ============================================================================

TEST(CloudBridgeFactory, RegisterAndCreateTuyaBridge) {
    // 注册涂鸦桥接器
    registerTuyaBridge();
    
    auto& factory = CloudBridgeFactory::instance();
    
    // 验证已注册
    EXPECT_TRUE(factory.hasBridge(CloudPlatformType::Tuya));
    
    // 创建桥接器
    auto bridge = factory.createBridge(CloudPlatformType::Tuya);
    EXPECT_TRUE(bridge != nullptr);
    EXPECT_TRUE(bridge->platformType() == CloudPlatformType::Tuya);
}

TEST(CloudBridgeFactory, RegisterAndCreateXiaomiBridge) {
    // 注册小米桥接器
    registerXiaomiBridge();
    
    auto& factory = CloudBridgeFactory::instance();
    
    // 验证已注册
    EXPECT_TRUE(factory.hasBridge(CloudPlatformType::Xiaomi));
    
    // 创建桥接器
    auto bridge = factory.createBridge(CloudPlatformType::Xiaomi);
    EXPECT_TRUE(bridge != nullptr);
    EXPECT_TRUE(bridge->platformType() == CloudPlatformType::Xiaomi);
}

TEST(CloudBridgeFactory, CreateUnregisteredBridge) {
    auto& factory = CloudBridgeFactory::instance();
    
    // 尝试创建未注册的桥接器
    auto bridge = factory.createBridge(CloudPlatformType::Unknown);
    EXPECT_TRUE(bridge == nullptr);
}

TEST(CloudBridgeFactory, ListRegisteredTypes) {
    registerTuyaBridge();
    registerXiaomiBridge();
    
    auto& factory = CloudBridgeFactory::instance();
    auto types = factory.registeredTypes();
    
    EXPECT_GE(types.size(), 2u);
}

// ============================================================================
// TuyaBridge 测试
// ============================================================================

TEST(TuyaBridge, InitializeWithValidCredentials) {
    TuyaBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Tuya;
    creds.accessId = "test_access_id";
    creds.accessSecret = "test_access_secret";
    creds.region = "cn";
    
    auto result = bridge.initialize(creds);
    EXPECT_TRUE(result.is_ok());
    EXPECT_TRUE(bridge.isInitialized());
}

TEST(TuyaBridge, InitializeWithInvalidPlatform) {
    TuyaBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Xiaomi; // 错误的平台类型
    creds.accessId = "test_access_id";
    creds.accessSecret = "test_access_secret";
    creds.region = "cn";
    
    auto result = bridge.initialize(creds);
    EXPECT_TRUE(result.is_err());
    EXPECT_FALSE(bridge.isInitialized());
}

TEST(TuyaBridge, InitializeWithEmptyCredentials) {
    TuyaBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Tuya;
    creds.accessId = "";
    creds.accessSecret = "";
    creds.region = "cn";
    
    auto result = bridge.initialize(creds);
    EXPECT_TRUE(result.is_err());
}


TEST(TuyaBridge, ListDevices) {
    TuyaBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Tuya;
    creds.accessId = "test_access_id";
    creds.accessSecret = "test_access_secret";
    creds.region = "cn";
    
    auto initResult = bridge.initialize(creds);
    EXPECT_TRUE(initResult.is_ok());
    
    auto devicesResult = bridge.listDevices();
    EXPECT_TRUE(devicesResult.is_ok());
    
    auto& devices = devicesResult.value();
    EXPECT_GE(devices.size(), 1u);
    
    // 验证设备信息
    for (const auto& device : devices) {
        EXPECT_FALSE(device.deviceId.empty());
        EXPECT_FALSE(device.name.empty());
    }
}

TEST(TuyaBridge, GetDeviceState) {
    TuyaBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Tuya;
    creds.accessId = "test_access_id";
    creds.accessSecret = "test_access_secret";
    creds.region = "cn";
    
    auto initResult = bridge.initialize(creds);
    EXPECT_TRUE(initResult.is_ok());
    
    auto stateResult = bridge.getDeviceState("device_001");
    EXPECT_TRUE(stateResult.is_ok());
    
    auto& state = stateResult.value();
    EXPECT_EQ(state.deviceId, "device_001");
    EXPECT_FALSE(state.properties.empty());
}

TEST(TuyaBridge, ControlDevice) {
    TuyaBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Tuya;
    creds.accessId = "test_access_id";
    creds.accessSecret = "test_access_secret";
    creds.region = "cn";
    
    auto initResult = bridge.initialize(creds);
    EXPECT_TRUE(initResult.is_ok());
    
    DeviceCommand cmd;
    cmd.commandId = "switch";
    cmd.value = true;
    
    auto controlResult = bridge.controlDevice("device_001", cmd);
    EXPECT_TRUE(controlResult.is_ok());
}

TEST(TuyaBridge, ControlDeviceBatch) {
    TuyaBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Tuya;
    creds.accessId = "test_access_id";
    creds.accessSecret = "test_access_secret";
    creds.region = "cn";
    
    auto initResult = bridge.initialize(creds);
    EXPECT_TRUE(initResult.is_ok());
    
    std::vector<DeviceCommand> commands;
    commands.push_back({"switch", true});
    commands.push_back({"brightness", int64_t(80)});
    
    auto controlResult = bridge.controlDeviceBatch("device_001", commands);
    EXPECT_TRUE(controlResult.is_ok());
}

TEST(TuyaBridge, Shutdown) {
    TuyaBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Tuya;
    creds.accessId = "test_access_id";
    creds.accessSecret = "test_access_secret";
    creds.region = "cn";
    
    auto initResult = bridge.initialize(creds);
    EXPECT_TRUE(initResult.is_ok());
    EXPECT_TRUE(bridge.isInitialized());
    
    auto shutdownResult = bridge.shutdown();
    EXPECT_TRUE(shutdownResult.is_ok());
    EXPECT_FALSE(bridge.isInitialized());
}

TEST(TuyaBridge, OperationsWithoutInitialize) {
    TuyaBridge bridge;
    
    // 未初始化时调用应返回错误
    auto devicesResult = bridge.listDevices();
    EXPECT_TRUE(devicesResult.is_err());
    
    auto stateResult = bridge.getDeviceState("device_001");
    EXPECT_TRUE(stateResult.is_err());
    
    DeviceCommand cmd;
    cmd.commandId = "switch";
    cmd.value = true;
    auto controlResult = bridge.controlDevice("device_001", cmd);
    EXPECT_TRUE(controlResult.is_err());
}

// ============================================================================
// XiaomiBridge 测试
// ============================================================================

TEST(XiaomiBridge, InitializeWithValidCredentials) {
    XiaomiBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Xiaomi;
    creds.accessId = "test_app_id";
    creds.accessSecret = "test_app_secret";
    creds.region = "cn";
    
    auto result = bridge.initialize(creds);
    EXPECT_TRUE(result.is_ok());
    EXPECT_TRUE(bridge.isInitialized());
}

TEST(XiaomiBridge, InitializeWithInvalidPlatform) {
    XiaomiBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Tuya; // 错误的平台类型
    creds.accessId = "test_app_id";
    creds.accessSecret = "test_app_secret";
    creds.region = "cn";
    
    auto result = bridge.initialize(creds);
    EXPECT_TRUE(result.is_err());
    EXPECT_FALSE(bridge.isInitialized());
}


TEST(XiaomiBridge, ListDevices) {
    XiaomiBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Xiaomi;
    creds.accessId = "test_app_id";
    creds.accessSecret = "test_app_secret";
    creds.region = "cn";
    
    auto initResult = bridge.initialize(creds);
    EXPECT_TRUE(initResult.is_ok());
    
    auto devicesResult = bridge.listDevices();
    EXPECT_TRUE(devicesResult.is_ok());
    
    auto& devices = devicesResult.value();
    EXPECT_GE(devices.size(), 1u);
    
    for (const auto& device : devices) {
        EXPECT_FALSE(device.deviceId.empty());
        EXPECT_FALSE(device.name.empty());
    }
}

TEST(XiaomiBridge, GetDeviceState) {
    XiaomiBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Xiaomi;
    creds.accessId = "test_app_id";
    creds.accessSecret = "test_app_secret";
    creds.region = "cn";
    
    auto initResult = bridge.initialize(creds);
    EXPECT_TRUE(initResult.is_ok());
    
    auto stateResult = bridge.getDeviceState("xiaomi_device_001");
    EXPECT_TRUE(stateResult.is_ok());
    
    auto& state = stateResult.value();
    EXPECT_EQ(state.deviceId, "xiaomi_device_001");
}

TEST(XiaomiBridge, ControlDevice) {
    XiaomiBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Xiaomi;
    creds.accessId = "test_app_id";
    creds.accessSecret = "test_app_secret";
    creds.region = "cn";
    
    auto initResult = bridge.initialize(creds);
    EXPECT_TRUE(initResult.is_ok());
    
    DeviceCommand cmd;
    cmd.commandId = "2.1"; // siid.piid 格式
    cmd.value = true;
    
    auto controlResult = bridge.controlDevice("xiaomi_device_001", cmd);
    EXPECT_TRUE(controlResult.is_ok());
}

TEST(XiaomiBridge, Shutdown) {
    XiaomiBridge bridge;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Xiaomi;
    creds.accessId = "test_app_id";
    creds.accessSecret = "test_app_secret";
    creds.region = "cn";
    
    auto initResult = bridge.initialize(creds);
    EXPECT_TRUE(initResult.is_ok());
    
    auto shutdownResult = bridge.shutdown();
    EXPECT_TRUE(shutdownResult.is_ok());
    EXPECT_FALSE(bridge.isInitialized());
}

// ============================================================================
// InMemoryCredentialStore 测试
// ============================================================================

TEST(InMemoryCredentialStore, StoreAndRetrieve) {
    InMemoryCredentialStore store;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Tuya;
    creds.accessId = "test_id";
    creds.accessSecret = "test_secret";
    creds.region = "cn";
    
    auto storeResult = store.store("tuya_creds", creds);
    EXPECT_TRUE(storeResult.is_ok());
    EXPECT_TRUE(store.exists("tuya_creds"));
    
    auto retrieveResult = store.retrieve("tuya_creds");
    EXPECT_TRUE(retrieveResult.is_ok());
    EXPECT_EQ(retrieveResult.value().accessId, "test_id");
    EXPECT_EQ(retrieveResult.value().accessSecret, "test_secret");
}

TEST(InMemoryCredentialStore, RetrieveNonExistent) {
    InMemoryCredentialStore store;
    
    auto result = store.retrieve("non_existent");
    EXPECT_TRUE(result.is_err());
}

TEST(InMemoryCredentialStore, Remove) {
    InMemoryCredentialStore store;
    
    CloudCredentials creds;
    creds.platform = CloudPlatformType::Tuya;
    creds.accessId = "test_id";
    creds.accessSecret = "test_secret";
    creds.region = "cn";
    
    store.store("tuya_creds", creds);
    EXPECT_TRUE(store.exists("tuya_creds"));
    
    auto removeResult = store.remove("tuya_creds");
    EXPECT_TRUE(removeResult.is_ok());
    EXPECT_FALSE(store.exists("tuya_creds"));
}

TEST(InMemoryCredentialStore, ListKeys) {
    InMemoryCredentialStore store;
    
    CloudCredentials creds1;
    creds1.platform = CloudPlatformType::Tuya;
    creds1.accessId = "tuya_id";
    creds1.accessSecret = "tuya_secret";
    creds1.region = "cn";
    
    CloudCredentials creds2;
    creds2.platform = CloudPlatformType::Xiaomi;
    creds2.accessId = "xiaomi_id";
    creds2.accessSecret = "xiaomi_secret";
    creds2.region = "cn";
    
    store.store("tuya", creds1);
    store.store("xiaomi", creds2);
    
    auto keys = store.listKeys();
    EXPECT_EQ(keys.size(), 2u);
}

// ============================================================================
// CloudPlatformType 转换测试
// ============================================================================

TEST(CloudPlatformType, ToString) {
    EXPECT_STREQ(cloud_platform_type_to_string(CloudPlatformType::Tuya), "tuya");
    EXPECT_STREQ(cloud_platform_type_to_string(CloudPlatformType::Xiaomi), "xiaomi");
    EXPECT_STREQ(cloud_platform_type_to_string(CloudPlatformType::Unknown), "unknown");
}

TEST(CloudPlatformType, FromString) {
    auto tuya = cloud_platform_type_from_string("tuya");
    EXPECT_TRUE(tuya.has_value());
    EXPECT_TRUE(tuya.value() == CloudPlatformType::Tuya);
    
    auto tuyaCloud = cloud_platform_type_from_string("tuya_cloud");
    EXPECT_TRUE(tuyaCloud.has_value());
    EXPECT_TRUE(tuyaCloud.value() == CloudPlatformType::Tuya);
    
    auto xiaomi = cloud_platform_type_from_string("xiaomi");
    EXPECT_TRUE(xiaomi.has_value());
    EXPECT_TRUE(xiaomi.value() == CloudPlatformType::Xiaomi);
    
    auto unknown = cloud_platform_type_from_string("invalid");
    EXPECT_FALSE(unknown.has_value());
}

// ============================================================================
// 区域端点测试
// ============================================================================

TEST(TuyaRegionEndpoint, GetEndpoint) {
    EXPECT_EQ(TuyaRegionEndpoint::getEndpoint("cn"), "https://openapi.tuyacn.com");
    EXPECT_EQ(TuyaRegionEndpoint::getEndpoint("us"), "https://openapi.tuyaus.com");
    EXPECT_EQ(TuyaRegionEndpoint::getEndpoint("eu"), "https://openapi.tuyaeu.com");
    EXPECT_EQ(TuyaRegionEndpoint::getEndpoint("in"), "https://openapi.tuyain.com");
    // 未知区域默认返回中国区
    EXPECT_EQ(TuyaRegionEndpoint::getEndpoint("unknown"), "https://openapi.tuyacn.com");
}

TEST(XiaomiRegionEndpoint, GetEndpoint) {
    EXPECT_EQ(XiaomiRegionEndpoint::getEndpoint("cn"), "https://api.io.mi.com/app");
    EXPECT_EQ(XiaomiRegionEndpoint::getEndpoint("de"), "https://de.api.io.mi.com/app");
    EXPECT_EQ(XiaomiRegionEndpoint::getEndpoint("us"), "https://us.api.io.mi.com/app");
    EXPECT_EQ(XiaomiRegionEndpoint::getEndpoint("sg"), "https://sg.api.io.mi.com/app");
    // 未知区域默认返回中国区
    EXPECT_EQ(XiaomiRegionEndpoint::getEndpoint("unknown"), "https://api.io.mi.com/app");
}

// ============================================================================
// 主函数
// ============================================================================

int main() {
    return RUN_ALL_TESTS();
}

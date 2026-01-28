/**
 * @file test_data_point_store.cpp
 * @brief 数据点存储单元测试
 */

#include "gateway/store/data_point_store.hpp"
#include "gateway/test/test_framework.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

using namespace gateway;
using namespace gateway::test;

// ============================================================================
// RingBuffer 测试
// ============================================================================

TEST(RingBufferTest, PushAndLatest) {
    RingBuffer buffer(10);

    EXPECT_TRUE(buffer.empty());
    EXPECT_EQ(buffer.size(), 0u);
    EXPECT_FALSE(buffer.latest().has_value());

    DataPointValue value1;
    value1.pointId = "test";
    value1.value = Value(42.0);
    value1.timestamp = std::chrono::system_clock::now();
    value1.quality = Quality::Good;

    buffer.push(value1);

    EXPECT_FALSE(buffer.empty());
    EXPECT_EQ(buffer.size(), 1u);
    EXPECT_TRUE(buffer.latest().has_value());
    EXPECT_EQ(std::get<double>(buffer.latest()->value), 42.0);
}

TEST(RingBufferTest, CapacityLimit) {
    RingBuffer buffer(5);

    for (int i = 0; i < 10; i++) {
        DataPointValue value;
        value.pointId = "test";
        value.value = Value(static_cast<double>(i));
        value.timestamp = std::chrono::system_clock::now();
        value.quality = Quality::Good;
        buffer.push(value);
    }

    // 应该只保留最后 5 个
    EXPECT_EQ(buffer.size(), 5u);

    auto all = buffer.getAll();
    EXPECT_EQ(all.size(), 5u);

    // 验证保留的是最后 5 个值 (5, 6, 7, 8, 9)
    for (size_t i = 0; i < all.size(); i++) {
        EXPECT_EQ(std::get<double>(all[i].value), static_cast<double>(i + 5));
    }
}

TEST(RingBufferTest, GetHistory) {
    RingBuffer buffer(100);

    auto now = std::chrono::system_clock::now();

    // 添加一些历史数据
    for (int i = 0; i < 10; i++) {
        DataPointValue value;
        value.pointId = "test";
        value.value = Value(static_cast<double>(i));
        // 模拟不同时间的数据
        value.timestamp = now - std::chrono::seconds(10 - i);
        value.quality = Quality::Good;
        buffer.push(value);
    }

    // 获取最近 5 秒的数据
    auto history = buffer.getHistory(std::chrono::seconds(5));

    // 应该返回最近 5 秒内的数据
    EXPECT_TRUE(history.size() >= 4 && history.size() <= 6);
}

TEST(RingBufferTest, Clear) {
    RingBuffer buffer(10);

    DataPointValue value;
    value.pointId = "test";
    value.value = Value(42.0);
    value.timestamp = std::chrono::system_clock::now();
    value.quality = Quality::Good;

    buffer.push(value);
    EXPECT_FALSE(buffer.empty());

    buffer.clear();
    EXPECT_TRUE(buffer.empty());
    EXPECT_EQ(buffer.size(), 0u);
}

// ============================================================================
// DataPointStore 测试
// ============================================================================

TEST(DataPointStoreTest, UpdateAndGetCurrent) {
    DataPointStore store(100);

    DataPointValue value;
    value.pointId = "temperature";
    value.value = Value(25.5);
    value.timestamp = std::chrono::system_clock::now();
    value.quality = Quality::Good;

    store.update("device1", "temperature", value);

    auto current = store.getCurrent("device1", "temperature");
    EXPECT_TRUE(current.has_value());
    EXPECT_EQ(std::get<double>(current->value), 25.5);
}

TEST(DataPointStoreTest, GetCurrentNonExistent) {
    DataPointStore store(100);

    auto current = store.getCurrent("nonexistent", "point");
    EXPECT_FALSE(current.has_value());
}

TEST(DataPointStoreTest, GetHistory) {
    DataPointStore store(100);

    auto now = std::chrono::system_clock::now();

    // 添加多个数据点
    for (int i = 0; i < 10; i++) {
        DataPointValue value;
        value.pointId = "temperature";
        value.value = Value(20.0 + i);
        value.timestamp = now - std::chrono::seconds(10 - i);
        value.quality = Quality::Good;

        store.update("device1", "temperature", value);
    }

    // 获取最近 5 秒的历史
    auto history = store.getHistory("device1", "temperature", std::chrono::seconds(5));
    EXPECT_TRUE(history.size() >= 4);
}

TEST(DataPointStoreTest, GetHistoryNonExistent) {
    DataPointStore store(100);

    auto history = store.getHistory("nonexistent", "point", std::chrono::seconds(60));
    EXPECT_TRUE(history.empty());
}

TEST(DataPointStoreTest, Subscribe) {
    DataPointStore store(100);

    std::atomic<int> callbackCount{0};
    double lastValue = 0.0;

    auto subId = store.subscribe("device1", "temperature",
                                  [&](const std::string& deviceId, const std::string& pointId,
                                      const DataPointValue& value) {
                                      EXPECT_EQ(deviceId, std::string("device1"));
                                      EXPECT_EQ(pointId, std::string("temperature"));
                                      lastValue = std::get<double>(value.value);
                                      callbackCount++;
                                  });

    EXPECT_TRUE(subId > 0u);

    // 更新数据
    DataPointValue value;
    value.pointId = "temperature";
    value.value = Value(25.5);
    value.timestamp = std::chrono::system_clock::now();
    value.quality = Quality::Good;

    store.update("device1", "temperature", value);

    EXPECT_EQ(callbackCount.load(), 1);
    EXPECT_EQ(lastValue, 25.5);

    // 更新其他数据点不应触发回调
    DataPointValue value2;
    value2.pointId = "humidity";
    value2.value = Value(60.0);
    value2.timestamp = std::chrono::system_clock::now();
    value2.quality = Quality::Good;

    store.update("device1", "humidity", value2);

    EXPECT_EQ(callbackCount.load(), 1);  // 仍然是 1
}

TEST(DataPointStoreTest, SubscribeAll) {
    DataPointStore store(100);

    std::atomic<int> callbackCount{0};

    auto subId = store.subscribeAll(
        [&](const std::string& /*deviceId*/, const std::string& /*pointId*/,
            const DataPointValue& /*value*/) { callbackCount++; });

    EXPECT_TRUE(subId > 0u);

    // 更新多个数据点
    DataPointValue value;
    value.pointId = "test";
    value.value = Value(1.0);
    value.timestamp = std::chrono::system_clock::now();
    value.quality = Quality::Good;

    store.update("device1", "temperature", value);
    store.update("device1", "humidity", value);
    store.update("device2", "temperature", value);

    EXPECT_EQ(callbackCount.load(), 3);
}

TEST(DataPointStoreTest, Unsubscribe) {
    DataPointStore store(100);

    std::atomic<int> callbackCount{0};

    auto subId = store.subscribeAll(
        [&](const std::string& /*deviceId*/, const std::string& /*pointId*/,
            const DataPointValue& /*value*/) { callbackCount++; });

    DataPointValue value;
    value.pointId = "test";
    value.value = Value(1.0);
    value.timestamp = std::chrono::system_clock::now();
    value.quality = Quality::Good;

    store.update("device1", "temperature", value);
    EXPECT_EQ(callbackCount.load(), 1);

    // 取消订阅
    store.unsubscribe(subId);

    store.update("device1", "temperature", value);
    EXPECT_EQ(callbackCount.load(), 1);  // 不再增加
}

TEST(DataPointStoreTest, GetAllCurrent) {
    DataPointStore store(100);

    DataPointValue value1;
    value1.pointId = "temperature";
    value1.value = Value(25.5);
    value1.timestamp = std::chrono::system_clock::now();
    value1.quality = Quality::Good;

    DataPointValue value2;
    value2.pointId = "humidity";
    value2.value = Value(60.0);
    value2.timestamp = std::chrono::system_clock::now();
    value2.quality = Quality::Good;

    store.update("device1", "temperature", value1);
    store.update("device1", "humidity", value2);
    store.update("device2", "temperature", value1);

    auto all = store.getAllCurrent();
    EXPECT_EQ(all.size(), 3u);
}

TEST(DataPointStoreTest, GetDevicePoints) {
    DataPointStore store(100);

    DataPointValue value;
    value.pointId = "test";
    value.value = Value(1.0);
    value.timestamp = std::chrono::system_clock::now();
    value.quality = Quality::Good;

    store.update("device1", "temperature", value);
    store.update("device1", "humidity", value);
    store.update("device2", "temperature", value);

    auto device1Points = store.getDevicePoints("device1");
    EXPECT_EQ(device1Points.size(), 2u);

    auto device2Points = store.getDevicePoints("device2");
    EXPECT_EQ(device2Points.size(), 1u);
}

TEST(DataPointStoreTest, Remove) {
    DataPointStore store(100);

    DataPointValue value;
    value.pointId = "test";
    value.value = Value(1.0);
    value.timestamp = std::chrono::system_clock::now();
    value.quality = Quality::Good;

    store.update("device1", "temperature", value);
    store.update("device1", "humidity", value);

    EXPECT_EQ(store.pointCount(), 2u);

    store.remove("device1", "temperature");
    EXPECT_EQ(store.pointCount(), 1u);

    auto current = store.getCurrent("device1", "temperature");
    EXPECT_FALSE(current.has_value());
}

TEST(DataPointStoreTest, RemoveDevice) {
    DataPointStore store(100);

    DataPointValue value;
    value.pointId = "test";
    value.value = Value(1.0);
    value.timestamp = std::chrono::system_clock::now();
    value.quality = Quality::Good;

    store.update("device1", "temperature", value);
    store.update("device1", "humidity", value);
    store.update("device2", "temperature", value);

    EXPECT_EQ(store.pointCount(), 3u);

    store.removeDevice("device1");
    EXPECT_EQ(store.pointCount(), 1u);

    auto device1Points = store.getDevicePoints("device1");
    EXPECT_TRUE(device1Points.empty());
}

TEST(DataPointStoreTest, Clear) {
    DataPointStore store(100);

    DataPointValue value;
    value.pointId = "test";
    value.value = Value(1.0);
    value.timestamp = std::chrono::system_clock::now();
    value.quality = Quality::Good;

    store.update("device1", "temperature", value);
    store.update("device2", "humidity", value);

    EXPECT_EQ(store.pointCount(), 2u);

    store.clear();
    EXPECT_EQ(store.pointCount(), 0u);
}

TEST(DataPointStoreTest, MultipleUpdates) {
    DataPointStore store(100);

    // 多次更新同一数据点
    for (int i = 0; i < 50; i++) {
        DataPointValue value;
        value.pointId = "temperature";
        value.value = Value(20.0 + i * 0.1);
        value.timestamp = std::chrono::system_clock::now();
        value.quality = Quality::Good;

        store.update("device1", "temperature", value);
    }

    auto current = store.getCurrent("device1", "temperature");
    EXPECT_TRUE(current.has_value());
    // 最后一个值应该是 20.0 + 49 * 0.1 = 24.9
    double expected = 24.9;
    double actual = std::get<double>(current->value);
    EXPECT_TRUE(std::abs(actual - expected) < 0.01);
}

// ============================================================================
// Main 函数
// ============================================================================

int main() {
    return RUN_ALL_TESTS();
}

#include "gateway/test/test_framework.hpp"
#include "gateway/north/data_cache.hpp"
#include <nlohmann/json.hpp>

using namespace gateway;

// ============================================================================
// 数据缓存基础测试
// ============================================================================

TEST(DataCacheTest, DefaultConstruction) {
    DataCache cache;
    EXPECT_TRUE(cache.empty());
    EXPECT_EQ(cache.size(), 0u);
}

TEST(DataCacheTest, InitializeWithValidConfig) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.maxMemoryCacheSize = 1000;
    config.enableDiskCache = false;
    
    auto result = cache.initialize(config);
    EXPECT_TRUE(result.is_ok());
}

TEST(DataCacheTest, DoubleInitialize) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    
    cache.initialize(config);
    auto result = cache.initialize(config);
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
}

TEST(DataCacheTest, PushAndPeek) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    CachedDataMessage msg;
    msg.deviceId = "device-001";
    msg.timestamp = std::chrono::system_clock::now();
    
    DataPointValue dp;
    dp.pointId = "temperature";
    dp.value = 25.5;
    dp.timestamp = std::chrono::system_clock::now();
    msg.dataPoints.push_back(dp);
    
    auto pushResult = cache.push(msg);
    EXPECT_TRUE(pushResult.is_ok());
    EXPECT_EQ(cache.size(), 1u);
    
    auto peeked = cache.peek();
    EXPECT_TRUE(peeked.has_value());
    EXPECT_EQ(peeked->deviceId, "device-001");
    EXPECT_EQ(peeked->dataPoints.size(), 1u);
}

TEST(DataCacheTest, PushAndPop) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    CachedDataMessage msg;
    msg.deviceId = "device-001";
    msg.timestamp = std::chrono::system_clock::now();
    
    cache.push(msg);
    EXPECT_EQ(cache.size(), 1u);
    
    auto popResult = cache.pop();
    EXPECT_TRUE(popResult.is_ok());
    EXPECT_EQ(cache.size(), 0u);
    EXPECT_TRUE(cache.empty());
}

TEST(DataCacheTest, PopEmptyCache) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    auto result = cache.pop();
    EXPECT_FALSE(result.is_ok());
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
}

TEST(DataCacheTest, PeekEmptyCache) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    auto peeked = cache.peek();
    EXPECT_FALSE(peeked.has_value());
}

// ============================================================================
// 缓存容量测试
// ============================================================================

TEST(DataCacheTest, MaxMemoryCacheSize) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.maxMemoryCacheSize = 3;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    // 添加 5 条消息
    for (int i = 0; i < 5; i++) {
        CachedDataMessage msg;
        msg.deviceId = "device-" + std::to_string(i);
        msg.timestamp = std::chrono::system_clock::now();
        cache.push(msg);
    }
    
    // 应该只保留最新的 3 条
    EXPECT_EQ(cache.size(), 3u);
    
    // 第一条应该是 device-2（最旧的未被丢弃的）
    auto peeked = cache.peek();
    EXPECT_TRUE(peeked.has_value());
    EXPECT_EQ(peeked->deviceId, "device-2");
}

// ============================================================================
// 重试机制测试
// ============================================================================

TEST(DataCacheTest, MarkFailed) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.maxRetryCount = 3;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    CachedDataMessage msg;
    msg.deviceId = "device-001";
    msg.timestamp = std::chrono::system_clock::now();
    cache.push(msg);
    
    // 第一次失败
    auto result = cache.markFailed();
    EXPECT_TRUE(result.is_ok());
    
    // 消息应该被移到队列末尾
    auto peeked = cache.peek();
    EXPECT_TRUE(peeked.has_value());
    EXPECT_EQ(peeked->retryCount, 1u);
}

TEST(DataCacheTest, MaxRetryExceeded) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.maxRetryCount = 2;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    CachedDataMessage msg;
    msg.deviceId = "device-001";
    msg.timestamp = std::chrono::system_clock::now();
    cache.push(msg);
    
    // 失败 3 次（超过 maxRetryCount=2）
    cache.markFailed();  // retryCount = 1
    cache.markFailed();  // retryCount = 2
    cache.markFailed();  // retryCount = 3, 超过限制，消息被丢弃
    
    EXPECT_TRUE(cache.empty());
}

// ============================================================================
// 统计信息测试
// ============================================================================

TEST(DataCacheTest, Stats) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.maxMemoryCacheSize = 2;
    config.maxRetryCount = 1;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    // 添加 3 条消息（会丢弃 1 条）
    for (int i = 0; i < 3; i++) {
        CachedDataMessage msg;
        msg.deviceId = "device-" + std::to_string(i);
        msg.timestamp = std::chrono::system_clock::now();
        cache.push(msg);
    }
    
    auto stats = cache.stats();
    EXPECT_EQ(stats.memoryCacheCount, 2u);
    EXPECT_EQ(stats.droppedCount, 1u);
    
    // 触发重试
    cache.markFailed();
    stats = cache.stats();
    EXPECT_EQ(stats.retriedCount, 1u);
}

// ============================================================================
// 清空缓存测试
// ============================================================================

TEST(DataCacheTest, Clear) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    for (int i = 0; i < 5; i++) {
        CachedDataMessage msg;
        msg.deviceId = "device-" + std::to_string(i);
        msg.timestamp = std::chrono::system_clock::now();
        cache.push(msg);
    }
    
    EXPECT_EQ(cache.size(), 5u);
    
    auto result = cache.clear();
    EXPECT_TRUE(result.is_ok());
    EXPECT_TRUE(cache.empty());
}

// ============================================================================
// 过期消息测试
// ============================================================================

TEST(DataCacheTest, ExpiredMessageDropped) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.maxCacheAge = std::chrono::hours(1);  // 1 小时过期
    config.enableDiskCache = false;
    cache.initialize(config);
    
    // 创建一个 2 小时前的消息
    CachedDataMessage msg;
    msg.deviceId = "device-001";
    msg.timestamp = std::chrono::system_clock::now() - std::chrono::hours(2);
    
    auto result = cache.push(msg);
    EXPECT_TRUE(result.is_ok());
    
    // 过期消息应该被静默丢弃
    EXPECT_TRUE(cache.empty());
}

// ============================================================================
// 关闭测试
// ============================================================================

TEST(DataCacheTest, Shutdown) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    CachedDataMessage msg;
    msg.deviceId = "device-001";
    msg.timestamp = std::chrono::system_clock::now();
    cache.push(msg);
    
    auto result = cache.shutdown();
    EXPECT_TRUE(result.is_ok());
}

// ============================================================================
// 主函数
// ============================================================================

int main(int argc, char** argv) {
    return RUN_ALL_TESTS();
}

// ============================================================================
// 缓存和补传逻辑测试
// ============================================================================

TEST(DataCacheTest, FIFOOrder) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    // 按顺序添加消息
    for (int i = 0; i < 5; i++) {
        CachedDataMessage msg;
        msg.deviceId = "device-" + std::to_string(i);
        msg.timestamp = std::chrono::system_clock::now();
        cache.push(msg);
    }
    
    // 应该按 FIFO 顺序取出
    for (int i = 0; i < 5; i++) {
        auto peeked = cache.peek();
        EXPECT_TRUE(peeked.has_value());
        EXPECT_EQ(peeked->deviceId, "device-" + std::to_string(i));
        cache.pop();
    }
    
    EXPECT_TRUE(cache.empty());
}

TEST(DataCacheTest, RetryMovesToEnd) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.maxRetryCount = 5;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    // 添加 3 条消息
    for (int i = 0; i < 3; i++) {
        CachedDataMessage msg;
        msg.deviceId = "device-" + std::to_string(i);
        msg.timestamp = std::chrono::system_clock::now();
        cache.push(msg);
    }
    
    // 第一条消息失败
    cache.markFailed();
    
    // 现在第一条应该是 device-1
    auto peeked = cache.peek();
    EXPECT_TRUE(peeked.has_value());
    EXPECT_EQ(peeked->deviceId, "device-1");
    
    // device-0 应该在队列末尾
    cache.pop();  // 移除 device-1
    cache.pop();  // 移除 device-2
    
    peeked = cache.peek();
    EXPECT_TRUE(peeked.has_value());
    EXPECT_EQ(peeked->deviceId, "device-0");
    EXPECT_EQ(peeked->retryCount, 1u);
}

TEST(DataCacheTest, MultipleDataPointsInMessage) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    CachedDataMessage msg;
    msg.deviceId = "device-001";
    msg.timestamp = std::chrono::system_clock::now();
    
    // 添加多个数据点
    for (int i = 0; i < 10; i++) {
        DataPointValue dp;
        dp.pointId = "point-" + std::to_string(i);
        dp.value = double(i * 1.5);
        dp.timestamp = std::chrono::system_clock::now();
        dp.quality = Quality::Good;
        msg.dataPoints.push_back(dp);
    }
    
    cache.push(msg);
    
    auto peeked = cache.peek();
    EXPECT_TRUE(peeked.has_value());
    EXPECT_EQ(peeked->dataPoints.size(), 10u);
    
    // 验证数据点值
    for (int i = 0; i < 10; i++) {
        EXPECT_EQ(peeked->dataPoints[i].pointId, "point-" + std::to_string(i));
        EXPECT_DOUBLE_EQ(std::get<double>(peeked->dataPoints[i].value), i * 1.5);
    }
}

TEST(DataCacheTest, DifferentValueTypes) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    CachedDataMessage msg;
    msg.deviceId = "device-001";
    msg.timestamp = std::chrono::system_clock::now();
    
    // 添加不同类型的数据点
    DataPointValue dp1;
    dp1.pointId = "bool_point";
    dp1.value = true;
    dp1.timestamp = std::chrono::system_clock::now();
    msg.dataPoints.push_back(dp1);
    
    DataPointValue dp2;
    dp2.pointId = "int_point";
    dp2.value = int64_t(12345);
    dp2.timestamp = std::chrono::system_clock::now();
    msg.dataPoints.push_back(dp2);
    
    DataPointValue dp3;
    dp3.pointId = "double_point";
    dp3.value = 3.14159;
    dp3.timestamp = std::chrono::system_clock::now();
    msg.dataPoints.push_back(dp3);
    
    DataPointValue dp4;
    dp4.pointId = "string_point";
    dp4.value = std::string("hello");
    dp4.timestamp = std::chrono::system_clock::now();
    msg.dataPoints.push_back(dp4);
    
    cache.push(msg);
    
    auto peeked = cache.peek();
    EXPECT_TRUE(peeked.has_value());
    EXPECT_EQ(peeked->dataPoints.size(), 4u);
    
    EXPECT_TRUE(std::get<bool>(peeked->dataPoints[0].value));
    EXPECT_EQ(std::get<int64_t>(peeked->dataPoints[1].value), 12345);
    EXPECT_DOUBLE_EQ(std::get<double>(peeked->dataPoints[2].value), 3.14159);
    EXPECT_EQ(std::get<std::string>(peeked->dataPoints[3].value), "hello");
}

TEST(DataCacheTest, QualityPreserved) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    CachedDataMessage msg;
    msg.deviceId = "device-001";
    msg.timestamp = std::chrono::system_clock::now();
    
    DataPointValue dp1;
    dp1.pointId = "good_point";
    dp1.value = 1.0;
    dp1.quality = Quality::Good;
    dp1.timestamp = std::chrono::system_clock::now();
    msg.dataPoints.push_back(dp1);
    
    DataPointValue dp2;
    dp2.pointId = "bad_point";
    dp2.value = 2.0;
    dp2.quality = Quality::Bad;
    dp2.timestamp = std::chrono::system_clock::now();
    msg.dataPoints.push_back(dp2);
    
    DataPointValue dp3;
    dp3.pointId = "uncertain_point";
    dp3.value = 3.0;
    dp3.quality = Quality::Uncertain;
    dp3.timestamp = std::chrono::system_clock::now();
    msg.dataPoints.push_back(dp3);
    
    cache.push(msg);
    
    auto peeked = cache.peek();
    EXPECT_TRUE(peeked.has_value());
    EXPECT_EQ(peeked->dataPoints[0].quality, Quality::Good);
    EXPECT_EQ(peeked->dataPoints[1].quality, Quality::Bad);
    EXPECT_EQ(peeked->dataPoints[2].quality, Quality::Uncertain);
}

TEST(DataCacheTest, ConcurrentPushAndPop) {
    DataCache cache;
    cache.setSimulationMode(true);
    
    DataCacheConfig config;
    config.maxMemoryCacheSize = 1000;
    config.enableDiskCache = false;
    cache.initialize(config);
    
    // 模拟并发操作
    std::atomic<int> pushCount{0};
    std::atomic<int> popCount{0};
    
    std::thread pushThread([&]() {
        for (int i = 0; i < 100; i++) {
            CachedDataMessage msg;
            msg.deviceId = "device-" + std::to_string(i);
            msg.timestamp = std::chrono::system_clock::now();
            cache.push(msg);
            pushCount++;
        }
    });
    
    std::thread popThread([&]() {
        for (int i = 0; i < 50; i++) {
            if (!cache.empty()) {
                cache.pop();
                popCount++;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    
    pushThread.join();
    popThread.join();
    
    EXPECT_EQ(pushCount.load(), 100);
    // popCount 可能小于 50，因为有时候缓存可能为空
    EXPECT_LE(popCount.load(), 50);
}

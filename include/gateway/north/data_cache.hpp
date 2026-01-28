#pragma once

#include "gateway/model/data_point.hpp"
#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"

#include <chrono>
#include <deque>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <atomic>
#include <thread>
#include <condition_variable>

namespace gateway {

/**
 * @brief 缓存的数据消息
 */
struct CachedDataMessage {
    std::string deviceId;
    std::vector<DataPointValue> dataPoints;
    std::chrono::system_clock::time_point timestamp;
    uint32_t retryCount = 0;
    
    bool operator==(const CachedDataMessage& other) const {
        return deviceId == other.deviceId &&
               dataPoints.size() == other.dataPoints.size() &&
               retryCount == other.retryCount;
    }
};

/**
 * @brief 数据缓存配置
 */
struct DataCacheConfig {
    std::string cacheDir = "/var/lib/gateway/cache";  // 缓存目录
    size_t maxMemoryCacheSize = 10000;                // 内存缓存最大条数
    size_t maxDiskCacheSize = 100000;                 // 磁盘缓存最大条数
    std::chrono::hours maxCacheAge{24};               // 最大缓存时间（24小时）
    uint32_t maxRetryCount = 3;                       // 最大重试次数
    std::chrono::seconds flushInterval{60};           // 刷新到磁盘的间隔
    bool enableDiskCache = true;                      // 是否启用磁盘缓存
    
    bool operator==(const DataCacheConfig& other) const {
        return cacheDir == other.cacheDir &&
               maxMemoryCacheSize == other.maxMemoryCacheSize &&
               maxDiskCacheSize == other.maxDiskCacheSize &&
               maxCacheAge == other.maxCacheAge;
    }
};

/**
 * @brief 数据缓存统计信息
 */
struct DataCacheStats {
    size_t memoryCacheCount = 0;      // 内存缓存条数
    size_t diskCacheCount = 0;        // 磁盘缓存条数
    size_t totalCachedBytes = 0;      // 总缓存字节数
    size_t droppedCount = 0;          // 丢弃的消息数
    size_t retriedCount = 0;          // 重试的消息数
    std::chrono::system_clock::time_point oldestMessage;  // 最旧消息时间
};

/**
 * @brief 数据缓存管理器接口
 * 
 * 需求: 4.4 - WHEN 北向网络连接中断 THEN Gateway SHALL 将数据缓存到本地存储，待连接恢复后自动补传
 * 需求: 4.5 - WHILE 网络连接中断期间 THEN Gateway SHALL 缓存至少 24 小时的设备数据
 */
class IDataCache {
public:
    virtual ~IDataCache() = default;
    
    /// 初始化缓存
    virtual Result<void, GatewayError> initialize(const DataCacheConfig& config) = 0;
    
    /// 关闭缓存
    virtual Result<void, GatewayError> shutdown() = 0;
    
    /// 添加数据到缓存
    virtual Result<void, GatewayError> push(const CachedDataMessage& message) = 0;
    
    /// 获取下一条待发送的数据（不移除）
    virtual std::optional<CachedDataMessage> peek() = 0;
    
    /// 移除已成功发送的数据
    virtual Result<void, GatewayError> pop() = 0;
    
    /// 标记当前消息发送失败，增加重试计数
    virtual Result<void, GatewayError> markFailed() = 0;
    
    /// 获取缓存中的消息数量
    virtual size_t size() const = 0;
    
    /// 检查缓存是否为空
    virtual bool empty() const = 0;
    
    /// 清空缓存
    virtual Result<void, GatewayError> clear() = 0;
    
    /// 获取缓存统计信息
    virtual DataCacheStats stats() const = 0;
    
    /// 将内存缓存刷新到磁盘
    virtual Result<void, GatewayError> flush() = 0;
    
    /// 从磁盘恢复缓存
    virtual Result<size_t, GatewayError> restore() = 0;
};

/**
 * @brief 数据缓存管理器实现
 */
class DataCache : public IDataCache {
public:
    DataCache();
    ~DataCache() override;
    
    // IDataCache 接口实现
    Result<void, GatewayError> initialize(const DataCacheConfig& config) override;
    Result<void, GatewayError> shutdown() override;
    Result<void, GatewayError> push(const CachedDataMessage& message) override;
    std::optional<CachedDataMessage> peek() override;
    Result<void, GatewayError> pop() override;
    Result<void, GatewayError> markFailed() override;
    size_t size() const override;
    bool empty() const override;
    Result<void, GatewayError> clear() override;
    DataCacheStats stats() const override;
    Result<void, GatewayError> flush() override;
    Result<size_t, GatewayError> restore() override;
    
    // 测试辅助功能
    void setSimulationMode(bool enabled) { simulationMode_ = enabled; }
    const DataCacheConfig& config() const { return config_; }

private:
    // 内部方法
    void cleanupExpiredMessages();
    std::string serializeMessage(const CachedDataMessage& message) const;
    std::optional<CachedDataMessage> deserializeMessage(const std::string& data) const;
    std::string getCacheFilePath() const;
    void flushLoop();
    void startFlushThread();
    void stopFlushThread();
    
    // 配置
    DataCacheConfig config_;
    bool initialized_ = false;
    
    // 内存缓存
    std::deque<CachedDataMessage> memoryCache_;
    mutable std::mutex cacheMutex_;
    
    // 统计信息
    mutable std::mutex statsMutex_;
    size_t droppedCount_ = 0;
    size_t retriedCount_ = 0;
    
    // 后台刷新线程
    std::atomic<bool> stopFlush_{false};
    std::thread flushThread_;
    std::condition_variable flushCv_;
    std::mutex flushMutex_;
    
    // 模拟模式
    bool simulationMode_ = true;
};

} // namespace gateway

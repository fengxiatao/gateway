#pragma once

#include "gateway/model/data_point.hpp"
#include "gateway/model/data_types.hpp"
#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"

#include <chrono>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace gateway {

/**
 * @brief 数据点键，用于唯一标识一个数据点
 */
struct DataPointKey {
    std::string deviceId;
    std::string pointId;

    bool operator==(const DataPointKey& other) const {
        return deviceId == other.deviceId && pointId == other.pointId;
    }
};

/**
 * @brief DataPointKey 的哈希函数
 */
struct DataPointKeyHash {
    std::size_t operator()(const DataPointKey& key) const {
        std::size_t h1 = std::hash<std::string>{}(key.deviceId);
        std::size_t h2 = std::hash<std::string>{}(key.pointId);
        return h1 ^ (h2 << 1);
    }
};

/**
 * @brief 历史数据环形缓冲区
 * 用于存储指定数量的历史数据点值
 */
class RingBuffer {
public:
    explicit RingBuffer(size_t maxSize = 1000);

    /// 添加数据点值
    void push(const DataPointValue& value);

    /// 获取最新值
    std::optional<DataPointValue> latest() const;

    /// 获取指定时间范围内的历史值
    std::vector<DataPointValue> getHistory(std::chrono::seconds duration) const;

    /// 获取所有历史值
    std::vector<DataPointValue> getAll() const;

    /// 获取缓冲区大小
    size_t size() const;

    /// 检查缓冲区是否为空
    bool empty() const;

    /// 清空缓冲区
    void clear();

    /// 获取最大容量
    size_t capacity() const { return maxSize_; }

private:
    size_t maxSize_;
    std::deque<DataPointValue> data_;
    mutable std::mutex mutex_;
};

/**
 * @brief 数据变化回调类型
 */
using DataChangeCallback = std::function<void(const std::string& deviceId,
                                               const std::string& pointId,
                                               const DataPointValue& value)>;

/**
 * @brief 订阅 ID 类型
 */
using SubscriptionId = uint64_t;

/**
 * @brief 数据点存储接口
 */
class IDataPointStore {
public:
    virtual ~IDataPointStore() = default;

    /// 更新数据点值
    virtual void update(const std::string& deviceId, const std::string& pointId,
                        const DataPointValue& value) = 0;

    /// 获取当前值
    virtual std::optional<DataPointValue> getCurrent(const std::string& deviceId,
                                                      const std::string& pointId) = 0;

    /// 获取历史值
    virtual std::vector<DataPointValue> getHistory(const std::string& deviceId,
                                                    const std::string& pointId,
                                                    std::chrono::seconds duration) = 0;

    /// 订阅数据变化（针对特定数据点）
    virtual SubscriptionId subscribe(const std::string& deviceId,
                                      const std::string& pointId,
                                      DataChangeCallback callback) = 0;

    /// 订阅所有数据变化
    virtual SubscriptionId subscribeAll(DataChangeCallback callback) = 0;

    /// 取消订阅
    virtual void unsubscribe(SubscriptionId id) = 0;
};

/**
 * @brief 数据点存储实现
 * 内存中的数据点值存储，支持历史数据环形缓冲区和数据变化订阅
 */
class DataPointStore : public IDataPointStore {
public:
    /**
     * @brief 构造函数
     * @param historySize 每个数据点的历史数据最大数量
     */
    explicit DataPointStore(size_t historySize = 1000);

    ~DataPointStore() override = default;

    // ========================================================================
    // IDataPointStore 接口实现
    // ========================================================================

    void update(const std::string& deviceId, const std::string& pointId,
                const DataPointValue& value) override;

    std::optional<DataPointValue> getCurrent(const std::string& deviceId,
                                              const std::string& pointId) override;

    std::vector<DataPointValue> getHistory(const std::string& deviceId,
                                            const std::string& pointId,
                                            std::chrono::seconds duration) override;

    SubscriptionId subscribe(const std::string& deviceId, const std::string& pointId,
                              DataChangeCallback callback) override;

    SubscriptionId subscribeAll(DataChangeCallback callback) override;

    void unsubscribe(SubscriptionId id) override;

    // ========================================================================
    // 扩展功能
    // ========================================================================

    /// 获取所有数据点的当前值
    std::vector<std::pair<DataPointKey, DataPointValue>> getAllCurrent() const;

    /// 获取指定设备的所有数据点当前值
    std::vector<std::pair<std::string, DataPointValue>>
    getDevicePoints(const std::string& deviceId) const;

    /// 删除指定数据点的所有数据
    void remove(const std::string& deviceId, const std::string& pointId);

    /// 删除指定设备的所有数据点
    void removeDevice(const std::string& deviceId);

    /// 清空所有数据
    void clear();

    /// 获取数据点数量
    size_t pointCount() const;

    /// 设置历史数据大小
    void setHistorySize(size_t size);

    /// 获取历史数据大小
    size_t getHistorySize() const { return historySize_; }

private:
    size_t historySize_;

    // 数据存储：key -> RingBuffer
    std::unordered_map<DataPointKey, RingBuffer, DataPointKeyHash> dataStore_;

    // 订阅管理
    struct Subscription {
        SubscriptionId id;
        std::optional<DataPointKey> key;  // nullopt 表示订阅所有
        DataChangeCallback callback;
    };

    std::vector<Subscription> subscriptions_;
    SubscriptionId nextSubscriptionId_ = 1;

    mutable std::mutex dataMutex_;
    mutable std::mutex subscriptionMutex_;

    RingBuffer& getOrCreateBuffer(const DataPointKey& key);
    void notifySubscribers(const std::string& deviceId, const std::string& pointId,
                           const DataPointValue& value);
};

}  // namespace gateway

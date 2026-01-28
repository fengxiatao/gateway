#include "gateway/store/data_point_store.hpp"
#include <algorithm>

namespace gateway {

// ============================================================================
// RingBuffer 实现
// ============================================================================

RingBuffer::RingBuffer(size_t maxSize) : maxSize_(maxSize) {}

void RingBuffer::push(const DataPointValue& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    data_.push_back(value);
    while (data_.size() > maxSize_) {
        data_.pop_front();
    }
}

std::optional<DataPointValue> RingBuffer::latest() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (data_.empty()) {
        return std::nullopt;
    }
    return data_.back();
}

std::vector<DataPointValue> RingBuffer::getHistory(std::chrono::seconds duration) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<DataPointValue> result;

    if (data_.empty()) {
        return result;
    }

    auto now = std::chrono::system_clock::now();
    auto cutoff = now - duration;

    for (const auto& value : data_) {
        if (value.timestamp >= cutoff) {
            result.push_back(value);
        }
    }

    return result;
}

std::vector<DataPointValue> RingBuffer::getAll() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::vector<DataPointValue>(data_.begin(), data_.end());
}

size_t RingBuffer::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.size();
}

bool RingBuffer::empty() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.empty();
}

void RingBuffer::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    data_.clear();
}

// ============================================================================
// DataPointStore 实现
// ============================================================================

DataPointStore::DataPointStore(size_t historySize) : historySize_(historySize) {}

RingBuffer& DataPointStore::getOrCreateBuffer(const DataPointKey& key) {
    auto it = dataStore_.find(key);
    if (it == dataStore_.end()) {
        auto [newIt, inserted] = dataStore_.emplace(
            std::piecewise_construct, std::forward_as_tuple(key),
            std::forward_as_tuple(historySize_));
        return newIt->second;
    }
    return it->second;
}

void DataPointStore::update(const std::string& deviceId, const std::string& pointId,
                            const DataPointValue& value) {
    {
        std::lock_guard<std::mutex> lock(dataMutex_);
        DataPointKey key{deviceId, pointId};
        auto& buffer = getOrCreateBuffer(key);
        buffer.push(value);
    }

    // 通知订阅者（在锁外执行，避免死锁）
    notifySubscribers(deviceId, pointId, value);
}

std::optional<DataPointValue> DataPointStore::getCurrent(const std::string& deviceId,
                                                          const std::string& pointId) {
    std::lock_guard<std::mutex> lock(dataMutex_);
    DataPointKey key{deviceId, pointId};

    auto it = dataStore_.find(key);
    if (it == dataStore_.end()) {
        return std::nullopt;
    }

    return it->second.latest();
}

std::vector<DataPointValue> DataPointStore::getHistory(const std::string& deviceId,
                                                        const std::string& pointId,
                                                        std::chrono::seconds duration) {
    std::lock_guard<std::mutex> lock(dataMutex_);
    DataPointKey key{deviceId, pointId};

    auto it = dataStore_.find(key);
    if (it == dataStore_.end()) {
        return {};
    }

    return it->second.getHistory(duration);
}

SubscriptionId DataPointStore::subscribe(const std::string& deviceId,
                                          const std::string& pointId,
                                          DataChangeCallback callback) {
    std::lock_guard<std::mutex> lock(subscriptionMutex_);

    Subscription sub;
    sub.id = nextSubscriptionId_++;
    sub.key = DataPointKey{deviceId, pointId};
    sub.callback = std::move(callback);

    subscriptions_.push_back(std::move(sub));

    return sub.id;
}

SubscriptionId DataPointStore::subscribeAll(DataChangeCallback callback) {
    std::lock_guard<std::mutex> lock(subscriptionMutex_);

    Subscription sub;
    sub.id = nextSubscriptionId_++;
    sub.key = std::nullopt;  // 订阅所有
    sub.callback = std::move(callback);

    subscriptions_.push_back(std::move(sub));

    return sub.id;
}

void DataPointStore::unsubscribe(SubscriptionId id) {
    std::lock_guard<std::mutex> lock(subscriptionMutex_);

    subscriptions_.erase(
        std::remove_if(subscriptions_.begin(), subscriptions_.end(),
                       [id](const Subscription& sub) { return sub.id == id; }),
        subscriptions_.end());
}

void DataPointStore::notifySubscribers(const std::string& deviceId,
                                        const std::string& pointId,
                                        const DataPointValue& value) {
    std::vector<DataChangeCallback> callbacksToInvoke;

    {
        std::lock_guard<std::mutex> lock(subscriptionMutex_);
        DataPointKey key{deviceId, pointId};

        for (const auto& sub : subscriptions_) {
            // 订阅所有或者匹配特定数据点
            if (!sub.key.has_value() || sub.key.value() == key) {
                callbacksToInvoke.push_back(sub.callback);
            }
        }
    }

    // 在锁外调用回调
    for (const auto& callback : callbacksToInvoke) {
        if (callback) {
            callback(deviceId, pointId, value);
        }
    }
}

std::vector<std::pair<DataPointKey, DataPointValue>> DataPointStore::getAllCurrent() const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    std::vector<std::pair<DataPointKey, DataPointValue>> result;

    for (const auto& [key, buffer] : dataStore_) {
        auto latest = buffer.latest();
        if (latest.has_value()) {
            result.emplace_back(key, latest.value());
        }
    }

    return result;
}

std::vector<std::pair<std::string, DataPointValue>>
DataPointStore::getDevicePoints(const std::string& deviceId) const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    std::vector<std::pair<std::string, DataPointValue>> result;

    for (const auto& [key, buffer] : dataStore_) {
        if (key.deviceId == deviceId) {
            auto latest = buffer.latest();
            if (latest.has_value()) {
                result.emplace_back(key.pointId, latest.value());
            }
        }
    }

    return result;
}

void DataPointStore::remove(const std::string& deviceId, const std::string& pointId) {
    std::lock_guard<std::mutex> lock(dataMutex_);
    DataPointKey key{deviceId, pointId};
    dataStore_.erase(key);
}

void DataPointStore::removeDevice(const std::string& deviceId) {
    std::lock_guard<std::mutex> lock(dataMutex_);

    for (auto it = dataStore_.begin(); it != dataStore_.end();) {
        if (it->first.deviceId == deviceId) {
            it = dataStore_.erase(it);
        } else {
            ++it;
        }
    }
}

void DataPointStore::clear() {
    std::lock_guard<std::mutex> lock(dataMutex_);
    dataStore_.clear();
}

size_t DataPointStore::pointCount() const {
    std::lock_guard<std::mutex> lock(dataMutex_);
    return dataStore_.size();
}

void DataPointStore::setHistorySize(size_t size) {
    std::lock_guard<std::mutex> lock(dataMutex_);
    historySize_ = size;
    // 注意：已存在的缓冲区不会自动调整大小
}

}  // namespace gateway

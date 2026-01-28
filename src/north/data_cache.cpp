#include "gateway/north/data_cache.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>

namespace gateway {

DataCache::DataCache() = default;

DataCache::~DataCache() {
    if (initialized_) {
        shutdown();
    }
}

Result<void, GatewayError> DataCache::initialize(const DataCacheConfig& config) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    if (initialized_) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Data cache already initialized"));
    }
    
    config_ = config;
    
    // 创建缓存目录（如果启用磁盘缓存）
    if (config_.enableDiskCache && !simulationMode_) {
        try {
            std::filesystem::create_directories(config_.cacheDir);
        } catch (const std::filesystem::filesystem_error& e) {
            return Result<void, GatewayError>::err(
                GatewayError::ioError("Failed to create cache directory: " + 
                                       std::string(e.what())));
        }
    }
    
    initialized_ = true;
    
    // 启动后台刷新线程
    if (config_.enableDiskCache) {
        startFlushThread();
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> DataCache::shutdown() {
    if (!initialized_) {
        return Result<void, GatewayError>::ok();
    }
    
    // 停止后台刷新线程
    stopFlushThread();
    
    // 刷新剩余数据到磁盘
    if (config_.enableDiskCache && !simulationMode_) {
        flush();
    }
    
    std::lock_guard<std::mutex> lock(cacheMutex_);
    initialized_ = false;
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> DataCache::push(const CachedDataMessage& message) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    if (!initialized_) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Data cache not initialized"));
    }
    
    // 检查消息是否过期
    auto now = std::chrono::system_clock::now();
    auto age = std::chrono::duration_cast<std::chrono::hours>(now - message.timestamp);
    if (age > config_.maxCacheAge) {
        std::lock_guard<std::mutex> statsLock(statsMutex_);
        droppedCount_++;
        return Result<void, GatewayError>::ok();  // 静默丢弃过期消息
    }
    
    // 检查内存缓存是否已满
    if (memoryCache_.size() >= config_.maxMemoryCacheSize) {
        // 丢弃最旧的消息
        memoryCache_.pop_front();
        std::lock_guard<std::mutex> statsLock(statsMutex_);
        droppedCount_++;
    }
    
    memoryCache_.push_back(message);
    
    return Result<void, GatewayError>::ok();
}

std::optional<CachedDataMessage> DataCache::peek() {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    if (!initialized_ || memoryCache_.empty()) {
        return std::nullopt;
    }
    
    // 清理过期消息
    cleanupExpiredMessages();
    
    if (memoryCache_.empty()) {
        return std::nullopt;
    }
    
    return memoryCache_.front();
}

Result<void, GatewayError> DataCache::pop() {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    if (!initialized_) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Data cache not initialized"));
    }
    
    if (memoryCache_.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Cache is empty"));
    }
    
    memoryCache_.pop_front();
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> DataCache::markFailed() {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    if (!initialized_) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Data cache not initialized"));
    }
    
    if (memoryCache_.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Cache is empty"));
    }
    
    auto& front = memoryCache_.front();
    front.retryCount++;
    
    {
        std::lock_guard<std::mutex> statsLock(statsMutex_);
        retriedCount_++;
    }
    
    // 如果超过最大重试次数，移除消息
    if (front.retryCount > config_.maxRetryCount) {
        memoryCache_.pop_front();
        std::lock_guard<std::mutex> statsLock(statsMutex_);
        droppedCount_++;
    } else {
        // 将消息移到队列末尾，稍后重试
        auto msg = std::move(memoryCache_.front());
        memoryCache_.pop_front();
        memoryCache_.push_back(std::move(msg));
    }
    
    return Result<void, GatewayError>::ok();
}

size_t DataCache::size() const {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    return memoryCache_.size();
}

bool DataCache::empty() const {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    return memoryCache_.empty();
}

Result<void, GatewayError> DataCache::clear() {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    
    memoryCache_.clear();
    
    // 清除磁盘缓存
    if (config_.enableDiskCache && !simulationMode_) {
        try {
            std::filesystem::remove(getCacheFilePath());
        } catch (const std::filesystem::filesystem_error&) {
            // 忽略删除失败
        }
    }
    
    return Result<void, GatewayError>::ok();
}

DataCacheStats DataCache::stats() const {
    DataCacheStats s;
    
    {
        std::lock_guard<std::mutex> lock(cacheMutex_);
        s.memoryCacheCount = memoryCache_.size();
        
        if (!memoryCache_.empty()) {
            s.oldestMessage = memoryCache_.front().timestamp;
        }
    }
    
    {
        std::lock_guard<std::mutex> statsLock(statsMutex_);
        s.droppedCount = droppedCount_;
        s.retriedCount = retriedCount_;
    }
    
    return s;
}


Result<void, GatewayError> DataCache::flush() {
    if (!config_.enableDiskCache || simulationMode_) {
        return Result<void, GatewayError>::ok();
    }
    
    std::vector<CachedDataMessage> messagesToFlush;
    
    {
        std::lock_guard<std::mutex> lock(cacheMutex_);
        messagesToFlush.assign(memoryCache_.begin(), memoryCache_.end());
    }
    
    if (messagesToFlush.empty()) {
        return Result<void, GatewayError>::ok();
    }
    
    try {
        std::string filePath = getCacheFilePath();
        std::ofstream file(filePath, std::ios::binary | std::ios::trunc);
        
        if (!file.is_open()) {
            return Result<void, GatewayError>::err(
                GatewayError::ioError("Failed to open cache file for writing"));
        }
        
        nlohmann::json jsonArray = nlohmann::json::array();
        
        for (const auto& msg : messagesToFlush) {
            jsonArray.push_back(nlohmann::json::parse(serializeMessage(msg)));
        }
        
        file << jsonArray.dump();
        file.close();
        
    } catch (const std::exception& e) {
        return Result<void, GatewayError>::err(
            GatewayError::ioError("Failed to flush cache: " + std::string(e.what())));
    }
    
    return Result<void, GatewayError>::ok();
}

Result<size_t, GatewayError> DataCache::restore() {
    if (!config_.enableDiskCache || simulationMode_) {
        return Result<size_t, GatewayError>::ok(0);
    }
    
    std::string filePath = getCacheFilePath();
    
    if (!std::filesystem::exists(filePath)) {
        return Result<size_t, GatewayError>::ok(0);
    }
    
    try {
        std::ifstream file(filePath, std::ios::binary);
        
        if (!file.is_open()) {
            return Result<size_t, GatewayError>::err(
                GatewayError::ioError("Failed to open cache file for reading"));
        }
        
        std::stringstream buffer;
        buffer << file.rdbuf();
        file.close();
        
        auto jsonArray = nlohmann::json::parse(buffer.str());
        
        size_t restoredCount = 0;
        
        std::lock_guard<std::mutex> lock(cacheMutex_);
        
        for (const auto& jsonMsg : jsonArray) {
            auto msg = deserializeMessage(jsonMsg.dump());
            if (msg.has_value()) {
                // 检查消息是否过期
                auto now = std::chrono::system_clock::now();
                auto age = std::chrono::duration_cast<std::chrono::hours>(
                    now - msg->timestamp);
                
                if (age <= config_.maxCacheAge) {
                    memoryCache_.push_back(msg.value());
                    restoredCount++;
                }
            }
        }
        
        return Result<size_t, GatewayError>::ok(restoredCount);
        
    } catch (const std::exception& e) {
        return Result<size_t, GatewayError>::err(
            GatewayError::ioError("Failed to restore cache: " + std::string(e.what())));
    }
}

void DataCache::cleanupExpiredMessages() {
    auto now = std::chrono::system_clock::now();
    
    while (!memoryCache_.empty()) {
        auto age = std::chrono::duration_cast<std::chrono::hours>(
            now - memoryCache_.front().timestamp);
        
        if (age > config_.maxCacheAge) {
            memoryCache_.pop_front();
            std::lock_guard<std::mutex> statsLock(statsMutex_);
            droppedCount_++;
        } else {
            break;  // 消息按时间顺序排列，后面的消息更新
        }
    }
}

std::string DataCache::serializeMessage(const CachedDataMessage& message) const {
    nlohmann::json json;
    json["device_id"] = message.deviceId;
    json["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
        message.timestamp.time_since_epoch()).count();
    json["retry_count"] = message.retryCount;
    
    nlohmann::json pointsArray = nlohmann::json::array();
    for (const auto& dp : message.dataPoints) {
        nlohmann::json pointJson;
        pointJson["point_id"] = dp.pointId;
        pointJson["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
            dp.timestamp.time_since_epoch()).count();
        pointJson["quality"] = static_cast<int>(dp.quality);
        
        std::visit([&pointJson](auto&& v) {
            pointJson["value"] = v;
        }, dp.value);
        
        pointsArray.push_back(pointJson);
    }
    json["data_points"] = pointsArray;
    
    return json.dump();
}

std::optional<CachedDataMessage> DataCache::deserializeMessage(const std::string& data) const {
    try {
        auto json = nlohmann::json::parse(data);
        
        CachedDataMessage msg;
        msg.deviceId = json.value("device_id", "");
        msg.retryCount = json.value("retry_count", 0u);
        
        int64_t timestampMs = json.value("timestamp", 0);
        msg.timestamp = std::chrono::system_clock::time_point(
            std::chrono::milliseconds(timestampMs));
        
        if (json.contains("data_points") && json["data_points"].is_array()) {
            for (const auto& pointJson : json["data_points"]) {
                DataPointValue dp;
                dp.pointId = pointJson.value("point_id", "");
                dp.quality = static_cast<Quality>(pointJson.value("quality", 0));
                
                int64_t dpTimestampMs = pointJson.value("timestamp", 0);
                dp.timestamp = std::chrono::system_clock::time_point(
                    std::chrono::milliseconds(dpTimestampMs));
                
                if (pointJson.contains("value")) {
                    const auto& valueJson = pointJson["value"];
                    if (valueJson.is_boolean()) {
                        dp.value = valueJson.get<bool>();
                    } else if (valueJson.is_number_integer()) {
                        dp.value = valueJson.get<int64_t>();
                    } else if (valueJson.is_number_float()) {
                        dp.value = valueJson.get<double>();
                    } else if (valueJson.is_string()) {
                        dp.value = valueJson.get<std::string>();
                    }
                }
                
                msg.dataPoints.push_back(dp);
            }
        }
        
        return msg;
        
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
}

std::string DataCache::getCacheFilePath() const {
    return config_.cacheDir + "/data_cache.json";
}

void DataCache::flushLoop() {
    while (!stopFlush_) {
        std::unique_lock<std::mutex> lock(flushMutex_);
        flushCv_.wait_for(lock, config_.flushInterval,
                          [this] { return stopFlush_.load(); });
        
        if (stopFlush_) {
            break;
        }
        
        flush();
    }
}

void DataCache::startFlushThread() {
    stopFlush_ = false;
    flushThread_ = std::thread(&DataCache::flushLoop, this);
}

void DataCache::stopFlushThread() {
    stopFlush_ = true;
    flushCv_.notify_all();
    
    if (flushThread_.joinable()) {
        flushThread_.join();
    }
}

} // namespace gateway

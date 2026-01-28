#include "gateway/device/device_manager.hpp"
#include "gateway/core/logger.hpp"

#include <algorithm>
#include <chrono>

namespace gateway {

DeviceManager::DeviceManager(
    std::shared_ptr<ITemplateManager> templateManager,
    std::shared_ptr<IDataPointStore> dataStore,
    uint32_t offlineThresholdMs,
    uint32_t maxRetryCount)
    : templateManager_(std::move(templateManager))
    , dataStore_(std::move(dataStore))
    , offlineThresholdMs_(offlineThresholdMs)
    , maxRetryCount_(maxRetryCount)
{
}

DeviceManager::~DeviceManager() {
    stopCollection();
}

Result<void, GatewayError> DeviceManager::addDevice(
    const DeviceId& id, 
    const std::string& name,
    const TemplateId& templateId)
{
    // 验证模板存在
    auto tmpl = templateManager_->getTemplate(templateId);
    if (!tmpl) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Template not found: " + templateId));
    }
    
    std::lock_guard<std::mutex> lock(deviceMutex_);
    
    // 检查设备是否已存在
    if (devices_.find(id) != devices_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Device already exists: " + id));
    }
    
    // 创建设备实例
    auto device = std::make_shared<DeviceInstance>();
    device->id = id;
    device->name = name;
    device->templateId = templateId;
    device->status = DeviceStatus::Unknown;
    device->createdAt = std::chrono::system_clock::now();
    device->lastSeen = device->createdAt;
    device->failureCount = 0;
    
    devices_[id] = device;
    
    // 如果采集正在运行，调度新设备的采集任务
    if (collectionRunning_) {
        scheduleCollectionTasks(id);
    }
    
    LOG_INFO("Device added: " + id + " (template: " + templateId + ")");
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> DeviceManager::removeDevice(const DeviceId& id) {
    {
        std::lock_guard<std::mutex> lock(deviceMutex_);
        
        auto it = devices_.find(id);
        if (it == devices_.end()) {
            return Result<void, GatewayError>::err(
                GatewayError::configError("Device not found: " + id));
        }
        
        devices_.erase(it);
    }
    
    // 移除采集任务
    removeCollectionTasks(id);
    
    // 移除协议驱动
    {
        std::lock_guard<std::mutex> lock(driverMutex_);
        auto driverIt = drivers_.find(id);
        if (driverIt != drivers_.end()) {
            if (driverIt->second && driverIt->second->isConnected()) {
                driverIt->second->disconnect();
            }
            drivers_.erase(driverIt);
        }
    }
    
    // 移除数据点存储中的数据
    dataStore_->removeDevice(id);
    
    LOG_INFO("Device removed: " + id);
    
    return Result<void, GatewayError>::ok();
}

std::shared_ptr<DeviceInstance> DeviceManager::getDevice(const DeviceId& id) {
    std::lock_guard<std::mutex> lock(deviceMutex_);
    
    auto it = devices_.find(id);
    if (it != devices_.end()) {
        return it->second;
    }
    return nullptr;
}

std::vector<std::shared_ptr<DeviceInstance>> DeviceManager::getAllDevices() {
    std::lock_guard<std::mutex> lock(deviceMutex_);
    
    std::vector<std::shared_ptr<DeviceInstance>> result;
    result.reserve(devices_.size());
    
    for (const auto& [id, device] : devices_) {
        result.push_back(device);
    }
    
    return result;
}

std::vector<std::shared_ptr<DeviceInstance>> DeviceManager::getDevicesByTemplate(
    const TemplateId& templateId)
{
    std::lock_guard<std::mutex> lock(deviceMutex_);
    
    std::vector<std::shared_ptr<DeviceInstance>> result;
    
    for (const auto& [id, device] : devices_) {
        if (device->templateId == templateId) {
            result.push_back(device);
        }
    }
    
    return result;
}

bool DeviceManager::hasDevice(const DeviceId& id) const {
    std::lock_guard<std::mutex> lock(deviceMutex_);
    return devices_.find(id) != devices_.end();
}

size_t DeviceManager::deviceCount() const {
    std::lock_guard<std::mutex> lock(deviceMutex_);
    return devices_.size();
}

DeviceStatus DeviceManager::getDeviceStatus(const DeviceId& id) {
    std::lock_guard<std::mutex> lock(deviceMutex_);
    
    auto it = devices_.find(id);
    if (it != devices_.end()) {
        return it->second->status;
    }
    return DeviceStatus::Unknown;
}

void DeviceManager::updateDeviceStatus(const DeviceId& id, DeviceStatus status) {
    DeviceStatus oldStatus;
    
    {
        std::lock_guard<std::mutex> lock(deviceMutex_);
        
        auto it = devices_.find(id);
        if (it == devices_.end()) {
            return;
        }
        
        oldStatus = it->second->status;
        if (oldStatus == status) {
            return;  // 状态未变化
        }
        
        it->second->status = status;
    }
    
    // 通知状态变化
    notifyStatusChange(id, oldStatus, status);
}


uint64_t DeviceManager::subscribeStatusChange(DeviceStatusCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    
    uint64_t id = nextCallbackId_++;
    statusCallbacks_[id] = std::move(callback);
    
    return id;
}

void DeviceManager::unsubscribeStatusChange(uint64_t subscriptionId) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    statusCallbacks_.erase(subscriptionId);
}

Result<void, GatewayError> DeviceManager::startCollection() {
    if (collectionRunning_) {
        return Result<void, GatewayError>::ok();  // 已经在运行
    }
    
    stopRequested_ = false;
    collectionRunning_ = true;
    
    // 为所有设备调度采集任务
    {
        std::lock_guard<std::mutex> lock(deviceMutex_);
        for (const auto& [id, device] : devices_) {
            scheduleCollectionTasks(id);
        }
    }
    
    // 启动采集线程
    collectionThread_ = std::thread(&DeviceManager::collectionThreadFunc, this);
    
    LOG_INFO("Data collection started");
    
    return Result<void, GatewayError>::ok();
}

void DeviceManager::stopCollection() {
    if (!collectionRunning_) {
        return;
    }
    
    stopRequested_ = true;
    collectionRunning_ = false;
    
    // 唤醒采集线程
    taskCondition_.notify_all();
    
    // 等待线程结束
    if (collectionThread_.joinable()) {
        collectionThread_.join();
    }
    
    // 清空任务队列
    {
        std::lock_guard<std::mutex> lock(taskMutex_);
        collectionTasks_.clear();
    }
    
    LOG_INFO("Data collection stopped");
}

bool DeviceManager::isCollectionRunning() const {
    return collectionRunning_;
}

Result<std::vector<DataPointValue>, GatewayError> DeviceManager::collectDevice(
    const DeviceId& deviceId)
{
    // 获取设备
    auto device = getDevice(deviceId);
    if (!device) {
        return Result<std::vector<DataPointValue>, GatewayError>::err(
            GatewayError::configError("Device not found: " + deviceId));
    }
    
    // 获取模板
    auto tmpl = templateManager_->getTemplate(device->templateId);
    if (!tmpl) {
        return Result<std::vector<DataPointValue>, GatewayError>::err(
            GatewayError::configError("Template not found: " + device->templateId));
    }
    
    // 获取或创建协议驱动
    auto driver = getOrCreateDriver(deviceId);
    if (!driver) {
        return Result<std::vector<DataPointValue>, GatewayError>::err(
            GatewayError::protocolError("Unknown", "Failed to create protocol driver"));
    }
    
    // 如果未连接，尝试连接
    if (!driver->isConnected()) {
        ConnectionConfig config;
        config.protocol = tmpl->protocol;
        config.timeoutMs = 3000;
        config.retryCount = maxRetryCount_;
        
        auto connectResult = driver->connect(config);
        if (!connectResult) {
            handleCommunicationFailure(deviceId, connectResult.error().message());
            return Result<std::vector<DataPointValue>, GatewayError>::err(
                std::move(connectResult).error());
        }
    }
    
    // 读取所有数据点
    auto readResult = driver->readPoints(tmpl->dataPoints);
    if (!readResult) {
        handleCommunicationFailure(deviceId, readResult.error().message());
        return Result<std::vector<DataPointValue>, GatewayError>::err(
            std::move(readResult).error());
    }
    
    // 通信成功
    handleCommunicationSuccess(deviceId);
    
    // 存储数据点值
    auto& values = readResult.value();
    for (const auto& value : values) {
        dataStore_->update(deviceId, value.pointId, value);
    }
    
    return Result<std::vector<DataPointValue>, GatewayError>::ok(std::move(values));
}

Result<void, GatewayError> DeviceManager::writeDataPoint(
    const DeviceId& deviceId,
    const std::string& pointId,
    const Value& value)
{
    // 获取设备
    auto device = getDevice(deviceId);
    if (!device) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Device not found: " + deviceId));
    }
    
    // 获取模板
    auto tmpl = templateManager_->getTemplate(device->templateId);
    if (!tmpl) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Template not found: " + device->templateId));
    }
    
    // 查找数据点定义
    const DataPointDef* pointDef = tmpl->findDataPoint(pointId);
    if (!pointDef) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Data point not found: " + pointId));
    }
    
    // 检查访问模式
    if (pointDef->access == AccessMode::Read) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Data point is read-only: " + pointId));
    }
    
    // 获取或创建协议驱动
    auto driver = getOrCreateDriver(deviceId);
    if (!driver) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("Unknown", "Failed to create protocol driver"));
    }
    
    // 如果未连接，尝试连接
    if (!driver->isConnected()) {
        ConnectionConfig config;
        config.protocol = tmpl->protocol;
        config.timeoutMs = 3000;
        config.retryCount = maxRetryCount_;
        
        auto connectResult = driver->connect(config);
        if (!connectResult) {
            handleCommunicationFailure(deviceId, connectResult.error().message());
            return Result<void, GatewayError>::err(std::move(connectResult).error());
        }
    }
    
    // 写入数据点
    auto writeResult = driver->writePoint(*pointDef, value);
    if (!writeResult) {
        handleCommunicationFailure(deviceId, writeResult.error().message());
        return writeResult;
    }
    
    // 通信成功
    handleCommunicationSuccess(deviceId);
    
    return Result<void, GatewayError>::ok();
}

void DeviceManager::setOfflineThreshold(uint32_t thresholdMs) {
    offlineThresholdMs_ = thresholdMs;
}

uint32_t DeviceManager::getOfflineThreshold() const {
    return offlineThresholdMs_;
}

void DeviceManager::setMaxRetryCount(uint32_t count) {
    maxRetryCount_ = count;
}

uint32_t DeviceManager::getMaxRetryCount() const {
    return maxRetryCount_;
}

size_t DeviceManager::onlineDeviceCount() const {
    std::lock_guard<std::mutex> lock(deviceMutex_);
    
    size_t count = 0;
    for (const auto& [id, device] : devices_) {
        if (device->status == DeviceStatus::Online) {
            ++count;
        }
    }
    return count;
}

size_t DeviceManager::offlineDeviceCount() const {
    std::lock_guard<std::mutex> lock(deviceMutex_);
    
    size_t count = 0;
    for (const auto& [id, device] : devices_) {
        if (device->status == DeviceStatus::Offline) {
            ++count;
        }
    }
    return count;
}


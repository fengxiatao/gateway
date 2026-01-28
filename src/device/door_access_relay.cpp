#include "gateway/device/door_access_relay.hpp"
#include <sstream>
#include <iomanip>
#include <algorithm>

namespace gateway {

// ==================== 构造/析构 ====================

DoorAccessRelayController::DoorAccessRelayController() {
    statistics_ = {};
}

DoorAccessRelayController::~DoorAccessRelayController() {
    stop();
}

// ==================== 初始化 ====================

Result<void, GatewayError> DoorAccessRelayController::initialize(const DoorAccessConfig& config) {
    config_ = config;
    
    // 验证配置
    if (config_.channelCount == 0 || config_.channelCount > 16) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel count: " + std::to_string(config_.channelCount)));
    }
    
    if (config_.unlockDurationMs < 100 || config_.unlockDurationMs > 30000) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid unlock duration: " + std::to_string(config_.unlockDurationMs)));
    }
    
    // 初始化通道状态
    channelStatus_.resize(config_.channelCount);
    for (uint8_t i = 0; i < config_.channelCount; ++i) {
        channelStatus_[i].channel = i;
        channelStatus_[i].state = DoorState::Unknown;
        channelStatus_[i].relayOn = false;
        channelStatus_[i].unlockCount = 0;
        channelStatus_[i].errorCount = 0;
    }
    
    // 创建 Modbus RTU 驱动
    modbusDriver_ = std::make_shared<ModbusRtuDriver>();
    
    // 配置 Modbus
    nlohmann::json modbusConfig;
    modbusConfig["port"] = config_.portName;
    modbusConfig["baudRate"] = config_.baudRate;
    modbusConfig["slaveAddress"] = config_.slaveAddress;
    modbusConfig["timeout"] = config_.commandTimeoutMs;
    
    auto initResult = modbusDriver_->initialize(modbusConfig);
    if (!initResult.is_ok()) {
        return Result<void, GatewayError>::err(initResult.error());
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> DoorAccessRelayController::start() {
    if (running_) {
        return Result<void, GatewayError>::ok();
    }
    
    // 连接 Modbus
    auto connectResult = modbusDriver_->connect();
    if (!connectResult.is_ok()) {
        return Result<void, GatewayError>::err(connectResult.error());
    }
    
    running_ = true;
    
    // 启动命令处理线程
    commandThread_ = std::thread(&DoorAccessRelayController::commandWorkerThread, this);
    
    // 启动状态轮询线程
    if (config_.enableStatusPoll) {
        pollingThread_ = std::thread(&DoorAccessRelayController::statusPollingThread, this);
    }
    
    // 启动自动锁定线程
    autoLockThread_ = std::thread(&DoorAccessRelayController::autoLockThread, this);
    
    // 初始读取一次状态
    refreshStatus();
    
    return Result<void, GatewayError>::ok();
}

void DoorAccessRelayController::stop() {
    if (!running_) {
        return;
    }
    
    running_ = false;
    
    // 唤醒所有等待线程
    queueCondition_.notify_all();
    autoLockCondition_.notify_all();
    resultCondition_.notify_all();
    
    // 等待线程结束
    if (commandThread_.joinable()) {
        commandThread_.join();
    }
    if (pollingThread_.joinable()) {
        pollingThread_.join();
    }
    if (autoLockThread_.joinable()) {
        autoLockThread_.join();
    }
    
    // 断开 Modbus
    if (modbusDriver_) {
        modbusDriver_->disconnect();
    }
}

bool DoorAccessRelayController::isRunning() const {
    return running_;
}

// ==================== 门控制 ====================

Result<std::string, GatewayError> DoorAccessRelayController::unlock(
    uint8_t channel,
    UnlockPriority priority,
    uint32_t durationMs,
    const std::string& userId) {
    
    // 参数验证
    if (channel >= config_.channelCount) {
        return Result<std::string, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    // 防抖动检查 (非紧急情况)
    if (priority < UnlockPriority::Emergency && !canOperateChannel(channel)) {
        statistics_.rejectedCount++;
        return Result<std::string, GatewayError>::err(
            GatewayError::protocolError("DoorAccess", 
                "Channel " + std::to_string(channel) + " in cooldown period"));
    }
    
    // 创建请求
    UnlockRequest request;
    request.channel = channel;
    request.priority = priority;
    request.durationMs = (durationMs > 0) ? durationMs : config_.unlockDurationMs;
    request.requestId = generateRequestId();
    request.userId = userId;
    request.timestamp = std::chrono::steady_clock::now();
    
    // 加入队列
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        requestQueue_.push(request);
        statistics_.totalRequests++;
    }
    queueCondition_.notify_one();
    
    return Result<std::string, GatewayError>::ok(request.requestId);
}

Result<UnlockResult, GatewayError> DoorAccessRelayController::unlockSync(
    uint8_t channel,
    UnlockPriority priority,
    uint32_t durationMs,
    const std::string& userId,
    uint32_t timeoutMs) {
    
    // 发送异步请求
    auto requestIdResult = unlock(channel, priority, durationMs, userId);
    if (!requestIdResult.is_ok()) {
        return Result<UnlockResult, GatewayError>::err(requestIdResult.error());
    }
    
    std::string requestId = requestIdResult.value();
    
    // 等待结果
    std::unique_lock<std::mutex> lock(resultMutex_);
    bool found = resultCondition_.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&]() {
        return resultCache_.find(requestId) != resultCache_.end();
    });
    
    if (!found) {
        statistics_.timeoutCount++;
        return Result<UnlockResult, GatewayError>::err(
            GatewayError::timeoutError("Unlock request timeout: " + requestId));
    }
    
    UnlockResult result = resultCache_[requestId];
    resultCache_.erase(requestId);
    
    return Result<UnlockResult, GatewayError>::ok(result);
}

Result<void, GatewayError> DoorAccessRelayController::forceLock(uint8_t channel) {
    if (channel >= config_.channelCount) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    return executeModbusCommand(channel, false, config_.maxRetryCount);
}

Result<void, GatewayError> DoorAccessRelayController::unlockAll() {
    // 消防联动：全部开锁
    for (uint8_t i = 0; i < config_.channelCount; ++i) {
        auto result = executeModbusCommand(i, true, config_.maxRetryCount);
        if (!result.is_ok()) {
            if (alarmCallback_) {
                alarmCallback_(i, "FIRE_MODE_FAIL", "Failed to unlock door " + std::to_string(i));
            }
        }
        
        // 更新状态
        {
            std::lock_guard<std::mutex> lock(statusMutex_);
            channelStatus_[i].state = DoorState::FireMode;
            channelStatus_[i].relayOn = true;
        }
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> DoorAccessRelayController::lockAll() {
    for (uint8_t i = 0; i < config_.channelCount; ++i) {
        executeModbusCommand(i, false, config_.maxRetryCount);
    }
    return Result<void, GatewayError>::ok();
}

// ==================== 状态查询 ====================

DoorChannelStatus DoorAccessRelayController::getChannelStatus(uint8_t channel) const {
    std::lock_guard<std::mutex> lock(statusMutex_);
    if (channel < channelStatus_.size()) {
        return channelStatus_[channel];
    }
    return DoorChannelStatus{};
}

std::vector<DoorChannelStatus> DoorAccessRelayController::getAllChannelStatus() const {
    std::lock_guard<std::mutex> lock(statusMutex_);
    return channelStatus_;
}

Result<void, GatewayError> DoorAccessRelayController::refreshStatus() {
    auto result = readRelayStates();
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    auto states = result.value();
    
    std::lock_guard<std::mutex> lock(statusMutex_);
    for (size_t i = 0; i < states.size() && i < channelStatus_.size(); ++i) {
        bool prevState = channelStatus_[i].relayOn;
        channelStatus_[i].relayOn = states[i];
        
        // 状态变化检测
        if (prevState != states[i]) {
            channelStatus_[i].lastStateChangeTime = std::chrono::steady_clock::now();
            channelStatus_[i].state = states[i] ? DoorState::Unlocked : DoorState::Locked;
            
            if (doorStateCallback_) {
                doorStateCallback_(static_cast<uint8_t>(i), channelStatus_[i].state);
            }
        }
    }
    
    return Result<void, GatewayError>::ok();
}

// ==================== 回调设置 ====================

void DoorAccessRelayController::setUnlockResultCallback(UnlockResultCallback callback) {
    unlockResultCallback_ = std::move(callback);
}

void DoorAccessRelayController::setDoorStateCallback(DoorStateCallback callback) {
    doorStateCallback_ = std::move(callback);
}

void DoorAccessRelayController::setAlarmCallback(AlarmCallback callback) {
    alarmCallback_ = std::move(callback);
}

// ==================== 统计 ====================

DoorAccessRelayController::Statistics DoorAccessRelayController::getStatistics() const {
    std::lock_guard<std::mutex> lock(statsMutex_);
    return statistics_;
}

void DoorAccessRelayController::resetStatistics() {
    std::lock_guard<std::mutex> lock(statsMutex_);
    statistics_ = {};
}

// ==================== 内部方法 ====================

void DoorAccessRelayController::commandWorkerThread() {
    while (running_) {
        UnlockRequest request;
        
        // 从队列获取请求
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            queueCondition_.wait(lock, [this]() {
                return !running_ || !requestQueue_.empty();
            });
            
            if (!running_) break;
            if (requestQueue_.empty()) continue;
            
            request = requestQueue_.top();
            requestQueue_.pop();
        }
        
        // 执行开锁
        auto startTime = std::chrono::steady_clock::now();
        auto result = executeUnlock(request);
        auto endTime = std::chrono::steady_clock::now();
        
        uint32_t latencyMs = static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count());
        
        // 创建结果
        UnlockResult unlockResult;
        unlockResult.requestId = request.requestId;
        unlockResult.channel = request.channel;
        unlockResult.success = result.is_ok();
        unlockResult.errorMessage = result.is_ok() ? "" : result.error().message();
        unlockResult.latencyMs = latencyMs;
        unlockResult.timestamp = std::chrono::system_clock::now();
        
        // 更新统计
        updateStatistics(unlockResult.success, latencyMs, unlockResult.retryCount);
        
        // 缓存结果 (用于同步等待)
        {
            std::lock_guard<std::mutex> lock(resultMutex_);
            resultCache_[request.requestId] = unlockResult;
        }
        resultCondition_.notify_all();
        
        // 回调通知
        if (unlockResultCallback_) {
            unlockResultCallback_(unlockResult);
        }
        
        // 成功则添加自动锁定任务
        if (unlockResult.success) {
            std::lock_guard<std::mutex> lock(autoLockMutex_);
            AutoLockTask task;
            task.channel = request.channel;
            task.lockTime = std::chrono::steady_clock::now() + 
                           std::chrono::milliseconds(request.durationMs);
            autoLockTasks_.push_back(task);
            autoLockCondition_.notify_one();
        }
    }
}

void DoorAccessRelayController::statusPollingThread() {
    while (running_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(config_.pollIntervalMs));
        
        if (!running_) break;
        
        refreshStatus();
        
        // 检查门开超时
        auto now = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> lock(statusMutex_);
        
        for (auto& channel : channelStatus_) {
            if (channel.relayOn) {
                auto openDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - channel.lastStateChangeTime).count();
                
                if (openDuration > config_.doorOpenTimeoutMs) {
                    if (alarmCallback_) {
                        alarmCallback_(channel.channel, "DOOR_OPEN_TIMEOUT", 
                            "Door " + std::to_string(channel.channel) + " open too long");
                    }
                }
            }
        }
    }
}

void DoorAccessRelayController::autoLockThread() {
    while (running_) {
        std::unique_lock<std::mutex> lock(autoLockMutex_);
        
        if (autoLockTasks_.empty()) {
            autoLockCondition_.wait(lock, [this]() {
                return !running_ || !autoLockTasks_.empty();
            });
        }
        
        if (!running_) break;
        
        auto now = std::chrono::steady_clock::now();
        
        // 找到需要锁定的任务
        auto it = std::remove_if(autoLockTasks_.begin(), autoLockTasks_.end(),
            [&](const AutoLockTask& task) {
                if (now >= task.lockTime) {
                    // 执行锁定 (释放锁后执行)
                    lock.unlock();
                    executeModbusCommand(task.channel, false, 1);
                    lock.lock();
                    
                    // 更新状态
                    {
                        std::lock_guard<std::mutex> statusLock(statusMutex_);
                        if (task.channel < channelStatus_.size()) {
                            channelStatus_[task.channel].relayOn = false;
                            channelStatus_[task.channel].state = DoorState::Locked;
                        }
                    }
                    
                    return true;  // 移除此任务
                }
                return false;
            });
        
        autoLockTasks_.erase(it, autoLockTasks_.end());
        
        // 短暂等待
        if (!autoLockTasks_.empty()) {
            auto nextLockTime = std::min_element(autoLockTasks_.begin(), autoLockTasks_.end(),
                [](const AutoLockTask& a, const AutoLockTask& b) {
                    return a.lockTime < b.lockTime;
                })->lockTime;
            
            autoLockCondition_.wait_until(lock, nextLockTime);
        }
    }
}

Result<void, GatewayError> DoorAccessRelayController::executeUnlock(const UnlockRequest& request) {
    // 执行开锁命令
    auto result = executeModbusCommand(request.channel, true, config_.maxRetryCount);
    
    if (result.is_ok()) {
        // 更新状态
        std::lock_guard<std::mutex> lock(statusMutex_);
        channelStatus_[request.channel].lastUnlockTime = std::chrono::steady_clock::now();
        channelStatus_[request.channel].lastStateChangeTime = std::chrono::steady_clock::now();
        channelStatus_[request.channel].relayOn = true;
        channelStatus_[request.channel].state = DoorState::Unlocked;
        channelStatus_[request.channel].unlockCount++;
    } else {
        // 记录错误
        std::lock_guard<std::mutex> lock(statusMutex_);
        channelStatus_[request.channel].errorCount++;
        channelStatus_[request.channel].lastError = result.error().message();
        channelStatus_[request.channel].state = DoorState::Fault;
    }
    
    return result;
}

Result<void, GatewayError> DoorAccessRelayController::executeModbusCommand(
    uint8_t channel, bool state, uint32_t maxRetries) {
    
    uint32_t retryCount = 0;
    GatewayError lastError = GatewayError::protocolError("Modbus", "Unknown error");
    
    while (retryCount <= maxRetries) {
        // 总线互斥访问
        std::lock_guard<std::mutex> busLock(busMutex_);
        
        // 计算线圈地址
        uint16_t coilAddress = config_.coilBaseAddress + channel;
        
        // 写单个线圈
        auto result = modbusDriver_->writeSingleCoil(coilAddress, state);
        
        if (result.is_ok()) {
            return Result<void, GatewayError>::ok();
        }
        
        lastError = result.error();
        retryCount++;
        statistics_.retryCount++;
        
        if (retryCount <= maxRetries) {
            std::this_thread::sleep_for(std::chrono::milliseconds(config_.retryDelayMs));
        }
    }
    
    return Result<void, GatewayError>::err(lastError);
}

Result<std::vector<bool>, GatewayError> DoorAccessRelayController::readRelayStates() {
    std::lock_guard<std::mutex> busLock(busMutex_);
    
    auto result = modbusDriver_->readCoils(config_.coilBaseAddress, config_.channelCount);
    if (!result.is_ok()) {
        return Result<std::vector<bool>, GatewayError>::err(result.error());
    }
    
    return Result<std::vector<bool>, GatewayError>::ok(result.value());
}

bool DoorAccessRelayController::canOperateChannel(uint8_t channel) const {
    if (channel >= channelStatus_.size()) {
        return false;
    }
    
    std::lock_guard<std::mutex> lock(statusMutex_);
    
    auto now = std::chrono::steady_clock::now();
    auto lastUnlock = channelStatus_[channel].lastUnlockTime;
    
    // 检查冷却时间
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastUnlock).count();
    
    return elapsed >= config_.cooldownMs;
}

std::string DoorAccessRelayController::generateRequestId() {
    uint64_t id = requestIdCounter_++;
    auto now = std::chrono::system_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count();
    
    std::ostringstream oss;
    oss << "REQ-" << std::hex << std::setfill('0') << std::setw(8) << (ms & 0xFFFFFFFF)
        << "-" << std::setw(4) << (id & 0xFFFF);
    
    return oss.str();
}

void DoorAccessRelayController::updateStatistics(bool success, uint32_t latencyMs, uint32_t retryCount) {
    std::lock_guard<std::mutex> lock(statsMutex_);
    
    if (success) {
        statistics_.successCount++;
    } else {
        statistics_.failureCount++;
    }
    
    statistics_.retryCount += retryCount;
    
    // 更新平均延迟 (移动平均)
    uint64_t total = statistics_.successCount + statistics_.failureCount;
    statistics_.avgLatencyMs = (statistics_.avgLatencyMs * (total - 1) + latencyMs) / total;
}

} // namespace gateway

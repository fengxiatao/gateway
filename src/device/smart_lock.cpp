#include "gateway/device/smart_lock.hpp"
#include <algorithm>

namespace gateway {

SmartLockController::SmartLockController(
    const std::string& deviceId,
    std::shared_ptr<IBluetoothDriver> bluetoothDriver)
    : deviceId_(deviceId)
    , bluetoothDriver_(bluetoothDriver)
{
}

SmartLockController::~SmartLockController() {
    stop();
}

Result<void, GatewayError> SmartLockController::initialize(const nlohmann::json& config) {
    try {
        if (config.contains("bluetooth_address")) {
            bleAddress_ = config["bluetooth_address"].get<std::string>();
        }
        if (config.contains("name")) {
            lockName_ = config["name"].get<std::string>();
        }
        if (config.contains("auth_key")) {
            auto keyStr = config["auth_key"].get<std::string>();
            // 将十六进制字符串转换为字节数组
            authKey_.clear();
            for (size_t i = 0; i < keyStr.length(); i += 2) {
                auto byteStr = keyStr.substr(i, 2);
                authKey_.push_back(static_cast<uint8_t>(std::stoul(byteStr, nullptr, 16)));
            }
        }
        
        // GATT UUID 配置
        if (config.contains("service_uuid")) {
            serviceUuid_ = config["service_uuid"].get<std::string>();
        }
        if (config.contains("status_char_uuid")) {
            statusCharUuid_ = config["status_char_uuid"].get<std::string>();
        }
        if (config.contains("control_char_uuid")) {
            controlCharUuid_ = config["control_char_uuid"].get<std::string>();
        }
        if (config.contains("battery_char_uuid")) {
            batteryCharUuid_ = config["battery_char_uuid"].get<std::string>();
        }
        
        return Result<void, GatewayError>::ok();
    } catch (const std::exception& e) {
        return Result<void, GatewayError>::err(
            GatewayError::configError(std::string("Failed to parse config: ") + e.what()));
    }
}

Result<void, GatewayError> SmartLockController::start() {
    if (running_) {
        return Result<void, GatewayError>::ok();
    }
    
    if (bleAddress_.empty()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Bluetooth address not configured"));
    }
    
    // 连接门锁
    auto connectResult = connectLock();
    if (!connectResult.is_ok()) {
        updateCommunicationError(connectResult.error().message());
        // 允许启动，稍后重试连接
    } else {
        // 发现服务
        discoverServices();
        
        // 订阅状态通知
        if (bluetoothDriver_) {
            bluetoothDriver_->subscribeNotification(
                bleAddress_,
                statusCharUuid_,
                [this](const std::string& /*charUuid*/, const std::vector<uint8_t>& data) {
                    handleStatusNotification(data);
                });
        }
        
        // 读取初始状态
        readLockStatus();
        readBatteryLevel();
        
        updateCommunicationSuccess();
    }
    
    running_ = true;
    return Result<void, GatewayError>::ok();
}

void SmartLockController::stop() {
    running_ = false;
    
    if (connected_ && bluetoothDriver_) {
        // 取消订阅通知
        bluetoothDriver_->unsubscribeNotification(bleAddress_, statusCharUuid_);
        
        // 断开连接
        disconnectLock();
    }
}

DeviceDriverStatus SmartLockController::status() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return status_;
}

Result<void, GatewayError> SmartLockController::poll() {
    if (!running_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("SmartLock", "Device not running"));
    }
    
    // 检查连接状态
    if (!connected_ || !bluetoothDriver_ || !bluetoothDriver_->isConnected(bleAddress_)) {
        // 尝试重连
        auto result = connectLock();
        if (!result.is_ok()) {
            updateCommunicationError(result.error().message());
            return result;
        }
    }
    
    // 读取状态
    auto statusResult = readLockStatus();
    if (!statusResult.is_ok()) {
        updateCommunicationError(statusResult.error().message());
        return statusResult;
    }
    
    // 读取电量
    readBatteryLevel();
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

nlohmann::json SmartLockController::getState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    
    nlohmann::json state;
    state["device_id"] = deviceId_;
    state["device_type"] = "smart_lock";
    state["bluetooth_address"] = bleAddress_;
    state["name"] = lockName_;
    state["is_online"] = status_.isOnline;
    state["is_connected"] = connected_.load();
    
    state["lock_state"] = lockStateToString(state_.lockState);
    state["door_open"] = state_.doorOpen;
    state["battery_level"] = state_.batteryLevel;
    state["low_battery"] = state_.lowBattery;
    state["anti_pick"] = state_.antiPick;
    state["rssi"] = state_.rssi;
    
    return state;
}

Result<void, GatewayError> SmartLockController::unlock() {
    std::vector<uint8_t> command = {CMD_UNLOCK};
    return sendCommand(command);
}

Result<void, GatewayError> SmartLockController::lock() {
    std::vector<uint8_t> command = {CMD_LOCK};
    return sendCommand(command);
}

Result<void, GatewayError> SmartLockController::unlockWithPassword(const std::string& password) {
    std::vector<uint8_t> command;
    command.push_back(CMD_UNLOCK);
    command.push_back(0x01);  // 密码方式
    
    // 添加密码 (通常需要某种编码)
    for (char c : password) {
        command.push_back(static_cast<uint8_t>(c));
    }
    
    return sendCommand(command);
}

Result<void, GatewayError> SmartLockController::temporaryUnlock(uint32_t autoLockDelaySeconds) {
    std::vector<uint8_t> command;
    command.push_back(CMD_UNLOCK);
    command.push_back(0x02);  // 临时开锁方式
    command.push_back(static_cast<uint8_t>(autoLockDelaySeconds));
    
    return sendCommand(command);
}

Result<void, GatewayError> SmartLockController::addPassword(
    const std::string& passwordId,
    const std::string& password,
    const std::string& userName) {
    
    std::vector<uint8_t> command;
    command.push_back(CMD_SET_PASSWORD);
    
    // 添加密码 ID
    for (char c : passwordId) {
        command.push_back(static_cast<uint8_t>(c));
    }
    command.push_back(0x00);  // 分隔符
    
    // 添加密码
    for (char c : password) {
        command.push_back(static_cast<uint8_t>(c));
    }
    command.push_back(0x00);  // 分隔符
    
    // 添加用户名
    for (char c : userName) {
        command.push_back(static_cast<uint8_t>(c));
    }
    
    return sendCommand(command);
}

Result<void, GatewayError> SmartLockController::deletePassword(const std::string& passwordId) {
    std::vector<uint8_t> command;
    command.push_back(CMD_DELETE_PASSWORD);
    
    for (char c : passwordId) {
        command.push_back(static_cast<uint8_t>(c));
    }
    
    return sendCommand(command);
}

Result<void, GatewayError> SmartLockController::changePassword(
    const std::string& passwordId,
    const std::string& newPassword) {
    
    // 先删除旧密码
    auto deleteResult = deletePassword(passwordId);
    if (!deleteResult.is_ok()) {
        return deleteResult;
    }
    
    // 添加新密码
    return addPassword(passwordId, newPassword);
}

SmartLockState SmartLockController::getLockState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_;
}

bool SmartLockController::isLocked() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.lockState == LockState::Locked;
}

bool SmartLockController::isDoorOpen() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.doorOpen;
}

uint8_t SmartLockController::getBatteryLevel() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.batteryLevel;
}

bool SmartLockController::isBluetoothConnected() const {
    return connected_;
}

uint64_t SmartLockController::subscribeEvent(LockEventCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    uint64_t id = nextCallbackId_++;
    eventCallbacks_[id] = std::move(callback);
    return id;
}

void SmartLockController::unsubscribeEvent(uint64_t subscriptionId) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    eventCallbacks_.erase(subscriptionId);
}

std::vector<UnlockEvent> SmartLockController::getRecentEvents(size_t count) const {
    std::lock_guard<std::mutex> lock(eventMutex_);
    
    std::vector<UnlockEvent> events;
    size_t actualCount = std::min(count, eventHistory_.size());
    
    for (size_t i = 0; i < actualCount; ++i) {
        events.push_back(eventHistory_[eventHistory_.size() - 1 - i]);
    }
    
    return events;
}

Result<void, GatewayError> SmartLockController::connectLock() {
    if (!bluetoothDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("SmartLock", "Bluetooth driver not available"));
    }
    
    auto result = bluetoothDriver_->connect(bleAddress_);
    if (result.is_ok()) {
        connected_ = true;
    }
    
    return result;
}

void SmartLockController::disconnectLock() {
    if (bluetoothDriver_) {
        bluetoothDriver_->disconnect(bleAddress_);
    }
    connected_ = false;
}

Result<void, GatewayError> SmartLockController::discoverServices() {
    if (!bluetoothDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("SmartLock", "Bluetooth driver not available"));
    }
    
    auto result = bluetoothDriver_->discoverServices(bleAddress_);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> SmartLockController::readLockStatus() {
    if (!bluetoothDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("SmartLock", "Bluetooth driver not available"));
    }
    
    auto result = bluetoothDriver_->readCharacteristic(bleAddress_, statusCharUuid_);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    auto& data = result.value();
    if (!data.empty()) {
        handleStatusNotification(data);
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> SmartLockController::readBatteryLevel() {
    if (!bluetoothDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("SmartLock", "Bluetooth driver not available"));
    }
    
    auto result = bluetoothDriver_->readCharacteristic(bleAddress_, batteryCharUuid_);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    auto& data = result.value();
    if (!data.empty()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.batteryLevel = data[0];
        state_.lowBattery = (state_.batteryLevel <= 20);
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> SmartLockController::sendCommand(const std::vector<uint8_t>& command) {
    if (!bluetoothDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("SmartLock", "Bluetooth driver not available"));
    }
    
    if (!connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("SmartLock", "Not connected"));
    }
    
    // 加密命令 (如果需要)
    auto encryptedCommand = encryptData(command);
    
    auto result = bluetoothDriver_->writeCharacteristic(
        bleAddress_,
        controlCharUuid_,
        encryptedCommand,
        true);  // 需要响应
    
    if (result.is_ok()) {
        updateCommunicationSuccess();
        
        // 记录事件
        UnlockEvent event;
        event.method = UnlockMethod::Bluetooth;
        event.success = true;
        event.timestamp = std::chrono::system_clock::now();
        
        if (!command.empty() && command[0] == CMD_UNLOCK) {
            notifyEvent(event);
        }
    } else {
        updateCommunicationError(result.error().message());
    }
    
    return result;
}

void SmartLockController::handleStatusNotification(const std::vector<uint8_t>& data) {
    if (data.empty()) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(stateMutex_);
    
    // 解密数据 (如果需要)
    auto decrypted = decryptData(data);
    
    // 解析状态
    // 假设格式: [锁状态, 门状态, 警报状态...]
    if (decrypted.size() >= 1) {
        switch (decrypted[0]) {
            case 0x00:
                state_.lockState = LockState::Unknown;
                break;
            case 0x01:
                state_.lockState = LockState::Locked;
                break;
            case 0x02:
                state_.lockState = LockState::Unlocked;
                break;
            case 0x03:
                state_.lockState = LockState::Jammed;
                break;
            default:
                state_.lockState = LockState::Error;
                break;
        }
    }
    
    if (decrypted.size() >= 2) {
        state_.doorOpen = (decrypted[1] != 0);
    }
    
    if (decrypted.size() >= 3) {
        state_.antiPick = (decrypted[2] != 0);
    }
    
    state_.lastUpdate = std::chrono::system_clock::now();
}

std::vector<uint8_t> SmartLockController::encryptData(const std::vector<uint8_t>& data) {
    if (authKey_.empty()) {
        return data;  // 无加密
    }
    
    // TODO: 实际实现需要使用 AES 或其他加密算法
    // 这里简单返回原数据
    return data;
}

std::vector<uint8_t> SmartLockController::decryptData(const std::vector<uint8_t>& data) {
    if (authKey_.empty()) {
        return data;  // 无解密
    }
    
    // TODO: 实际实现需要使用 AES 或其他解密算法
    return data;
}

void SmartLockController::notifyEvent(const UnlockEvent& event) {
    // 添加到历史
    {
        std::lock_guard<std::mutex> lock(eventMutex_);
        eventHistory_.push_back(event);
        while (eventHistory_.size() > MAX_EVENT_HISTORY) {
            eventHistory_.pop_front();
        }
    }
    
    // 通知订阅者
    std::lock_guard<std::mutex> lock(callbackMutex_);
    for (const auto& [_, callback] : eventCallbacks_) {
        if (callback) {
            try {
                callback(event);
            } catch (...) {
                // 忽略回调异常
            }
        }
    }
}

void SmartLockController::updateCommunicationSuccess() {
    std::lock_guard<std::mutex> lock(stateMutex_);
    status_.isOnline = true;
    status_.lastCommunication = std::chrono::system_clock::now();
    status_.lastError.clear();
}

void SmartLockController::updateCommunicationError(const std::string& error) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    status_.errorCount++;
    status_.lastError = error;
    
    if (status_.errorCount >= 3) {
        status_.isOnline = false;
    }
}

} // namespace gateway

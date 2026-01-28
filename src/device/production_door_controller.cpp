#include "gateway/device/production_door_controller.hpp"
#include <sstream>
#include <iomanip>
#include <ctime>
#include <random>
#include <algorithm>
#include <filesystem>
#include <openssl/sha.h>

namespace gateway {

namespace fs = std::filesystem;

// ==================== 辅助函数 ====================

static std::string getCurrentDateStr() {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    std::tm tm = *std::localtime(&time);
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%d");
    return oss.str();
}

static std::string getCurrentTimeStr() {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    std::tm tm = *std::localtime(&time);
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S") << "." 
        << std::setfill('0') << std::setw(3) << ms.count();
    return oss.str();
}

static std::string alarmTypeToString(AlarmType type) {
    switch (type) {
        case AlarmType::DoorOpenTimeout: return "DOOR_OPEN_TIMEOUT";
        case AlarmType::CommunicationLost: return "COMM_LOST";
        case AlarmType::CommunicationRestored: return "COMM_RESTORED";
        case AlarmType::UnlockFailed: return "UNLOCK_FAILED";
        case AlarmType::UnlockVerifyFailed: return "UNLOCK_VERIFY_FAILED";
        case AlarmType::RelayFault: return "RELAY_FAULT";
        case AlarmType::FireModeActivated: return "FIRE_MODE";
        case AlarmType::SystemStartup: return "SYSTEM_STARTUP";
        case AlarmType::SystemShutdown: return "SYSTEM_SHUTDOWN";
        default: return "UNKNOWN";
    }
}

static std::string doorStatusToString(DoorStatus status) {
    switch (status) {
        case DoorStatus::Unknown: return "unknown";
        case DoorStatus::Locked: return "locked";
        case DoorStatus::Unlocked: return "unlocked";
        case DoorStatus::Open: return "open";
        case DoorStatus::Timeout: return "timeout";
        case DoorStatus::Fault: return "fault";
        default: return "unknown";
    }
}

// ==================== 构造/析构 ====================

ProductionDoorController::ProductionDoorController() {
    driver_ = std::make_unique<WaveshareRelayDriver>();
}

ProductionDoorController::~ProductionDoorController() {
    stop();
}

// ==================== 初始化 ====================

Result<void, GatewayError> ProductionDoorController::initialize(const ProductionDoorConfig& config) {
    config_ = config;
    
    // 初始化继电器驱动
    auto initResult = driver_->initialize(config.relay);
    if (!initResult.is_ok()) {
        return initResult;
    }
    
    // 初始化通道状态
    channelStates_.resize(config.relay.channelCount);
    for (uint8_t i = 0; i < config.relay.channelCount; ++i) {
        channelStates_[i].channel = i;
        channelStates_[i].name = (i < config.doorNames.size()) ? 
            config.doorNames[i] : ("门 " + std::to_string(i));
        channelStates_[i].status = DoorStatus::Unknown;
        channelStates_[i].relayOn = false;
        channelStates_[i].doorSensorOpen = false;
        channelStates_[i].todayUnlockCount = 0;
        channelStates_[i].errorCount = 0;
        channelStates_[i].inCooldown = false;
        channelStates_[i].cooldownRemainingSec = 0;
    }
    
    // 创建日志目录
    try {
        fs::create_directories(config.logDirectory);
    } catch (const std::exception& e) {
        // 日志目录创建失败不是致命错误
    }
    
    // 加载用户数据
    loadUsersFromFile();
    
    // 如果没有用户，创建默认管理员
    if (users_.empty()) {
        User admin;
        admin.id = "admin";
        admin.username = "admin";
        admin.passwordHash = hashPassword("admin123");
        admin.role = "admin";
        admin.enabled = true;
        admin.createdAt = std::chrono::system_clock::now();
        users_[admin.id] = admin;
        saveUsersToFile();
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> ProductionDoorController::start() {
    if (running_) {
        return Result<void, GatewayError>::ok();
    }
    
    startupTime_ = std::chrono::system_clock::now();
    running_ = true;
    
    // 尝试连接
    auto connectResult = driver_->connect();
    if (connectResult.is_ok()) {
        connected_ = true;
        lastHeartbeat_ = std::chrono::system_clock::now();
        
        // 读取版本
        auto versionResult = driver_->readSoftwareVersion();
        
        // 设置所有通道为普通模式
        for (uint8_t i = 0; i < config_.relay.channelCount; ++i) {
            driver_->setControlMode(i, RelayControlMode::Normal);
        }
        
        if (connectionCallback_) {
            connectionCallback_(true, "Connected to relay module");
        }
    } else {
        connected_ = false;
        if (connectionCallback_) {
            connectionCallback_(false, connectResult.error().message());
        }
    }
    
    // 启动工作线程
    heartbeatThread_ = std::thread(&ProductionDoorController::heartbeatThread, this);
    doorMonitorThread_ = std::thread(&ProductionDoorController::doorMonitorThread, this);
    reconnectThread_ = std::thread(&ProductionDoorController::reconnectThread, this);
    logWriterThread_ = std::thread(&ProductionDoorController::logWriterThread, this);
    
    // 添加系统启动告警
    addAlarm(AlarmType::SystemStartup, 255, "门禁系统已启动");
    
    return Result<void, GatewayError>::ok();
}

void ProductionDoorController::stop() {
    if (!running_) return;
    
    // 添加系统关闭告警
    addAlarm(AlarmType::SystemShutdown, 255, "门禁系统正在关闭");
    
    running_ = false;
    
    // 唤醒等待的线程
    reconnectCv_.notify_all();
    logQueueCv_.notify_all();
    
    // 等待线程结束
    if (heartbeatThread_.joinable()) heartbeatThread_.join();
    if (doorMonitorThread_.joinable()) doorMonitorThread_.join();
    if (reconnectThread_.joinable()) reconnectThread_.join();
    if (logWriterThread_.joinable()) logWriterThread_.join();
    
    // 断开连接
    if (driver_) {
        driver_->disconnect();
    }
    connected_ = false;
    
    // 关闭日志文件
    if (logFile_.is_open()) {
        logFile_.close();
    }
}

bool ProductionDoorController::isRunning() const {
    return running_;
}

// ==================== 门控制 ====================

Result<void, GatewayError> ProductionDoorController::unlock(
    uint8_t channel,
    const std::string& userId,
    uint32_t durationMs,
    const std::string& ipAddress) {
    
    if (!running_) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Controller not running"));
    }
    
    if (channel >= config_.relay.channelCount) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    // 检查冷却期
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (channelStates_[channel].inCooldown) {
            OperationLog log;
            log.id = ++logIdCounter_;
            log.timestamp = std::chrono::system_clock::now();
            log.userId = userId;
            log.action = "unlock";
            log.channel = channel;
            log.success = false;
            log.detail = "在冷却期内，拒绝操作";
            log.ipAddress = ipAddress;
            writeOperationLog(log);
            
            return Result<void, GatewayError>::err(
                GatewayError::protocolError("DoorAccess", "Channel in cooldown"));
        }
    }
    
    if (!connected_) {
        failedUnlockCount_++;
        
        OperationLog log;
        log.id = ++logIdCounter_;
        log.timestamp = std::chrono::system_clock::now();
        log.userId = userId;
        log.action = "unlock";
        log.channel = channel;
        log.success = false;
        log.detail = "设备未连接";
        log.ipAddress = ipAddress;
        writeOperationLog(log);
        
        return Result<void, GatewayError>::err(
            GatewayError::ioError("Not connected"));
    }
    
    uint32_t duration = (durationMs > 0) ? durationMs : config_.unlockDurationMs;
    
    // 执行开锁 (使用闪开功能)
    auto result = driver_->flashOpen(channel, duration);
    
    OperationLog log;
    log.id = ++logIdCounter_;
    log.timestamp = std::chrono::system_clock::now();
    log.userId = userId;
    log.action = "unlock";
    log.channel = channel;
    log.ipAddress = ipAddress;
    
    if (result.is_ok()) {
        totalUnlockCount_++;
        log.success = true;
        log.detail = "开锁成功，时长 " + std::to_string(duration) + "ms";
        
        // 更新状态
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            channelStates_[channel].relayOn = true;
            channelStates_[channel].status = DoorStatus::Unlocked;
            channelStates_[channel].lastUnlockTime = std::chrono::steady_clock::now();
            channelStates_[channel].todayUnlockCount++;
            channelStates_[channel].inCooldown = true;
            channelStates_[channel].cooldownRemainingSec = config_.cooldownMs / 1000;
        }
        
        // 通知状态变化
        if (stateChangeCallback_) {
            stateChangeCallback_(channel, channelStates_[channel]);
        }
        
        // 延迟验证开锁结果
        std::thread([this, channel, duration, userId, ipAddress]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(config_.verifyDelayMs));
            
            if (!verifyUnlockResult(channel)) {
                addAlarm(AlarmType::UnlockVerifyFailed, channel,
                    channelStates_[channel].name + " 开锁验证失败，门磁未检测到门打开");
            }
            
            // 等待自动锁定
            std::this_thread::sleep_for(std::chrono::milliseconds(duration));
            
            {
                std::lock_guard<std::mutex> lock(stateMutex_);
                channelStates_[channel].relayOn = false;
                channelStates_[channel].status = DoorStatus::Locked;
            }
            
            if (stateChangeCallback_) {
                stateChangeCallback_(channel, channelStates_[channel]);
            }
            
            // 冷却期结束
            std::this_thread::sleep_for(std::chrono::milliseconds(config_.cooldownMs));
            {
                std::lock_guard<std::mutex> lock(stateMutex_);
                channelStates_[channel].inCooldown = false;
                channelStates_[channel].cooldownRemainingSec = 0;
            }
        }).detach();
        
    } else {
        failedUnlockCount_++;
        log.success = false;
        log.detail = "开锁失败: " + result.error().message();
        
        addAlarm(AlarmType::UnlockFailed, channel, 
            channelStates_[channel].name + " 开锁失败: " + result.error().message());
        
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            channelStates_[channel].errorCount++;
        }
    }
    
    writeOperationLog(log);
    
    return result;
}

Result<void, GatewayError> ProductionDoorController::forceLock(
    uint8_t channel,
    const std::string& userId,
    const std::string& ipAddress) {
    
    if (!connected_) {
        return Result<void, GatewayError>::err(GatewayError::ioError("Not connected"));
    }
    
    auto result = driver_->setSingleRelay(channel, false);
    
    OperationLog log;
    log.id = ++logIdCounter_;
    log.timestamp = std::chrono::system_clock::now();
    log.userId = userId;
    log.action = "force_lock";
    log.channel = channel;
    log.success = result.is_ok();
    log.detail = result.is_ok() ? "强制锁定成功" : result.error().message();
    log.ipAddress = ipAddress;
    writeOperationLog(log);
    
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        channelStates_[channel].relayOn = false;
        channelStates_[channel].status = DoorStatus::Locked;
        
        if (stateChangeCallback_) {
            stateChangeCallback_(channel, channelStates_[channel]);
        }
    }
    
    return result;
}

Result<void, GatewayError> ProductionDoorController::fireEmergencyUnlock(
    const std::string& userId,
    const std::string& ipAddress) {
    
    addAlarm(AlarmType::FireModeActivated, 255, "消防联动已触发，所有门禁开启");
    
    OperationLog log;
    log.id = ++logIdCounter_;
    log.timestamp = std::chrono::system_clock::now();
    log.userId = userId;
    log.action = "fire_emergency_unlock";
    log.channel = 255;
    log.ipAddress = ipAddress;
    
    if (!connected_) {
        log.success = false;
        log.detail = "设备未连接";
        writeOperationLog(log);
        return Result<void, GatewayError>::err(GatewayError::ioError("Not connected"));
    }
    
    auto result = driver_->openAll();
    
    log.success = result.is_ok();
    log.detail = result.is_ok() ? "消防联动执行成功" : result.error().message();
    writeOperationLog(log);
    
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        for (auto& state : channelStates_) {
            state.relayOn = true;
            state.status = DoorStatus::Unlocked;
        }
    }
    
    return result;
}

Result<void, GatewayError> ProductionDoorController::lockAll(
    const std::string& userId,
    const std::string& ipAddress) {
    
    OperationLog log;
    log.id = ++logIdCounter_;
    log.timestamp = std::chrono::system_clock::now();
    log.userId = userId;
    log.action = "lock_all";
    log.channel = 255;
    log.ipAddress = ipAddress;
    
    if (!connected_) {
        log.success = false;
        log.detail = "设备未连接";
        writeOperationLog(log);
        return Result<void, GatewayError>::err(GatewayError::ioError("Not connected"));
    }
    
    auto result = driver_->closeAll();
    
    log.success = result.is_ok();
    log.detail = result.is_ok() ? "全部锁定成功" : result.error().message();
    writeOperationLog(log);
    
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        for (auto& state : channelStates_) {
            state.relayOn = false;
            state.status = DoorStatus::Locked;
        }
    }
    
    return result;
}

// ==================== 状态查询 ====================

DoorChannelState ProductionDoorController::getChannelState(uint8_t channel) const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    if (channel < channelStates_.size()) {
        return channelStates_[channel];
    }
    return DoorChannelState{};
}

std::vector<DoorChannelState> ProductionDoorController::getAllChannelStates() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return channelStates_;
}

SystemStatus ProductionDoorController::getSystemStatus() const {
    SystemStatus status;
    status.connected = connected_;
    status.lastHeartbeat = lastHeartbeat_;
    status.totalUnlockCount = totalUnlockCount_;
    status.failedUnlockCount = failedUnlockCount_;
    status.reconnectCount = reconnectCount_;
    status.startupTime = startupTime_;
    
    if (connected_) {
        auto versionResult = const_cast<WaveshareRelayDriver*>(driver_.get())->readSoftwareVersion();
        if (versionResult.is_ok()) {
            status.relayVersion = versionResult.value();
        }
    }
    
    return status;
}

// ==================== 告警管理 ====================

std::vector<AlarmRecord> ProductionDoorController::getActiveAlarms() const {
    std::lock_guard<std::mutex> lock(alarmMutex_);
    std::vector<AlarmRecord> active;
    for (const auto& alarm : alarms_) {
        if (!alarm.acknowledged) {
            active.push_back(alarm);
        }
    }
    return active;
}

std::vector<AlarmRecord> ProductionDoorController::getAlarmHistory(uint32_t limit) const {
    std::lock_guard<std::mutex> lock(alarmMutex_);
    std::vector<AlarmRecord> history;
    size_t start = (alarms_.size() > limit) ? alarms_.size() - limit : 0;
    for (size_t i = start; i < alarms_.size(); ++i) {
        history.push_back(alarms_[i]);
    }
    return history;
}

void ProductionDoorController::acknowledgeAlarm(uint64_t alarmId, const std::string& userId) {
    std::lock_guard<std::mutex> lock(alarmMutex_);
    for (auto& alarm : alarms_) {
        if (alarm.id == alarmId) {
            alarm.acknowledged = true;
            break;
        }
    }
}

// ==================== 日志查询 ====================

std::vector<OperationLog> ProductionDoorController::getOperationLogs(
    uint32_t limit,
    const std::string& filterUserId,
    uint8_t filterChannel) const {
    
    // 从日志文件读取 (简化实现)
    std::vector<OperationLog> logs;
    // TODO: 从文件读取日志
    return logs;
}

// ==================== 用户认证 ====================

Result<std::string, GatewayError> ProductionDoorController::login(
    const std::string& username,
    const std::string& password,
    const std::string& ipAddress) {
    
    std::lock_guard<std::mutex> lock(authMutex_);
    
    // 清理过期会话
    cleanExpiredSessions();
    
    // 查找用户
    User* user = nullptr;
    for (auto& pair : users_) {
        if (pair.second.username == username) {
            user = &pair.second;
            break;
        }
    }
    
    if (!user) {
        return Result<std::string, GatewayError>::err(
            GatewayError::authenticationError("用户名或密码错误"));
    }
    
    if (!user->enabled) {
        return Result<std::string, GatewayError>::err(
            GatewayError::authenticationError("账号已禁用"));
    }
    
    // 验证密码
    if (user->passwordHash != hashPassword(password)) {
        return Result<std::string, GatewayError>::err(
            GatewayError::authenticationError("用户名或密码错误"));
    }
    
    // 创建会话
    Session session;
    session.token = generateToken();
    session.userId = user->id;
    session.ipAddress = ipAddress;
    session.createdAt = std::chrono::system_clock::now();
    session.expiresAt = session.createdAt + std::chrono::hours(24);
    
    sessions_[session.token] = session;
    
    user->lastLogin = std::chrono::system_clock::now();
    saveUsersToFile();
    
    // 记录日志
    OperationLog log;
    log.id = ++logIdCounter_;
    log.timestamp = std::chrono::system_clock::now();
    log.userId = user->id;
    log.userName = user->username;
    log.action = "login";
    log.channel = 255;
    log.success = true;
    log.detail = "用户登录成功";
    log.ipAddress = ipAddress;
    writeOperationLog(log);
    
    return Result<std::string, GatewayError>::ok(session.token);
}

Result<User, GatewayError> ProductionDoorController::validateToken(const std::string& token) {
    std::lock_guard<std::mutex> lock(authMutex_);
    
    auto it = sessions_.find(token);
    if (it == sessions_.end()) {
        return Result<User, GatewayError>::err(
            GatewayError::authenticationError("无效的Token"));
    }
    
    if (std::chrono::system_clock::now() > it->second.expiresAt) {
        sessions_.erase(it);
        return Result<User, GatewayError>::err(
            GatewayError::authenticationError("Token已过期"));
    }
    
    auto userIt = users_.find(it->second.userId);
    if (userIt == users_.end()) {
        return Result<User, GatewayError>::err(
            GatewayError::authenticationError("用户不存在"));
    }
    
    return Result<User, GatewayError>::ok(userIt->second);
}

void ProductionDoorController::logout(const std::string& token) {
    std::lock_guard<std::mutex> lock(authMutex_);
    sessions_.erase(token);
}

Result<void, GatewayError> ProductionDoorController::createUser(
    const std::string& username,
    const std::string& password,
    const std::string& role,
    const std::string& operatorUserId) {
    
    std::lock_guard<std::mutex> lock(authMutex_);
    
    // 检查用户名是否已存在
    for (const auto& pair : users_) {
        if (pair.second.username == username) {
            return Result<void, GatewayError>::err(
                GatewayError::configError("用户名已存在"));
        }
    }
    
    User user;
    user.id = "user_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    user.username = username;
    user.passwordHash = hashPassword(password);
    user.role = role;
    user.enabled = true;
    user.createdAt = std::chrono::system_clock::now();
    
    users_[user.id] = user;
    saveUsersToFile();
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> ProductionDoorController::changePassword(
    const std::string& userId,
    const std::string& oldPassword,
    const std::string& newPassword) {
    
    std::lock_guard<std::mutex> lock(authMutex_);
    
    auto it = users_.find(userId);
    if (it == users_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::authenticationError("用户不存在"));
    }
    
    if (it->second.passwordHash != hashPassword(oldPassword)) {
        return Result<void, GatewayError>::err(
            GatewayError::authenticationError("原密码错误"));
    }
    
    it->second.passwordHash = hashPassword(newPassword);
    saveUsersToFile();
    
    return Result<void, GatewayError>::ok();
}

std::vector<User> ProductionDoorController::getUsers() const {
    std::lock_guard<std::mutex> lock(authMutex_);
    std::vector<User> result;
    for (const auto& pair : users_) {
        User user = pair.second;
        user.passwordHash = "";  // 不返回密码哈希
        result.push_back(user);
    }
    return result;
}

// ==================== 回调设置 ====================

void ProductionDoorController::setStateChangeCallback(StateChangeCallback callback) {
    stateChangeCallback_ = std::move(callback);
}

void ProductionDoorController::setAlarmCallback(AlarmCallback callback) {
    alarmCallback_ = std::move(callback);
}

void ProductionDoorController::setConnectionCallback(ConnectionCallback callback) {
    connectionCallback_ = std::move(callback);
}

void ProductionDoorController::setLogCallback(LogCallback callback) {
    logCallback_ = std::move(callback);
}

// ==================== 内部线程 ====================

void ProductionDoorController::heartbeatThread() {
    while (running_) {
        std::this_thread::sleep_for(std::chrono::seconds(config_.heartbeatIntervalSec));
        
        if (!running_) break;
        
        if (connected_) {
            // 心跳检测：读取继电器状态
            auto result = driver_->readRelayStates();
            
            if (result.is_ok()) {
                lastHeartbeat_ = std::chrono::system_clock::now();
                
                // 更新继电器状态
                auto states = result.value();
                std::lock_guard<std::mutex> lock(stateMutex_);
                for (size_t i = 0; i < states.size() && i < channelStates_.size(); ++i) {
                    channelStates_[i].relayOn = states[i];
                }
            } else {
                // 心跳失败，标记断开
                bool wasConnected = connected_.exchange(false);
                if (wasConnected) {
                    addAlarm(AlarmType::CommunicationLost, 255, 
                        "RS485 通信中断: " + result.error().message());
                    if (connectionCallback_) {
                        connectionCallback_(false, result.error().message());
                    }
                    
                    // 触发重连
                    reconnectCv_.notify_one();
                }
            }
        }
    }
}

void ProductionDoorController::doorMonitorThread() {
    while (running_) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        
        if (!running_) break;
        
        if (connected_) {
            // 读取门磁状态
            auto diResult = driver_->readDigitalInputs();
            if (diResult.is_ok()) {
                auto diStates = diResult.value();
                
                std::lock_guard<std::mutex> lock(stateMutex_);
                
                for (size_t i = 0; i < diStates.size() && i < channelStates_.size(); ++i) {
                    bool wasOpen = channelStates_[i].doorSensorOpen;
                    bool nowOpen = diStates[i];
                    
                    channelStates_[i].doorSensorOpen = nowOpen;
                    
                    // 检测门打开
                    if (!wasOpen && nowOpen) {
                        channelStates_[i].doorOpenSince = std::chrono::steady_clock::now();
                        channelStates_[i].status = DoorStatus::Open;
                    }
                    
                    // 检测门关闭
                    if (wasOpen && !nowOpen) {
                        channelStates_[i].status = DoorStatus::Locked;
                    }
                    
                    // 检查门开超时
                    if (nowOpen) {
                        auto openDuration = std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::steady_clock::now() - channelStates_[i].doorOpenSince
                        ).count();
                        
                        if (openDuration >= config_.doorOpenTimeoutSec && 
                            channelStates_[i].status != DoorStatus::Timeout) {
                            channelStates_[i].status = DoorStatus::Timeout;
                            
                            // 释放锁后发送告警
                            std::string name = channelStates_[i].name;
                            std::thread([this, i, name, openDuration]() {
                                addAlarm(AlarmType::DoorOpenTimeout, i,
                                    name + " 已开启超过 " + std::to_string(openDuration) + " 秒，请检查");
                            }).detach();
                        }
                    }
                }
            }
            
            // 更新冷却期倒计时
            {
                std::lock_guard<std::mutex> lock(stateMutex_);
                for (auto& state : channelStates_) {
                    if (state.inCooldown && state.cooldownRemainingSec > 0) {
                        state.cooldownRemainingSec--;
                    }
                }
            }
        }
    }
}

void ProductionDoorController::reconnectThread() {
    while (running_) {
        std::unique_lock<std::mutex> lock(reconnectMutex_);
        reconnectCv_.wait(lock, [this]() {
            return !running_ || !connected_;
        });
        
        if (!running_) break;
        
        if (!connected_) {
            uint32_t attempts = 0;
            
            while (running_ && !connected_) {
                attempts++;
                reconnectCount_++;
                
                // 尝试重连
                driver_->disconnect();
                auto result = driver_->connect();
                
                if (result.is_ok()) {
                    connected_ = true;
                    lastHeartbeat_ = std::chrono::system_clock::now();
                    
                    addAlarm(AlarmType::CommunicationRestored, 255, 
                        "RS485 通信已恢复，重连次数: " + std::to_string(attempts));
                    
                    if (connectionCallback_) {
                        connectionCallback_(true, "Reconnected after " + std::to_string(attempts) + " attempts");
                    }
                    
                    break;
                }
                
                // 检查最大重连次数
                if (config_.maxReconnectAttempts > 0 && attempts >= config_.maxReconnectAttempts) {
                    break;
                }
                
                // 等待重连间隔
                std::this_thread::sleep_for(std::chrono::seconds(config_.reconnectIntervalSec));
            }
        }
    }
}

void ProductionDoorController::logWriterThread() {
    while (running_) {
        std::unique_lock<std::mutex> lock(logQueueMutex_);
        logQueueCv_.wait(lock, [this]() {
            return !running_ || !logQueue_.empty();
        });
        
        if (!running_ && logQueue_.empty()) break;
        
        while (!logQueue_.empty()) {
            OperationLog log = logQueue_.front();
            logQueue_.pop();
            lock.unlock();
            
            // 检查是否需要轮转日志
            std::string today = getCurrentDateStr();
            if (today != currentLogDate_) {
                if (logFile_.is_open()) {
                    logFile_.close();
                }
                currentLogDate_ = today;
                rotateLogs();
            }
            
            // 打开日志文件
            if (!logFile_.is_open()) {
                std::string logPath = config_.logDirectory + "/" + 
                    config_.logFilePrefix + "_" + currentLogDate_ + ".log";
                logFile_.open(logPath, std::ios::app);
            }
            
            // 写入日志
            if (logFile_.is_open()) {
                logFile_ << getCurrentTimeStr() << "|"
                         << log.userId << "|"
                         << log.action << "|"
                         << (int)log.channel << "|"
                         << (log.success ? "SUCCESS" : "FAILED") << "|"
                         << log.detail << "|"
                         << log.ipAddress << "\n";
                logFile_.flush();
            }
            
            // 触发回调
            if (logCallback_) {
                logCallback_(log);
            }
            
            lock.lock();
        }
    }
}

// ==================== 内部方法 ====================

void ProductionDoorController::updateChannelState(uint8_t channel) {
    // 已在其他方法中实现
}

void ProductionDoorController::checkDoorTimeout(uint8_t channel) {
    // 已在 doorMonitorThread 中实现
}

bool ProductionDoorController::verifyUnlockResult(uint8_t channel) {
    // 读取门磁状态验证门是否打开
    auto result = driver_->readDigitalInputs();
    if (!result.is_ok()) {
        return false;
    }
    
    auto states = result.value();
    if (channel < states.size()) {
        return states[channel];  // true = 门已打开
    }
    
    return false;
}

void ProductionDoorController::addAlarm(AlarmType type, uint8_t channel, const std::string& message) {
    AlarmRecord alarm;
    alarm.id = ++alarmIdCounter_;
    alarm.type = type;
    alarm.channel = channel;
    alarm.message = message;
    alarm.timestamp = std::chrono::system_clock::now();
    alarm.acknowledged = false;
    
    {
        std::lock_guard<std::mutex> lock(alarmMutex_);
        alarms_.push_back(alarm);
        
        // 限制告警历史数量
        if (alarms_.size() > 1000) {
            alarms_.erase(alarms_.begin(), alarms_.begin() + 100);
        }
    }
    
    // 触发回调
    if (alarmCallback_) {
        alarmCallback_(alarm);
    }
    
    // 写入日志
    OperationLog log;
    log.id = ++logIdCounter_;
    log.timestamp = alarm.timestamp;
    log.userId = "SYSTEM";
    log.action = "alarm_" + alarmTypeToString(type);
    log.channel = channel;
    log.success = true;
    log.detail = message;
    writeOperationLog(log);
}

void ProductionDoorController::writeOperationLog(const OperationLog& log) {
    {
        std::lock_guard<std::mutex> lock(logQueueMutex_);
        logQueue_.push(log);
    }
    logQueueCv_.notify_one();
}

void ProductionDoorController::loadUsersFromFile() {
    std::string usersFile = config_.logDirectory + "/users.dat";
    std::ifstream file(usersFile);
    if (!file.is_open()) return;
    
    std::string line;
    while (std::getline(file, line)) {
        // 简单的格式: id|username|passwordHash|role|enabled
        std::istringstream iss(line);
        std::string id, username, passwordHash, role, enabled;
        if (std::getline(iss, id, '|') &&
            std::getline(iss, username, '|') &&
            std::getline(iss, passwordHash, '|') &&
            std::getline(iss, role, '|') &&
            std::getline(iss, enabled, '|')) {
            
            User user;
            user.id = id;
            user.username = username;
            user.passwordHash = passwordHash;
            user.role = role;
            user.enabled = (enabled == "1");
            users_[id] = user;
        }
    }
}

void ProductionDoorController::saveUsersToFile() {
    std::string usersFile = config_.logDirectory + "/users.dat";
    std::ofstream file(usersFile);
    if (!file.is_open()) return;
    
    for (const auto& pair : users_) {
        const User& user = pair.second;
        file << user.id << "|"
             << user.username << "|"
             << user.passwordHash << "|"
             << user.role << "|"
             << (user.enabled ? "1" : "0") << "\n";
    }
}

std::string ProductionDoorController::hashPassword(const std::string& password) {
    // 简单的哈希实现（生产环境应使用更安全的方法如 bcrypt）
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(password.c_str()), 
           password.length(), hash);
    
    std::ostringstream oss;
    for (int i = 0; i < SHA256_DIGEST_LENGTH; ++i) {
        oss << std::hex << std::setfill('0') << std::setw(2) << (int)hash[i];
    }
    return oss.str();
}

std::string ProductionDoorController::generateToken() {
    static std::random_device rd;
    static std::mt19937_64 gen(rd());
    static std::uniform_int_distribution<uint64_t> dis;
    
    std::ostringstream oss;
    oss << std::hex << dis(gen) << dis(gen);
    return oss.str();
}

void ProductionDoorController::cleanExpiredSessions() {
    auto now = std::chrono::system_clock::now();
    for (auto it = sessions_.begin(); it != sessions_.end(); ) {
        if (now > it->second.expiresAt) {
            it = sessions_.erase(it);
        } else {
            ++it;
        }
    }
}

void ProductionDoorController::rotateLogs() {
    // 删除超过保留天数的日志
    try {
        auto now = std::chrono::system_clock::now();
        
        for (const auto& entry : fs::directory_iterator(config_.logDirectory)) {
            if (entry.is_regular_file()) {
                std::string filename = entry.path().filename().string();
                if (filename.find(config_.logFilePrefix) == 0 && filename.find(".log") != std::string::npos) {
                    auto lastWrite = fs::last_write_time(entry);
                    auto fileTime = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                        lastWrite - fs::file_time_type::clock::now() + now);
                    
                    auto age = std::chrono::duration_cast<std::chrono::hours>(now - fileTime).count() / 24;
                    if (age > config_.logRotateDays) {
                        fs::remove(entry);
                    }
                }
            }
        }
    } catch (const std::exception& e) {
        // 忽略日志轮转错误
    }
}

} // namespace gateway

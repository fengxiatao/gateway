#pragma once

/**
 * @file production_door_controller.hpp
 * @brief 生产级门禁控制器 - 包含所有生产环境必须的功能
 * 
 * 功能列表:
 * 1. 8通道门禁控制
 * 2. 断线自动重连 + 心跳检测
 * 3. 门开超时告警
 * 4. 操作日志持久化
 * 5. 开锁结果验证
 * 6. 用户认证系统
 * 7. WebSocket实时推送
 */

#include "gateway/device/waveshare_relay.hpp"
#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include <string>
#include <vector>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <functional>
#include <chrono>
#include <fstream>
#include <unordered_map>
#include <memory>

namespace gateway {

// ==================== 配置结构 ====================

/**
 * @brief 生产级门禁配置
 */
struct ProductionDoorConfig {
    // 继电器配置
    WaveshareRelayConfig relay;
    
    // 时序配置
    uint32_t unlockDurationMs = 3000;       // 默认开锁时长
    uint32_t cooldownMs = 2000;             // 冷却期
    uint32_t doorOpenTimeoutSec = 30;       // 门开超时告警阈值
    uint32_t verifyDelayMs = 500;           // 开锁后验证延迟
    
    // 连接监控配置
    uint32_t heartbeatIntervalSec = 5;      // 心跳间隔
    uint32_t reconnectIntervalSec = 5;      // 重连间隔
    uint32_t maxReconnectAttempts = 0;      // 最大重连次数 (0=无限)
    
    // 日志配置
    std::string logDirectory = "/var/log/gateway";
    std::string logFilePrefix = "door_access";
    uint32_t logRotateDays = 30;            // 日志保留天数
    
    // 门配置
    std::vector<std::string> doorNames = {
        "1楼大门", "2楼办公室A", "2楼办公室B", "3楼会议室",
        "3楼机房", "4楼总经理室", "地下车库入口", "地下车库出口"
    };
};

// ==================== 数据结构 ====================

/**
 * @brief 门状态
 */
enum class DoorStatus {
    Unknown,        // 未知
    Locked,         // 已锁定
    Unlocked,       // 已开锁
    Open,           // 门已打开 (通过门磁检测)
    Timeout,        // 开门超时
    Fault           // 故障
};

/**
 * @brief 告警类型
 */
enum class AlarmType {
    DoorOpenTimeout,        // 门开超时
    CommunicationLost,      // 通信中断
    CommunicationRestored,  // 通信恢复
    UnlockFailed,           // 开锁失败
    UnlockVerifyFailed,     // 开锁验证失败
    RelayFault,             // 继电器故障
    FireModeActivated,      // 消防模式激活
    SystemStartup,          // 系统启动
    SystemShutdown          // 系统关闭
};

/**
 * @brief 告警记录
 */
struct AlarmRecord {
    uint64_t id;
    AlarmType type;
    uint8_t channel;            // 相关通道 (255=全局)
    std::string message;
    std::chrono::system_clock::time_point timestamp;
    bool acknowledged;          // 是否已确认
};

/**
 * @brief 操作日志记录
 */
struct OperationLog {
    uint64_t id;
    std::chrono::system_clock::time_point timestamp;
    std::string userId;
    std::string userName;
    std::string action;         // unlock, lock, fire_mode, etc.
    uint8_t channel;
    bool success;
    std::string detail;
    std::string ipAddress;
};

/**
 * @brief 门通道完整状态
 */
struct DoorChannelState {
    uint8_t channel;
    std::string name;
    DoorStatus status;
    bool relayOn;               // 继电器状态
    bool doorSensorOpen;        // 门磁状态
    std::chrono::steady_clock::time_point lastUnlockTime;
    std::chrono::steady_clock::time_point doorOpenSince;
    uint32_t todayUnlockCount;
    uint32_t errorCount;
    bool inCooldown;
    uint32_t cooldownRemainingSec;
};

/**
 * @brief 系统状态
 */
struct SystemStatus {
    bool connected;
    std::string relayVersion;
    std::chrono::system_clock::time_point lastHeartbeat;
    uint64_t totalUnlockCount;
    uint64_t failedUnlockCount;
    uint32_t reconnectCount;
    std::chrono::system_clock::time_point startupTime;
};

// ==================== 回调定义 ====================

using StateChangeCallback = std::function<void(uint8_t channel, const DoorChannelState& state)>;
using AlarmCallback = std::function<void(const AlarmRecord& alarm)>;
using ConnectionCallback = std::function<void(bool connected, const std::string& message)>;
using LogCallback = std::function<void(const OperationLog& log)>;

// ==================== 用户认证 ====================

/**
 * @brief 用户信息
 */
struct User {
    std::string id;
    std::string username;
    std::string passwordHash;   // SHA256 哈希
    std::string role;           // admin, operator, viewer
    bool enabled;
    std::chrono::system_clock::time_point createdAt;
    std::chrono::system_clock::time_point lastLogin;
};

/**
 * @brief 会话信息
 */
struct Session {
    std::string token;
    std::string userId;
    std::string ipAddress;
    std::chrono::system_clock::time_point createdAt;
    std::chrono::system_clock::time_point expiresAt;
};

// ==================== 主控制器类 ====================

/**
 * @brief 生产级门禁控制器
 */
class ProductionDoorController {
public:
    ProductionDoorController();
    ~ProductionDoorController();
    
    // 禁止拷贝
    ProductionDoorController(const ProductionDoorController&) = delete;
    ProductionDoorController& operator=(const ProductionDoorController&) = delete;
    
    // ==================== 初始化 ====================
    
    Result<void, GatewayError> initialize(const ProductionDoorConfig& config);
    Result<void, GatewayError> start();
    void stop();
    bool isRunning() const;
    
    // ==================== 门控制 ====================
    
    /**
     * @brief 开锁请求
     * @param channel 通道号 (0-7)
     * @param userId 操作用户ID
     * @param durationMs 开锁时长 (0=使用默认)
     * @param ipAddress 操作来源IP
     * @return 操作结果
     */
    Result<void, GatewayError> unlock(
        uint8_t channel,
        const std::string& userId,
        uint32_t durationMs = 0,
        const std::string& ipAddress = "");
    
    /**
     * @brief 强制锁定
     */
    Result<void, GatewayError> forceLock(
        uint8_t channel,
        const std::string& userId,
        const std::string& ipAddress = "");
    
    /**
     * @brief 消防联动 - 全部开锁
     */
    Result<void, GatewayError> fireEmergencyUnlock(
        const std::string& userId,
        const std::string& ipAddress = "");
    
    /**
     * @brief 全部锁定
     */
    Result<void, GatewayError> lockAll(
        const std::string& userId,
        const std::string& ipAddress = "");
    
    // ==================== 状态查询 ====================
    
    DoorChannelState getChannelState(uint8_t channel) const;
    std::vector<DoorChannelState> getAllChannelStates() const;
    SystemStatus getSystemStatus() const;
    
    // ==================== 告警管理 ====================
    
    std::vector<AlarmRecord> getActiveAlarms() const;
    std::vector<AlarmRecord> getAlarmHistory(uint32_t limit = 100) const;
    void acknowledgeAlarm(uint64_t alarmId, const std::string& userId);
    
    // ==================== 日志查询 ====================
    
    std::vector<OperationLog> getOperationLogs(
        uint32_t limit = 100,
        const std::string& filterUserId = "",
        uint8_t filterChannel = 255) const;
    
    // ==================== 用户认证 ====================
    
    /**
     * @brief 用户登录
     * @return 成功返回Session Token
     */
    Result<std::string, GatewayError> login(
        const std::string& username,
        const std::string& password,
        const std::string& ipAddress);
    
    /**
     * @brief 验证Token
     */
    Result<User, GatewayError> validateToken(const std::string& token);
    
    /**
     * @brief 用户登出
     */
    void logout(const std::string& token);
    
    /**
     * @brief 创建用户
     */
    Result<void, GatewayError> createUser(
        const std::string& username,
        const std::string& password,
        const std::string& role,
        const std::string& operatorUserId);
    
    /**
     * @brief 修改密码
     */
    Result<void, GatewayError> changePassword(
        const std::string& userId,
        const std::string& oldPassword,
        const std::string& newPassword);
    
    /**
     * @brief 获取用户列表
     */
    std::vector<User> getUsers() const;
    
    // ==================== 回调设置 ====================
    
    void setStateChangeCallback(StateChangeCallback callback);
    void setAlarmCallback(AlarmCallback callback);
    void setConnectionCallback(ConnectionCallback callback);
    void setLogCallback(LogCallback callback);

private:
    // ==================== 内部线程 ====================
    
    void heartbeatThread();         // 心跳检测线程
    void doorMonitorThread();       // 门状态监控线程
    void reconnectThread();         // 断线重连线程
    void logWriterThread();         // 日志写入线程
    
    // ==================== 内部方法 ====================
    
    void updateChannelState(uint8_t channel);
    void checkDoorTimeout(uint8_t channel);
    bool verifyUnlockResult(uint8_t channel);
    void addAlarm(AlarmType type, uint8_t channel, const std::string& message);
    void writeOperationLog(const OperationLog& log);
    void loadUsersFromFile();
    void saveUsersToFile();
    std::string hashPassword(const std::string& password);
    std::string generateToken();
    void cleanExpiredSessions();
    void rotateLogs();
    
    // ==================== 成员变量 ====================
    
    ProductionDoorConfig config_;
    std::unique_ptr<WaveshareRelayDriver> driver_;
    
    // 运行状态
    std::atomic<bool> running_{false};
    std::atomic<bool> connected_{false};
    std::atomic<uint32_t> reconnectCount_{0};
    std::chrono::system_clock::time_point startupTime_;
    std::chrono::system_clock::time_point lastHeartbeat_;
    
    // 线程
    std::thread heartbeatThread_;
    std::thread doorMonitorThread_;
    std::thread reconnectThread_;
    std::thread logWriterThread_;
    std::condition_variable reconnectCv_;
    std::mutex reconnectMutex_;
    
    // 门状态
    std::vector<DoorChannelState> channelStates_;
    mutable std::mutex stateMutex_;
    
    // 告警
    std::vector<AlarmRecord> alarms_;
    std::atomic<uint64_t> alarmIdCounter_{0};
    mutable std::mutex alarmMutex_;
    
    // 操作日志
    std::queue<OperationLog> logQueue_;
    std::mutex logQueueMutex_;
    std::condition_variable logQueueCv_;
    std::atomic<uint64_t> logIdCounter_{0};
    std::ofstream logFile_;
    std::string currentLogDate_;
    
    // 用户和会话
    std::unordered_map<std::string, User> users_;           // userId -> User
    std::unordered_map<std::string, Session> sessions_;     // token -> Session
    mutable std::mutex authMutex_;
    
    // 统计
    std::atomic<uint64_t> totalUnlockCount_{0};
    std::atomic<uint64_t> failedUnlockCount_{0};
    
    // 回调
    StateChangeCallback stateChangeCallback_;
    AlarmCallback alarmCallback_;
    ConnectionCallback connectionCallback_;
    LogCallback logCallback_;
};

} // namespace gateway

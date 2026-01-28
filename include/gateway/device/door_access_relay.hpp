#pragma once

/**
 * @file door_access_relay.hpp
 * @brief RS485 继电器门禁控制器 - 生产级实现
 * 
 * 解决的问题：
 * 1. RS485 总线冲突 - 命令队列 + 互斥锁
 * 2. 通信超时/失败 - 重试机制 + 降级处理
 * 3. 频繁触发 - 防抖动 + 冷却时间
 * 4. 并发开门 - 请求队列 + 优先级
 * 5. 状态同步 - 定时轮询 + 事件通知
 * 6. 安全保护 - 开门超时 + 消防联动
 */

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/protocol/modbus_rtu_driver.hpp"
#include <string>
#include <vector>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <functional>
#include <chrono>
#include <unordered_map>

namespace gateway {

// ==================== 配置参数 ====================

/**
 * @brief 门禁继电器配置
 */
struct DoorAccessConfig {
    // RS485 通信配置
    std::string portName = "/dev/ttyUSB0";
    uint32_t baudRate = 9600;
    uint8_t slaveAddress = 1;           // Modbus 从站地址
    
    // 继电器配置
    uint8_t channelCount = 8;           // 通道数量
    uint16_t coilBaseAddress = 0x0000;  // 线圈起始地址
    
    // 时序配置 (毫秒)
    uint32_t unlockDurationMs = 3000;   // 开锁持续时间 (默认3秒)
    uint32_t minIntervalMs = 500;       // 最小操作间隔 (防抖动)
    uint32_t cooldownMs = 2000;         // 冷却时间 (同一门连续开锁)
    uint32_t commandTimeoutMs = 1000;   // 命令超时时间
    uint32_t maxRetryCount = 3;         // 最大重试次数
    uint32_t retryDelayMs = 100;        // 重试间隔
    
    // 安全配置
    uint32_t doorOpenTimeoutMs = 30000; // 门开超时告警 (30秒)
    bool enableFireMode = true;         // 消防联动模式
    bool failSafeUnlock = true;         // 故障时默认开锁 (安全优先)
    
    // 状态轮询配置
    uint32_t pollIntervalMs = 1000;     // 状态轮询间隔
    bool enableStatusPoll = true;       // 启用状态轮询
};

// ==================== 数据结构 ====================

/**
 * @brief 门状态
 */
enum class DoorState {
    Unknown,        // 未知
    Closed,         // 关闭
    Open,           // 打开
    Locked,         // 已锁定
    Unlocked,       // 已解锁
    Fault,          // 故障
    FireMode        // 消防模式 (强制开启)
};

/**
 * @brief 开锁请求优先级
 */
enum class UnlockPriority {
    Normal = 0,     // 普通 (刷卡)
    High = 1,       // 高优先级 (远程管理)
    Emergency = 2,  // 紧急 (消防联动)
    System = 3      // 系统级 (不可中断)
};

/**
 * @brief 开锁请求
 */
struct UnlockRequest {
    uint8_t channel;                    // 通道号 (0-7)
    UnlockPriority priority;            // 优先级
    uint32_t durationMs;                // 持续时间
    std::string requestId;              // 请求ID (用于追踪)
    std::string userId;                 // 用户ID
    std::chrono::steady_clock::time_point timestamp;
    
    // 优先级比较
    bool operator<(const UnlockRequest& other) const {
        return static_cast<int>(priority) < static_cast<int>(other.priority);
    }
};

/**
 * @brief 开锁结果
 */
struct UnlockResult {
    std::string requestId;
    uint8_t channel;
    bool success;
    std::string errorMessage;
    uint32_t retryCount;                // 实际重试次数
    uint32_t latencyMs;                 // 响应延迟
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief 门通道状态
 */
struct DoorChannelStatus {
    uint8_t channel;
    DoorState state;
    bool relayOn;                       // 继电器状态
    std::chrono::steady_clock::time_point lastUnlockTime;
    std::chrono::steady_clock::time_point lastStateChangeTime;
    uint32_t unlockCount;               // 今日开锁次数
    uint32_t errorCount;                // 错误次数
    std::string lastError;
};

// ==================== 回调定义 ====================

using UnlockResultCallback = std::function<void(const UnlockResult&)>;
using DoorStateCallback = std::function<void(uint8_t channel, DoorState state)>;
using AlarmCallback = std::function<void(uint8_t channel, const std::string& alarmType, const std::string& message)>;

// ==================== 主类 ====================

/**
 * @brief RS485 门禁继电器控制器
 * 
 * 线程安全，支持并发请求
 */
class DoorAccessRelayController {
public:
    DoorAccessRelayController();
    ~DoorAccessRelayController();
    
    // 禁止拷贝
    DoorAccessRelayController(const DoorAccessRelayController&) = delete;
    DoorAccessRelayController& operator=(const DoorAccessRelayController&) = delete;
    
    // ==================== 初始化 ====================
    
    /**
     * @brief 初始化控制器
     */
    Result<void, GatewayError> initialize(const DoorAccessConfig& config);
    
    /**
     * @brief 启动控制器
     */
    Result<void, GatewayError> start();
    
    /**
     * @brief 停止控制器
     */
    void stop();
    
    /**
     * @brief 是否运行中
     */
    bool isRunning() const;
    
    // ==================== 门控制 ====================
    
    /**
     * @brief 开锁请求 (异步)
     * @param channel 通道号 (0-7)
     * @param priority 优先级
     * @param durationMs 持续时间 (0=使用默认)
     * @param userId 用户ID (用于日志)
     * @return 请求ID
     */
    Result<std::string, GatewayError> unlock(
        uint8_t channel,
        UnlockPriority priority = UnlockPriority::Normal,
        uint32_t durationMs = 0,
        const std::string& userId = "");
    
    /**
     * @brief 开锁请求 (同步等待结果)
     */
    Result<UnlockResult, GatewayError> unlockSync(
        uint8_t channel,
        UnlockPriority priority = UnlockPriority::Normal,
        uint32_t durationMs = 0,
        const std::string& userId = "",
        uint32_t timeoutMs = 5000);
    
    /**
     * @brief 强制锁定 (紧急情况)
     */
    Result<void, GatewayError> forceLock(uint8_t channel);
    
    /**
     * @brief 全部开锁 (消防联动)
     */
    Result<void, GatewayError> unlockAll();
    
    /**
     * @brief 全部锁定
     */
    Result<void, GatewayError> lockAll();
    
    // ==================== 状态查询 ====================
    
    /**
     * @brief 获取通道状态
     */
    DoorChannelStatus getChannelStatus(uint8_t channel) const;
    
    /**
     * @brief 获取所有通道状态
     */
    std::vector<DoorChannelStatus> getAllChannelStatus() const;
    
    /**
     * @brief 刷新状态 (主动轮询)
     */
    Result<void, GatewayError> refreshStatus();
    
    // ==================== 回调设置 ====================
    
    void setUnlockResultCallback(UnlockResultCallback callback);
    void setDoorStateCallback(DoorStateCallback callback);
    void setAlarmCallback(AlarmCallback callback);
    
    // ==================== 统计信息 ====================
    
    struct Statistics {
        uint64_t totalRequests;         // 总请求数
        uint64_t successCount;          // 成功次数
        uint64_t failureCount;          // 失败次数
        uint64_t retryCount;            // 重试次数
        uint64_t timeoutCount;          // 超时次数
        uint64_t rejectedCount;         // 拒绝次数 (冷却期/防抖)
        double avgLatencyMs;            // 平均延迟
        uint64_t busCollisionCount;     // 总线冲突次数
    };
    
    Statistics getStatistics() const;
    void resetStatistics();

private:
    // ==================== 内部方法 ====================
    
    // 命令处理线程
    void commandWorkerThread();
    
    // 状态轮询线程
    void statusPollingThread();
    
    // 自动锁定线程 (开锁超时后自动锁定)
    void autoLockThread();
    
    // 执行单个开锁命令
    Result<void, GatewayError> executeUnlock(const UnlockRequest& request);
    
    // 执行 Modbus 命令 (带重试)
    Result<void, GatewayError> executeModbusCommand(
        uint8_t channel, bool state, uint32_t retryCount = 0);
    
    // 读取继电器状态
    Result<std::vector<bool>, GatewayError> readRelayStates();
    
    // 检查是否允许操作 (防抖动/冷却检查)
    bool canOperateChannel(uint8_t channel) const;
    
    // 生成请求ID
    std::string generateRequestId();
    
    // 更新统计
    void updateStatistics(bool success, uint32_t latencyMs, uint32_t retryCount);
    
    // ==================== 成员变量 ====================
    
    DoorAccessConfig config_;
    std::shared_ptr<ModbusRtuDriver> modbusDriver_;
    
    // 线程控制
    std::atomic<bool> running_{false};
    std::thread commandThread_;
    std::thread pollingThread_;
    std::thread autoLockThread_;
    
    // 命令队列 (优先级队列)
    std::priority_queue<UnlockRequest> requestQueue_;
    std::mutex queueMutex_;
    std::condition_variable queueCondition_;
    
    // 通道状态
    std::vector<DoorChannelStatus> channelStatus_;
    mutable std::mutex statusMutex_;
    
    // 待自动锁定的通道
    struct AutoLockTask {
        uint8_t channel;
        std::chrono::steady_clock::time_point lockTime;
    };
    std::vector<AutoLockTask> autoLockTasks_;
    std::mutex autoLockMutex_;
    std::condition_variable autoLockCondition_;
    
    // 请求结果缓存 (用于同步等待)
    std::unordered_map<std::string, UnlockResult> resultCache_;
    std::mutex resultMutex_;
    std::condition_variable resultCondition_;
    
    // 总线访问互斥 (防止总线冲突)
    std::mutex busMutex_;
    
    // 回调
    UnlockResultCallback unlockResultCallback_;
    DoorStateCallback doorStateCallback_;
    AlarmCallback alarmCallback_;
    
    // 统计
    Statistics statistics_;
    mutable std::mutex statsMutex_;
    
    // 请求ID计数器
    std::atomic<uint64_t> requestIdCounter_{0};
};

} // namespace gateway

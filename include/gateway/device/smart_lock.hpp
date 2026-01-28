#pragma once

#include "gateway/device/device_driver.hpp"
#include "gateway/bluetooth/bluetooth_driver.hpp"
#include <atomic>
#include <deque>

namespace gateway {

/**
 * @brief 门锁状态
 */
enum class LockState {
    Unknown,
    Locked,         // 已锁定
    Unlocked,       // 已解锁
    Jammed,         // 卡住
    Error           // 错误
};

inline const char* lockStateToString(LockState state) {
    switch (state) {
        case LockState::Locked:   return "locked";
        case LockState::Unlocked: return "unlocked";
        case LockState::Jammed:   return "jammed";
        case LockState::Error:    return "error";
        default:                  return "unknown";
    }
}

/**
 * @brief 开锁方式
 */
enum class UnlockMethod {
    Unknown,
    Bluetooth,      // 蓝牙
    Password,       // 密码
    Fingerprint,    // 指纹
    Card,           // 门卡
    Face,           // 人脸
    Remote,         // 远程
    Mechanical      // 机械钥匙
};

inline const char* unlockMethodToString(UnlockMethod method) {
    switch (method) {
        case UnlockMethod::Bluetooth:   return "bluetooth";
        case UnlockMethod::Password:    return "password";
        case UnlockMethod::Fingerprint: return "fingerprint";
        case UnlockMethod::Card:        return "card";
        case UnlockMethod::Face:        return "face";
        case UnlockMethod::Remote:      return "remote";
        case UnlockMethod::Mechanical:  return "mechanical";
        default:                        return "unknown";
    }
}

/**
 * @brief 开锁事件
 */
struct UnlockEvent {
    UnlockMethod method;
    std::string userId;                         // 用户 ID
    std::string userName;                       // 用户名称
    bool success = false;                       // 是否成功
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief 智能门锁状态
 */
struct SmartLockState {
    LockState lockState = LockState::Unknown;
    bool doorOpen = false;                      // 门是否打开
    uint8_t batteryLevel = 100;                 // 电池电量 (%)
    bool lowBattery = false;                    // 低电量警告
    bool antiPick = false;                      // 防撬警报
    int16_t rssi = 0;                           // 蓝牙信号强度
    std::chrono::system_clock::time_point lastUpdate;
};

/**
 * @brief 门锁事件回调
 */
using LockEventCallback = std::function<void(const UnlockEvent&)>;

/**
 * @brief 蓝牙智能门锁控制器
 * 
 * 通过 BLE GATT 协议与智能门锁通信
 * 支持远程开锁、状态查询、电量监控等功能
 * 
 * 典型 BLE 服务和特征:
 * - 门锁服务 UUID: 0000FFF0-0000-1000-8000-00805F9B34FB
 *   - 状态特征 UUID: 0000FFF1 (读取/通知)
 *   - 控制特征 UUID: 0000FFF2 (写入)
 *   - 电量特征 UUID: 0000FFF3 (读取)
 */
class SmartLockController : public IDeviceDriver {
public:
    /**
     * @brief 构造函数
     * @param deviceId 设备 ID
     * @param bluetoothDriver 蓝牙驱动实例
     */
    SmartLockController(
        const std::string& deviceId,
        std::shared_ptr<IBluetoothDriver> bluetoothDriver);
    ~SmartLockController() override;
    
    // IDeviceDriver 接口实现
    DeviceType deviceType() const override { return DeviceType::SmartLock; }
    const std::string& deviceId() const override { return deviceId_; }
    Result<void, GatewayError> initialize(const nlohmann::json& config) override;
    Result<void, GatewayError> start() override;
    void stop() override;
    bool isRunning() const override { return running_; }
    DeviceDriverStatus status() const override;
    Result<void, GatewayError> poll() override;
    nlohmann::json getState() const override;
    
    // ========================================================================
    // 门锁控制接口
    // ========================================================================
    
    /**
     * @brief 解锁
     */
    Result<void, GatewayError> unlock();
    
    /**
     * @brief 上锁
     */
    Result<void, GatewayError> lock();
    
    /**
     * @brief 使用密码解锁
     * @param password 密码
     */
    Result<void, GatewayError> unlockWithPassword(const std::string& password);
    
    /**
     * @brief 临时开锁 (开锁后自动上锁)
     * @param autoLockDelaySeconds 自动上锁延迟 (秒)
     */
    Result<void, GatewayError> temporaryUnlock(uint32_t autoLockDelaySeconds = 5);
    
    // ========================================================================
    // 密码管理
    // ========================================================================
    
    /**
     * @brief 添加密码
     * @param passwordId 密码 ID
     * @param password 密码
     * @param userName 用户名称
     */
    Result<void, GatewayError> addPassword(
        const std::string& passwordId,
        const std::string& password,
        const std::string& userName = "");
    
    /**
     * @brief 删除密码
     * @param passwordId 密码 ID
     */
    Result<void, GatewayError> deletePassword(const std::string& passwordId);
    
    /**
     * @brief 修改密码
     * @param passwordId 密码 ID
     * @param newPassword 新密码
     */
    Result<void, GatewayError> changePassword(
        const std::string& passwordId,
        const std::string& newPassword);
    
    // ========================================================================
    // 状态查询接口
    // ========================================================================
    
    /**
     * @brief 获取门锁状态
     */
    SmartLockState getLockState() const;
    
    /**
     * @brief 检查是否已锁定
     */
    bool isLocked() const;
    
    /**
     * @brief 检查门是否打开
     */
    bool isDoorOpen() const;
    
    /**
     * @brief 获取电池电量
     */
    uint8_t getBatteryLevel() const;
    
    /**
     * @brief 检查蓝牙是否已连接
     */
    bool isBluetoothConnected() const;
    
    // ========================================================================
    // 事件订阅
    // ========================================================================
    
    /**
     * @brief 订阅开锁事件
     * @param callback 事件回调
     * @return 订阅 ID
     */
    uint64_t subscribeEvent(LockEventCallback callback);
    
    /**
     * @brief 取消订阅
     * @param subscriptionId 订阅 ID
     */
    void unsubscribeEvent(uint64_t subscriptionId);
    
    /**
     * @brief 获取最近开锁事件
     * @param count 事件数量
     */
    std::vector<UnlockEvent> getRecentEvents(size_t count = 10) const;
    
    // ========================================================================
    // 配置接口
    // ========================================================================
    
    /**
     * @brief 设置蓝牙地址
     */
    void setBluetoothAddress(const std::string& address) { bleAddress_ = address; }
    
    /**
     * @brief 设置门锁名称
     */
    void setLockName(const std::string& name) { lockName_ = name; }
    
    /**
     * @brief 设置认证密钥 (用于加密通信)
     */
    void setAuthKey(const std::vector<uint8_t>& key) { authKey_ = key; }
    
    /**
     * @brief 配置 GATT UUID
     */
    void setServiceUuid(const std::string& uuid) { serviceUuid_ = uuid; }
    void setStatusCharUuid(const std::string& uuid) { statusCharUuid_ = uuid; }
    void setControlCharUuid(const std::string& uuid) { controlCharUuid_ = uuid; }
    void setBatteryCharUuid(const std::string& uuid) { batteryCharUuid_ = uuid; }

private:
    // 连接门锁
    Result<void, GatewayError> connectLock();
    
    // 断开连接
    void disconnectLock();
    
    // 发现服务
    Result<void, GatewayError> discoverServices();
    
    // 读取门锁状态
    Result<void, GatewayError> readLockStatus();
    
    // 读取电池电量
    Result<void, GatewayError> readBatteryLevel();
    
    // 发送控制命令
    Result<void, GatewayError> sendCommand(const std::vector<uint8_t>& command);
    
    // 处理状态通知
    void handleStatusNotification(const std::vector<uint8_t>& data);
    
    // 加密/解密数据 (如果门锁需要)
    std::vector<uint8_t> encryptData(const std::vector<uint8_t>& data);
    std::vector<uint8_t> decryptData(const std::vector<uint8_t>& data);
    
    // 通知事件
    void notifyEvent(const UnlockEvent& event);
    
    // 更新通信状态
    void updateCommunicationSuccess();
    void updateCommunicationError(const std::string& error);
    
    std::string deviceId_;
    std::string bleAddress_;
    std::string lockName_;
    std::shared_ptr<IBluetoothDriver> bluetoothDriver_;
    
    // GATT UUID 配置
    std::string serviceUuid_ = "0000FFF0-0000-1000-8000-00805F9B34FB";
    std::string statusCharUuid_ = "0000FFF1-0000-1000-8000-00805F9B34FB";
    std::string controlCharUuid_ = "0000FFF2-0000-1000-8000-00805F9B34FB";
    std::string batteryCharUuid_ = "0000FFF3-0000-1000-8000-00805F9B34FB";
    
    // 认证密钥
    std::vector<uint8_t> authKey_;
    
    // 状态
    SmartLockState state_;
    DeviceDriverStatus status_;
    mutable std::mutex stateMutex_;
    std::atomic<bool> running_{false};
    std::atomic<bool> connected_{false};
    
    // 命令定义
    static constexpr uint8_t CMD_UNLOCK = 0x01;
    static constexpr uint8_t CMD_LOCK = 0x02;
    static constexpr uint8_t CMD_STATUS = 0x03;
    static constexpr uint8_t CMD_SET_PASSWORD = 0x10;
    static constexpr uint8_t CMD_DELETE_PASSWORD = 0x11;
    
    // 事件历史
    static constexpr size_t MAX_EVENT_HISTORY = 100;
    std::deque<UnlockEvent> eventHistory_;
    mutable std::mutex eventMutex_;
    
    // 事件订阅
    std::unordered_map<uint64_t, LockEventCallback> eventCallbacks_;
    uint64_t nextCallbackId_ = 1;
    mutable std::mutex callbackMutex_;
};

} // namespace gateway

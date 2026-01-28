#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/model/device_template.hpp"
#include "gateway/model/data_point.hpp"
#include "gateway/protocol/protocol_driver.hpp"
#include "gateway/store/data_point_store.hpp"
#include "gateway/template/template_manager.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace gateway {

/**
 * @brief 设备状态枚举
 */
enum class DeviceStatus {
    Unknown,      // 未知状态
    Online,       // 在线
    Offline,      // 离线
    Connecting,   // 连接中
    Error         // 错误状态
};

/**
 * @brief 设备状态转字符串
 */
inline std::string deviceStatusToString(DeviceStatus status) {
    switch (status) {
        case DeviceStatus::Unknown: return "unknown";
        case DeviceStatus::Online: return "online";
        case DeviceStatus::Offline: return "offline";
        case DeviceStatus::Connecting: return "connecting";
        case DeviceStatus::Error: return "error";
        default: return "unknown";
    }
}

/**
 * @brief 设备实例
 * 表示一个具体的设备，关联到设备模板
 */
struct DeviceInstance {
    std::string id;                          // 设备唯一标识
    std::string name;                        // 设备名称
    TemplateId templateId;                   // 关联的模板 ID
    DeviceStatus status = DeviceStatus::Unknown;  // 设备状态
    std::chrono::system_clock::time_point lastSeen;  // 最后通信时间
    std::chrono::system_clock::time_point createdAt; // 创建时间
    uint32_t failureCount = 0;               // 连续失败次数
    std::string lastError;                   // 最后错误信息
    
    bool operator==(const DeviceInstance& other) const {
        return id == other.id;
    }
};

/**
 * @brief 设备 ID 类型别名
 */
using DeviceId = std::string;

/**
 * @brief 采集任务
 */
struct CollectionTask {
    DeviceId deviceId;
    std::string pointId;
    uint32_t intervalMs;
    std::chrono::steady_clock::time_point nextRun;
    uint8_t priority = 0;  // 0 = 最高优先级
    
    bool operator<(const CollectionTask& other) const {
        // 优先级高的先执行，相同优先级按时间排序
        if (priority != other.priority) {
            return priority < other.priority;
        }
        return nextRun < other.nextRun;
    }
};

/**
 * @brief 设备状态变化回调
 */
using DeviceStatusCallback = std::function<void(const DeviceId&, DeviceStatus, DeviceStatus)>;

/**
 * @brief 设备管理器接口
 */
class IDeviceManager {
public:
    virtual ~IDeviceManager() = default;
    
    // ========================================================================
    // 设备管理
    // ========================================================================
    
    /**
     * @brief 添加设备
     * @param id 设备 ID
     * @param name 设备名称
     * @param templateId 模板 ID
     * @return 添加结果
     */
    virtual Result<void, GatewayError> addDevice(
        const DeviceId& id, 
        const std::string& name,
        const TemplateId& templateId) = 0;
    
    /**
     * @brief 删除设备
     * @param id 设备 ID
     * @return 删除结果
     */
    virtual Result<void, GatewayError> removeDevice(const DeviceId& id) = 0;
    
    /**
     * @brief 获取设备实例
     * @param id 设备 ID
     * @return 设备实例指针，不存在返回 nullptr
     */
    virtual std::shared_ptr<DeviceInstance> getDevice(const DeviceId& id) = 0;
    
    /**
     * @brief 获取所有设备
     * @return 设备列表
     */
    virtual std::vector<std::shared_ptr<DeviceInstance>> getAllDevices() = 0;
    
    /**
     * @brief 获取指定模板的所有设备
     * @param templateId 模板 ID
     * @return 设备列表
     */
    virtual std::vector<std::shared_ptr<DeviceInstance>> getDevicesByTemplate(
        const TemplateId& templateId) = 0;
    
    /**
     * @brief 检查设备是否存在
     * @param id 设备 ID
     * @return 是否存在
     */
    virtual bool hasDevice(const DeviceId& id) const = 0;
    
    /**
     * @brief 获取设备数量
     * @return 设备数量
     */
    virtual size_t deviceCount() const = 0;
    
    // ========================================================================
    // 设备状态
    // ========================================================================
    
    /**
     * @brief 获取设备状态
     * @param id 设备 ID
     * @return 设备状态
     */
    virtual DeviceStatus getDeviceStatus(const DeviceId& id) = 0;
    
    /**
     * @brief 更新设备状态
     * @param id 设备 ID
     * @param status 新状态
     */
    virtual void updateDeviceStatus(const DeviceId& id, DeviceStatus status) = 0;
    
    /**
     * @brief 订阅设备状态变化
     * @param callback 回调函数
     * @return 订阅 ID
     */
    virtual uint64_t subscribeStatusChange(DeviceStatusCallback callback) = 0;
    
    /**
     * @brief 取消订阅
     * @param subscriptionId 订阅 ID
     */
    virtual void unsubscribeStatusChange(uint64_t subscriptionId) = 0;
    
    // ========================================================================
    // 数据采集
    // ========================================================================
    
    /**
     * @brief 启动数据采集
     * @return 启动结果
     */
    virtual Result<void, GatewayError> startCollection() = 0;
    
    /**
     * @brief 停止数据采集
     */
    virtual void stopCollection() = 0;
    
    /**
     * @brief 检查采集是否运行中
     * @return 是否运行中
     */
    virtual bool isCollectionRunning() const = 0;
    
    /**
     * @brief 手动触发设备数据采集
     * @param deviceId 设备 ID
     * @return 采集结果
     */
    virtual Result<std::vector<DataPointValue>, GatewayError> collectDevice(
        const DeviceId& deviceId) = 0;
    
    /**
     * @brief 写入数据点
     * @param deviceId 设备 ID
     * @param pointId 数据点 ID
     * @param value 值
     * @return 写入结果
     */
    virtual Result<void, GatewayError> writeDataPoint(
        const DeviceId& deviceId,
        const std::string& pointId,
        const Value& value) = 0;
};


/**
 * @brief 设备管理器实现
 * 
 * 负责设备实例管理、状态跟踪和数据采集调度
 */
class DeviceManager : public IDeviceManager {
public:
    /**
     * @brief 构造函数
     * @param templateManager 模板管理器
     * @param dataStore 数据点存储
     * @param offlineThresholdMs 离线判定阈值（毫秒），默认 30 秒
     * @param maxRetryCount 最大重试次数，默认 3 次
     */
    DeviceManager(
        std::shared_ptr<ITemplateManager> templateManager,
        std::shared_ptr<IDataPointStore> dataStore,
        uint32_t offlineThresholdMs = 30000,
        uint32_t maxRetryCount = 3);
    
    ~DeviceManager() override;
    
    // 禁止拷贝
    DeviceManager(const DeviceManager&) = delete;
    DeviceManager& operator=(const DeviceManager&) = delete;
    
    // ========================================================================
    // IDeviceManager 接口实现
    // ========================================================================
    
    Result<void, GatewayError> addDevice(
        const DeviceId& id, 
        const std::string& name,
        const TemplateId& templateId) override;
    
    Result<void, GatewayError> removeDevice(const DeviceId& id) override;
    
    std::shared_ptr<DeviceInstance> getDevice(const DeviceId& id) override;
    
    std::vector<std::shared_ptr<DeviceInstance>> getAllDevices() override;
    
    std::vector<std::shared_ptr<DeviceInstance>> getDevicesByTemplate(
        const TemplateId& templateId) override;
    
    bool hasDevice(const DeviceId& id) const override;
    
    size_t deviceCount() const override;
    
    DeviceStatus getDeviceStatus(const DeviceId& id) override;
    
    void updateDeviceStatus(const DeviceId& id, DeviceStatus status) override;
    
    uint64_t subscribeStatusChange(DeviceStatusCallback callback) override;
    
    void unsubscribeStatusChange(uint64_t subscriptionId) override;
    
    Result<void, GatewayError> startCollection() override;
    
    void stopCollection() override;
    
    bool isCollectionRunning() const override;
    
    Result<std::vector<DataPointValue>, GatewayError> collectDevice(
        const DeviceId& deviceId) override;
    
    Result<void, GatewayError> writeDataPoint(
        const DeviceId& deviceId,
        const std::string& pointId,
        const Value& value) override;
    
    // ========================================================================
    // 扩展功能
    // ========================================================================
    
    /**
     * @brief 设置离线判定阈值
     * @param thresholdMs 阈值（毫秒）
     */
    void setOfflineThreshold(uint32_t thresholdMs);
    
    /**
     * @brief 获取离线判定阈值
     * @return 阈值（毫秒）
     */
    uint32_t getOfflineThreshold() const;
    
    /**
     * @brief 设置最大重试次数
     * @param count 重试次数
     */
    void setMaxRetryCount(uint32_t count);
    
    /**
     * @brief 获取最大重试次数
     * @return 重试次数
     */
    uint32_t getMaxRetryCount() const;
    
    /**
     * @brief 获取在线设备数量
     * @return 在线设备数量
     */
    size_t onlineDeviceCount() const;
    
    /**
     * @brief 获取离线设备数量
     * @return 离线设备数量
     */
    size_t offlineDeviceCount() const;
    
    /**
     * @brief 检查设备离线状态
     * 检查所有设备，将超时未通信的设备标记为离线
     */
    void checkOfflineDevices();

private:
    // 获取或创建协议驱动
    std::shared_ptr<IProtocolDriver> getOrCreateDriver(const DeviceId& deviceId);
    
    // 采集线程函数
    void collectionThreadFunc();
    
    // 执行单个采集任务
    void executeCollectionTask(const CollectionTask& task);
    
    // 调度采集任务
    void scheduleCollectionTasks(const DeviceId& deviceId);
    
    // 移除设备的采集任务
    void removeCollectionTasks(const DeviceId& deviceId);
    
    // 通知状态变化
    void notifyStatusChange(const DeviceId& id, DeviceStatus oldStatus, DeviceStatus newStatus);
    
    // 处理通信成功
    void handleCommunicationSuccess(const DeviceId& deviceId);
    
    // 处理通信失败
    void handleCommunicationFailure(const DeviceId& deviceId, const std::string& error);
    
    // 依赖组件
    std::shared_ptr<ITemplateManager> templateManager_;
    std::shared_ptr<IDataPointStore> dataStore_;
    
    // 设备存储
    mutable std::mutex deviceMutex_;
    std::unordered_map<DeviceId, std::shared_ptr<DeviceInstance>> devices_;
    
    // 协议驱动缓存
    mutable std::mutex driverMutex_;
    std::unordered_map<DeviceId, std::shared_ptr<IProtocolDriver>> drivers_;
    
    // 状态订阅
    mutable std::mutex callbackMutex_;
    std::unordered_map<uint64_t, DeviceStatusCallback> statusCallbacks_;
    uint64_t nextCallbackId_ = 1;
    
    // 采集调度
    mutable std::mutex taskMutex_;
    std::vector<CollectionTask> collectionTasks_;
    std::condition_variable taskCondition_;
    
    // 采集线程
    std::thread collectionThread_;
    std::atomic<bool> collectionRunning_{false};
    std::atomic<bool> stopRequested_{false};
    
    // 配置参数
    std::atomic<uint32_t> offlineThresholdMs_;
    std::atomic<uint32_t> maxRetryCount_;
};

} // namespace gateway

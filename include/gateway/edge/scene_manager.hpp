#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/edge/linkage_engine.hpp"
#include "gateway/model/data_types.hpp"

#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <functional>
#include <nlohmann/json.hpp>

namespace gateway {

/**
 * @brief 场景动作类型
 */
enum class SceneActionType {
    SetDeviceState,     // 设置设备状态
    Delay,              // 延时
    Conditional,        // 条件判断
    Notify,             // 发送通知
    CallApi,            // 调用 API
    ExecuteScene        // 执行另一个场景
};

/**
 * @brief 场景动作
 */
struct SceneAction {
    std::string id;
    SceneActionType type;
    std::string deviceId;                   // 设备 ID
    std::string propertyId;                 // 属性 ID
    Value value;                            // 目标值
    uint32_t delayMs = 0;                   // 延时 (毫秒)
    std::string targetSceneId;              // 目标场景 ID (用于 ExecuteScene)
    nlohmann::json extra;                   // 额外配置
};

/**
 * @brief 场景触发方式
 */
enum class SceneTriggerType {
    Manual,             // 手动触发
    Schedule,           // 定时触发
    DeviceState,        // 设备状态触发
    Event,              // 事件触发
    Geofence            // 地理围栏触发
};

/**
 * @brief 场景触发条件
 */
struct SceneTrigger {
    SceneTriggerType type;
    std::string deviceId;                   // 设备 ID (设备状态触发)
    std::string propertyId;                 // 属性 ID
    LinkageOperator op;                     // 比较操作符
    Value threshold;                        // 阈值
    std::string schedule;                   // 定时表达式 (cron 格式)
    std::string eventType;                  // 事件类型
    nlohmann::json extra;
};

/**
 * @brief 场景定义
 */
struct Scene {
    std::string id;                         // 场景 ID
    std::string name;                       // 场景名称
    std::string description;                // 描述
    std::string icon;                       // 图标
    std::vector<SceneTrigger> triggers;     // 触发条件 (任一满足即触发)
    std::vector<SceneAction> actions;       // 动作列表 (按顺序执行)
    bool enabled = true;                    // 是否启用
    std::chrono::system_clock::time_point createdAt;
    std::chrono::system_clock::time_point updatedAt;
};

/**
 * @brief 场景执行结果
 */
struct SceneExecutionResult {
    std::string sceneId;
    std::string sceneName;
    bool success;
    std::vector<std::pair<std::string, bool>> actionResults;  // action_id -> success
    std::chrono::system_clock::time_point timestamp;
    std::string errorMessage;
};

/**
 * @brief 场景执行回调
 */
using SceneExecutionCallback = std::function<void(const SceneExecutionResult&)>;

/**
 * @brief 设备控制回调
 */
using DeviceControlCallback = std::function<Result<void, GatewayError>(
    const std::string& deviceId, 
    const std::string& propertyId, 
    const Value& value)>;

/**
 * @brief 场景管理器
 * 
 * 功能:
 * - 场景定义和管理
 * - 场景触发条件监控
 * - 场景动作执行
 * - 与联动引擎集成
 */
class SceneManager {
public:
    SceneManager();
    ~SceneManager();
    
    /**
     * @brief 初始化
     * @param linkageEngine 联动引擎 (可选)
     */
    Result<void, GatewayError> initialize(std::shared_ptr<LinkageEngine> linkageEngine = nullptr);
    
    /**
     * @brief 关闭
     */
    void shutdown();
    
    // ========================================================================
    // 场景管理
    // ========================================================================
    
    /**
     * @brief 添加场景
     */
    Result<void, GatewayError> addScene(const Scene& scene);
    
    /**
     * @brief 更新场景
     */
    Result<void, GatewayError> updateScene(const Scene& scene);
    
    /**
     * @brief 删除场景
     */
    Result<void, GatewayError> removeScene(const std::string& sceneId);
    
    /**
     * @brief 获取场景
     */
    std::optional<Scene> getScene(const std::string& sceneId) const;
    
    /**
     * @brief 获取所有场景
     */
    std::vector<Scene> getAllScenes() const;
    
    /**
     * @brief 获取场景数量
     */
    size_t sceneCount() const;
    
    /**
     * @brief 启用/禁用场景
     */
    void setSceneEnabled(const std::string& sceneId, bool enabled);
    
    // ========================================================================
    // 场景执行
    // ========================================================================
    
    /**
     * @brief 手动执行场景
     * @param sceneId 场景 ID
     */
    Result<SceneExecutionResult, GatewayError> executeScene(const std::string& sceneId);
    
    /**
     * @brief 更新设备状态 (用于触发检测)
     * @param deviceId 设备 ID
     * @param propertyId 属性 ID
     * @param value 值
     */
    void updateDeviceState(const std::string& deviceId, const std::string& propertyId, const Value& value);
    
    /**
     * @brief 处理事件 (用于事件触发)
     * @param eventType 事件类型
     * @param eventData 事件数据
     */
    void handleEvent(const std::string& eventType, const nlohmann::json& eventData);
    
    /**
     * @brief 检查定时触发 (应在定时器中调用)
     */
    void checkScheduleTriggers();
    
    // ========================================================================
    // 回调设置
    // ========================================================================
    
    /**
     * @brief 设置设备控制回调
     */
    void setDeviceControlCallback(DeviceControlCallback callback);
    
    /**
     * @brief 设置场景执行回调
     */
    void setExecutionCallback(SceneExecutionCallback callback);
    
    /**
     * @brief 设置通知回调
     */
    using NotifyCallback = std::function<void(const std::string& title, const std::string& message)>;
    void setNotifyCallback(NotifyCallback callback);
    
    // ========================================================================
    // 预定义场景模板
    // ========================================================================
    
    /**
     * @brief 创建"回家"场景
     */
    static Scene createHomeScene(
        const std::string& id,
        const std::vector<std::string>& lightIds,
        const std::string& acId = "",
        const std::string& curtainId = "");
    
    /**
     * @brief 创建"离家"场景
     */
    static Scene createAwayScene(
        const std::string& id,
        const std::vector<std::string>& lightIds,
        const std::string& acId = "",
        const std::string& curtainId = "");
    
    /**
     * @brief 创建"睡眠"场景
     */
    static Scene createSleepScene(
        const std::string& id,
        const std::vector<std::string>& lightIds,
        const std::string& acId = "",
        const std::string& curtainId = "");

private:
    // 检查触发条件
    bool checkTrigger(const SceneTrigger& trigger) const;
    
    // 检查设备状态触发
    bool checkDeviceStateTrigger(const SceneTrigger& trigger) const;
    
    // 检查定时触发
    bool checkScheduleTrigger(const SceneTrigger& trigger) const;
    
    // 执行单个动作
    Result<void, GatewayError> executeAction(const SceneAction& action);
    
    // 执行设备状态设置
    Result<void, GatewayError> executeSetDeviceState(const SceneAction& action);
    
    // 执行延时
    void executeDelay(uint32_t delayMs);
    
    // 执行通知
    void executeNotify(const SceneAction& action);
    
    // 检查所有场景的设备状态触发
    void checkDeviceStateTriggers(const std::string& deviceId, const std::string& propertyId);
    
    std::shared_ptr<LinkageEngine> linkageEngine_;
    
    mutable std::mutex sceneMutex_;
    std::unordered_map<std::string, Scene> scenes_;
    
    // 设备状态缓存
    mutable std::mutex stateMutex_;
    std::unordered_map<std::string, std::unordered_map<std::string, Value>> deviceStates_;  // deviceId -> (propertyId -> value)
    
    // 回调
    DeviceControlCallback deviceControlCallback_;
    SceneExecutionCallback executionCallback_;
    NotifyCallback notifyCallback_;
};

} // namespace gateway

#include "gateway/edge/scene_manager.hpp"
#include <thread>

namespace gateway {

SceneManager::SceneManager() = default;

SceneManager::~SceneManager() {
    shutdown();
}

Result<void, GatewayError> SceneManager::initialize(std::shared_ptr<LinkageEngine> linkageEngine) {
    linkageEngine_ = linkageEngine;
    return Result<void, GatewayError>::ok();
}

void SceneManager::shutdown() {
    linkageEngine_.reset();
}

Result<void, GatewayError> SceneManager::addScene(const Scene& scene) {
    std::lock_guard<std::mutex> lock(sceneMutex_);
    
    if (scenes_.find(scene.id) != scenes_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Scene already exists: " + scene.id));
    }
    
    scenes_[scene.id] = scene;
    scenes_[scene.id].createdAt = std::chrono::system_clock::now();
    scenes_[scene.id].updatedAt = scenes_[scene.id].createdAt;
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> SceneManager::updateScene(const Scene& scene) {
    std::lock_guard<std::mutex> lock(sceneMutex_);
    
    auto it = scenes_.find(scene.id);
    if (it == scenes_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Scene not found: " + scene.id));
    }
    
    auto createdAt = it->second.createdAt;
    scenes_[scene.id] = scene;
    scenes_[scene.id].createdAt = createdAt;
    scenes_[scene.id].updatedAt = std::chrono::system_clock::now();
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> SceneManager::removeScene(const std::string& sceneId) {
    std::lock_guard<std::mutex> lock(sceneMutex_);
    
    auto it = scenes_.find(sceneId);
    if (it == scenes_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Scene not found: " + sceneId));
    }
    
    scenes_.erase(it);
    return Result<void, GatewayError>::ok();
}

std::optional<Scene> SceneManager::getScene(const std::string& sceneId) const {
    std::lock_guard<std::mutex> lock(sceneMutex_);
    
    auto it = scenes_.find(sceneId);
    if (it != scenes_.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::vector<Scene> SceneManager::getAllScenes() const {
    std::lock_guard<std::mutex> lock(sceneMutex_);
    
    std::vector<Scene> result;
    result.reserve(scenes_.size());
    
    for (const auto& [_, scene] : scenes_) {
        result.push_back(scene);
    }
    
    return result;
}

size_t SceneManager::sceneCount() const {
    std::lock_guard<std::mutex> lock(sceneMutex_);
    return scenes_.size();
}

void SceneManager::setSceneEnabled(const std::string& sceneId, bool enabled) {
    std::lock_guard<std::mutex> lock(sceneMutex_);
    
    auto it = scenes_.find(sceneId);
    if (it != scenes_.end()) {
        it->second.enabled = enabled;
        it->second.updatedAt = std::chrono::system_clock::now();
    }
}

Result<SceneExecutionResult, GatewayError> SceneManager::executeScene(const std::string& sceneId) {
    Scene scene;
    {
        std::lock_guard<std::mutex> lock(sceneMutex_);
        auto it = scenes_.find(sceneId);
        if (it == scenes_.end()) {
            return Result<SceneExecutionResult, GatewayError>::err(
                GatewayError::configError("Scene not found: " + sceneId));
        }
        scene = it->second;
    }
    
    SceneExecutionResult result;
    result.sceneId = scene.id;
    result.sceneName = scene.name;
    result.success = true;
    result.timestamp = std::chrono::system_clock::now();
    
    // 按顺序执行动作
    for (const auto& action : scene.actions) {
        auto actionResult = executeAction(action);
        
        bool actionSuccess = actionResult.is_ok();
        result.actionResults.emplace_back(action.id, actionSuccess);
        
        if (!actionSuccess) {
            result.success = false;
            result.errorMessage = actionResult.error().message();
            // 继续执行后续动作，不中断
        }
    }
    
    // 通知回调
    if (executionCallback_) {
        executionCallback_(result);
    }
    
    return Result<SceneExecutionResult, GatewayError>::ok(result);
}

void SceneManager::updateDeviceState(const std::string& deviceId, const std::string& propertyId, const Value& value) {
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        deviceStates_[deviceId][propertyId] = value;
    }
    
    // 检查设备状态触发
    checkDeviceStateTriggers(deviceId, propertyId);
}

void SceneManager::handleEvent(const std::string& eventType, const nlohmann::json& eventData) {
    std::vector<std::string> scenesToExecute;
    
    {
        std::lock_guard<std::mutex> lock(sceneMutex_);
        
        for (const auto& [id, scene] : scenes_) {
            if (!scene.enabled) continue;
            
            for (const auto& trigger : scene.triggers) {
                if (trigger.type == SceneTriggerType::Event && trigger.eventType == eventType) {
                    scenesToExecute.push_back(id);
                    break;
                }
            }
        }
    }
    
    // 执行触发的场景
    for (const auto& sceneId : scenesToExecute) {
        executeScene(sceneId);
    }
    
    (void)eventData;  // 可用于更复杂的条件判断
}

void SceneManager::checkScheduleTriggers() {
    // TODO: 实现定时触发检查
    // 需要解析 cron 表达式并与当前时间比较
}

void SceneManager::setDeviceControlCallback(DeviceControlCallback callback) {
    deviceControlCallback_ = std::move(callback);
}

void SceneManager::setExecutionCallback(SceneExecutionCallback callback) {
    executionCallback_ = std::move(callback);
}

void SceneManager::setNotifyCallback(NotifyCallback callback) {
    notifyCallback_ = std::move(callback);
}

Scene SceneManager::createHomeScene(
    const std::string& id,
    const std::vector<std::string>& lightIds,
    const std::string& acId,
    const std::string& curtainId) {
    
    Scene scene;
    scene.id = id;
    scene.name = "回家";
    scene.description = "回家时自动开灯、开空调、开窗帘";
    scene.icon = "home";
    
    // 手动触发
    SceneTrigger trigger;
    trigger.type = SceneTriggerType::Manual;
    scene.triggers.push_back(trigger);
    
    // 开灯动作
    int actionIdx = 0;
    for (const auto& lightId : lightIds) {
        SceneAction action;
        action.id = "action_" + std::to_string(actionIdx++);
        action.type = SceneActionType::SetDeviceState;
        action.deviceId = lightId;
        action.propertyId = "power";
        action.value = true;
        scene.actions.push_back(action);
    }
    
    // 开空调
    if (!acId.empty()) {
        SceneAction acAction;
        acAction.id = "action_" + std::to_string(actionIdx++);
        acAction.type = SceneActionType::SetDeviceState;
        acAction.deviceId = acId;
        acAction.propertyId = "power";
        acAction.value = true;
        scene.actions.push_back(acAction);
        
        // 设置温度
        SceneAction tempAction;
        tempAction.id = "action_" + std::to_string(actionIdx++);
        tempAction.type = SceneActionType::SetDeviceState;
        tempAction.deviceId = acId;
        tempAction.propertyId = "target_temp";
        tempAction.value = 26.0;
        scene.actions.push_back(tempAction);
    }
    
    // 开窗帘
    if (!curtainId.empty()) {
        SceneAction curtainAction;
        curtainAction.id = "action_" + std::to_string(actionIdx++);
        curtainAction.type = SceneActionType::SetDeviceState;
        curtainAction.deviceId = curtainId;
        curtainAction.propertyId = "position";
        curtainAction.value = int64_t(100);  // 全开
        scene.actions.push_back(curtainAction);
    }
    
    return scene;
}

Scene SceneManager::createAwayScene(
    const std::string& id,
    const std::vector<std::string>& lightIds,
    const std::string& acId,
    const std::string& curtainId) {
    
    Scene scene;
    scene.id = id;
    scene.name = "离家";
    scene.description = "离家时自动关灯、关空调、关窗帘";
    scene.icon = "away";
    
    // 手动触发
    SceneTrigger trigger;
    trigger.type = SceneTriggerType::Manual;
    scene.triggers.push_back(trigger);
    
    int actionIdx = 0;
    
    // 关灯
    for (const auto& lightId : lightIds) {
        SceneAction action;
        action.id = "action_" + std::to_string(actionIdx++);
        action.type = SceneActionType::SetDeviceState;
        action.deviceId = lightId;
        action.propertyId = "power";
        action.value = false;
        scene.actions.push_back(action);
    }
    
    // 关空调
    if (!acId.empty()) {
        SceneAction acAction;
        acAction.id = "action_" + std::to_string(actionIdx++);
        acAction.type = SceneActionType::SetDeviceState;
        acAction.deviceId = acId;
        acAction.propertyId = "power";
        acAction.value = false;
        scene.actions.push_back(acAction);
    }
    
    // 关窗帘
    if (!curtainId.empty()) {
        SceneAction curtainAction;
        curtainAction.id = "action_" + std::to_string(actionIdx++);
        curtainAction.type = SceneActionType::SetDeviceState;
        curtainAction.deviceId = curtainId;
        curtainAction.propertyId = "position";
        curtainAction.value = int64_t(0);  // 全关
        scene.actions.push_back(curtainAction);
    }
    
    return scene;
}

Scene SceneManager::createSleepScene(
    const std::string& id,
    const std::vector<std::string>& lightIds,
    const std::string& acId,
    const std::string& curtainId) {
    
    Scene scene;
    scene.id = id;
    scene.name = "睡眠";
    scene.description = "睡眠模式：关灯、空调睡眠模式、关窗帘";
    scene.icon = "sleep";
    
    // 手动触发
    SceneTrigger trigger;
    trigger.type = SceneTriggerType::Manual;
    scene.triggers.push_back(trigger);
    
    int actionIdx = 0;
    
    // 关灯
    for (const auto& lightId : lightIds) {
        SceneAction action;
        action.id = "action_" + std::to_string(actionIdx++);
        action.type = SceneActionType::SetDeviceState;
        action.deviceId = lightId;
        action.propertyId = "power";
        action.value = false;
        scene.actions.push_back(action);
    }
    
    // 空调睡眠模式
    if (!acId.empty()) {
        SceneAction sleepAction;
        sleepAction.id = "action_" + std::to_string(actionIdx++);
        sleepAction.type = SceneActionType::SetDeviceState;
        sleepAction.deviceId = acId;
        sleepAction.propertyId = "sleep_mode";
        sleepAction.value = true;
        scene.actions.push_back(sleepAction);
    }
    
    // 关窗帘
    if (!curtainId.empty()) {
        SceneAction curtainAction;
        curtainAction.id = "action_" + std::to_string(actionIdx++);
        curtainAction.type = SceneActionType::SetDeviceState;
        curtainAction.deviceId = curtainId;
        curtainAction.propertyId = "position";
        curtainAction.value = int64_t(0);
        scene.actions.push_back(curtainAction);
    }
    
    return scene;
}

bool SceneManager::checkTrigger(const SceneTrigger& trigger) const {
    switch (trigger.type) {
        case SceneTriggerType::Manual:
            return false;  // 手动触发需要显式调用
        case SceneTriggerType::DeviceState:
            return checkDeviceStateTrigger(trigger);
        case SceneTriggerType::Schedule:
            return checkScheduleTrigger(trigger);
        default:
            return false;
    }
}

bool SceneManager::checkDeviceStateTrigger(const SceneTrigger& trigger) const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    
    auto deviceIt = deviceStates_.find(trigger.deviceId);
    if (deviceIt == deviceStates_.end()) {
        return false;
    }
    
    auto propIt = deviceIt->second.find(trigger.propertyId);
    if (propIt == deviceIt->second.end()) {
        return false;
    }
    
    return LinkageConditionEvaluator::compareValues(propIt->second, trigger.op, trigger.threshold);
}

bool SceneManager::checkScheduleTrigger(const SceneTrigger& trigger) const {
    // TODO: 实现 cron 表达式解析和比较
    (void)trigger;
    return false;
}

Result<void, GatewayError> SceneManager::executeAction(const SceneAction& action) {
    switch (action.type) {
        case SceneActionType::SetDeviceState:
            return executeSetDeviceState(action);
        case SceneActionType::Delay:
            executeDelay(action.delayMs);
            return Result<void, GatewayError>::ok();
        case SceneActionType::Notify:
            executeNotify(action);
            return Result<void, GatewayError>::ok();
        case SceneActionType::ExecuteScene: {
            auto result = executeScene(action.targetSceneId);
            if (!result.is_ok()) {
                return Result<void, GatewayError>::err(result.error());
            }
            return Result<void, GatewayError>::ok();
        }
        default:
            return Result<void, GatewayError>::err(
                GatewayError::configError("Unknown action type"));
    }
}

Result<void, GatewayError> SceneManager::executeSetDeviceState(const SceneAction& action) {
    if (!deviceControlCallback_) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Device control callback not set"));
    }
    
    return deviceControlCallback_(action.deviceId, action.propertyId, action.value);
}

void SceneManager::executeDelay(uint32_t delayMs) {
    std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
}

void SceneManager::executeNotify(const SceneAction& action) {
    if (notifyCallback_) {
        std::string title = action.extra.value("title", "场景通知");
        std::string message = action.extra.value("message", "场景已执行");
        notifyCallback_(title, message);
    }
}

void SceneManager::checkDeviceStateTriggers(const std::string& deviceId, const std::string& propertyId) {
    std::vector<std::string> scenesToExecute;
    
    {
        std::lock_guard<std::mutex> lock(sceneMutex_);
        
        for (const auto& [id, scene] : scenes_) {
            if (!scene.enabled) continue;
            
            for (const auto& trigger : scene.triggers) {
                if (trigger.type == SceneTriggerType::DeviceState &&
                    trigger.deviceId == deviceId &&
                    trigger.propertyId == propertyId &&
                    checkDeviceStateTrigger(trigger)) {
                    scenesToExecute.push_back(id);
                    break;
                }
            }
        }
    }
    
    // 执行触发的场景
    for (const auto& sceneId : scenesToExecute) {
        executeScene(sceneId);
    }
}

} // namespace gateway

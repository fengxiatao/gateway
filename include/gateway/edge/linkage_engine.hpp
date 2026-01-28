#pragma once

#include "gateway/model/rules.hpp"
#include "gateway/model/data_types.hpp"
#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"

#include <chrono>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <functional>
#include <vector>

namespace gateway {

/**
 * @brief 联动动作执行结果
 */
struct LinkageActionResult {
    std::string ruleId;
    std::string actionTargetPointId;
    LinkageActionType actionType;
    bool success;
    std::string message;
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief 联动规则执行结果
 */
struct LinkageExecutionResult {
    std::string ruleId;
    std::string ruleName;
    bool conditionsMet;
    std::vector<LinkageActionResult> actionResults;
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief 联动条件评估器
 * 提供静态方法评估各种联动条件
 */
class LinkageConditionEvaluator {
public:
    /// 评估单个条件
    static bool evaluateCondition(const LinkageCondition& condition, const Value& value);
    
    /// 评估所有条件（AND 关系）
    static bool evaluateAllConditions(const std::vector<LinkageCondition>& conditions,
                                      const std::unordered_map<std::string, Value>& pointValues);
    
    /// 比较操作符评估
    static bool compareValues(const Value& left, LinkageOperator op, const Value& right);
    
    /// 从 Value 提取 double 值
    static std::optional<double> extractDouble(const Value& value);
};

/**
 * @brief 联动规则引擎
 * 管理联动规则，评估条件，执行联动动作
 */
class LinkageEngine {
public:
    LinkageEngine() = default;
    
    // ========================================================================
    // 规则管理
    // ========================================================================
    
    /// 添加联动规则
    void addRule(const LinkageRule& rule);
    
    /// 移除联动规则
    void removeRule(const std::string& ruleId);
    
    /// 获取联动规则
    std::optional<LinkageRule> getRule(const std::string& ruleId) const;
    
    /// 获取所有规则
    std::vector<LinkageRule> getAllRules() const;
    
    /// 启用/禁用规则
    void setRuleEnabled(const std::string& ruleId, bool enabled);
    
    /// 检查规则是否启用
    bool isRuleEnabled(const std::string& ruleId) const;
    
    // ========================================================================
    // 数据点状态管理
    // ========================================================================
    
    /// 更新数据点值
    void updatePointValue(const std::string& pointId, const Value& value);
    
    /// 获取数据点值
    std::optional<Value> getPointValue(const std::string& pointId) const;
    
    /// 获取所有数据点值
    std::unordered_map<std::string, Value> getAllPointValues() const;
    
    // ========================================================================
    // 条件评估
    // ========================================================================
    
    /// 评估指定规则的条件
    bool evaluateRule(const std::string& ruleId) const;
    
    /// 评估所有规则并返回满足条件的规则ID列表
    std::vector<std::string> evaluateAllRules() const;
    
    // ========================================================================
    // 联动执行
    // ========================================================================
    
    /// 检查并执行所有满足条件的联动规则
    std::vector<LinkageExecutionResult> checkAndExecute();
    
    /// 执行指定规则的联动动作
    Result<LinkageExecutionResult, GatewayError> executeRule(const std::string& ruleId);
    
    // ========================================================================
    // 回调设置
    // ========================================================================
    
    /// 设置值回调（用于 SetValue 动作）
    using SetValueCallback = std::function<bool(const std::string& pointId, const Value& value)>;
    void setSetValueCallback(SetValueCallback callback);
    
    /// 设置命令回调（用于 SendCommand 动作）
    using SendCommandCallback = std::function<bool(const std::string& pointId, const std::string& command)>;
    void setSendCommandCallback(SendCommandCallback callback);
    
    /// 设置告警回调（用于 TriggerAlarm 动作）
    using TriggerAlarmCallback = std::function<bool(const std::string& pointId)>;
    void setTriggerAlarmCallback(TriggerAlarmCallback callback);
    
    /// 设置规则执行回调
    using ExecutionCallback = std::function<void(const LinkageExecutionResult&)>;
    void setExecutionCallback(ExecutionCallback callback);

private:
    std::unordered_map<std::string, LinkageRule> rules_;
    std::unordered_map<std::string, Value> pointValues_;
    
    SetValueCallback setValueCallback_;
    SendCommandCallback sendCommandCallback_;
    TriggerAlarmCallback triggerAlarmCallback_;
    ExecutionCallback executionCallback_;
    
    mutable std::mutex mutex_;
    
    LinkageActionResult executeAction(const std::string& ruleId, const LinkageAction& action);
};

} // namespace gateway

#include "gateway/edge/linkage_engine.hpp"
#include <cmath>
#include <algorithm>

namespace gateway {

// ============================================================================
// LinkageConditionEvaluator 实现
// ============================================================================

std::optional<double> LinkageConditionEvaluator::extractDouble(const Value& value) {
    return std::visit([](auto&& arg) -> std::optional<double> {
        using T = std::decay_t<decltype(arg)>;
        if constexpr (std::is_same_v<T, bool>) {
            return arg ? 1.0 : 0.0;
        } else if constexpr (std::is_same_v<T, int64_t>) {
            return static_cast<double>(arg);
        } else if constexpr (std::is_same_v<T, double>) {
            return arg;
        } else {
            return std::nullopt;
        }
    }, value);
}

bool LinkageConditionEvaluator::compareValues(const Value& left, LinkageOperator op, const Value& right) {
    // 尝试数值比较
    auto leftDouble = extractDouble(left);
    auto rightDouble = extractDouble(right);
    
    if (leftDouble.has_value() && rightDouble.has_value()) {
        double l = leftDouble.value();
        double r = rightDouble.value();
        constexpr double epsilon = 1e-9;
        
        switch (op) {
            case LinkageOperator::Equal:
                return std::abs(l - r) < epsilon;
            case LinkageOperator::NotEqual:
                return std::abs(l - r) >= epsilon;
            case LinkageOperator::GreaterThan:
                return l > r;
            case LinkageOperator::LessThan:
                return l < r;
            case LinkageOperator::GreaterOrEqual:
                return l >= r - epsilon;
            case LinkageOperator::LessOrEqual:
                return l <= r + epsilon;
        }
    }
    
    // 字符串比较
    if (std::holds_alternative<std::string>(left) && std::holds_alternative<std::string>(right)) {
        const auto& l = std::get<std::string>(left);
        const auto& r = std::get<std::string>(right);
        
        switch (op) {
            case LinkageOperator::Equal:
                return l == r;
            case LinkageOperator::NotEqual:
                return l != r;
            case LinkageOperator::GreaterThan:
                return l > r;
            case LinkageOperator::LessThan:
                return l < r;
            case LinkageOperator::GreaterOrEqual:
                return l >= r;
            case LinkageOperator::LessOrEqual:
                return l <= r;
        }
    }
    
    // 布尔值比较（仅支持 Equal 和 NotEqual）
    if (std::holds_alternative<bool>(left) && std::holds_alternative<bool>(right)) {
        bool l = std::get<bool>(left);
        bool r = std::get<bool>(right);
        
        switch (op) {
            case LinkageOperator::Equal:
                return l == r;
            case LinkageOperator::NotEqual:
                return l != r;
            default:
                return false;
        }
    }
    
    return false;
}

bool LinkageConditionEvaluator::evaluateCondition(const LinkageCondition& condition, const Value& value) {
    return compareValues(value, condition.op, condition.value);
}

bool LinkageConditionEvaluator::evaluateAllConditions(
    const std::vector<LinkageCondition>& conditions,
    const std::unordered_map<std::string, Value>& pointValues) {
    
    if (conditions.empty()) {
        return true;  // 无条件时默认满足
    }
    
    for (const auto& condition : conditions) {
        auto it = pointValues.find(condition.pointId);
        if (it == pointValues.end()) {
            return false;  // 数据点不存在，条件不满足
        }
        
        if (!evaluateCondition(condition, it->second)) {
            return false;  // AND 关系，任一条件不满足则整体不满足
        }
    }
    
    return true;
}

// ============================================================================
// LinkageEngine 规则管理
// ============================================================================

void LinkageEngine::addRule(const LinkageRule& rule) {
    std::lock_guard<std::mutex> lock(mutex_);
    rules_[rule.id] = rule;
}

void LinkageEngine::removeRule(const std::string& ruleId) {
    std::lock_guard<std::mutex> lock(mutex_);
    rules_.erase(ruleId);
}

std::optional<LinkageRule> LinkageEngine::getRule(const std::string& ruleId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = rules_.find(ruleId);
    if (it != rules_.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::vector<LinkageRule> LinkageEngine::getAllRules() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<LinkageRule> result;
    result.reserve(rules_.size());
    for (const auto& [id, rule] : rules_) {
        result.push_back(rule);
    }
    return result;
}

void LinkageEngine::setRuleEnabled(const std::string& ruleId, bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = rules_.find(ruleId);
    if (it != rules_.end()) {
        it->second.enabled = enabled;
    }
}

bool LinkageEngine::isRuleEnabled(const std::string& ruleId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = rules_.find(ruleId);
    if (it != rules_.end()) {
        return it->second.enabled;
    }
    return false;
}

// ============================================================================
// LinkageEngine 数据点状态管理
// ============================================================================

void LinkageEngine::updatePointValue(const std::string& pointId, const Value& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    pointValues_[pointId] = value;
}

std::optional<Value> LinkageEngine::getPointValue(const std::string& pointId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = pointValues_.find(pointId);
    if (it != pointValues_.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::unordered_map<std::string, Value> LinkageEngine::getAllPointValues() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pointValues_;
}

// ============================================================================
// LinkageEngine 条件评估
// ============================================================================

bool LinkageEngine::evaluateRule(const std::string& ruleId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = rules_.find(ruleId);
    if (it == rules_.end()) {
        return false;
    }
    
    const auto& rule = it->second;
    if (!rule.enabled) {
        return false;
    }
    
    return LinkageConditionEvaluator::evaluateAllConditions(rule.conditions, pointValues_);
}

std::vector<std::string> LinkageEngine::evaluateAllRules() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> satisfiedRules;
    
    for (const auto& [ruleId, rule] : rules_) {
        if (!rule.enabled) {
            continue;
        }
        
        if (LinkageConditionEvaluator::evaluateAllConditions(rule.conditions, pointValues_)) {
            satisfiedRules.push_back(ruleId);
        }
    }
    
    return satisfiedRules;
}

// ============================================================================
// LinkageEngine 联动执行
// ============================================================================

LinkageActionResult LinkageEngine::executeAction(const std::string& ruleId, const LinkageAction& action) {
    LinkageActionResult result;
    result.ruleId = ruleId;
    result.actionTargetPointId = action.targetPointId;
    result.actionType = action.type;
    result.timestamp = std::chrono::system_clock::now();
    
    switch (action.type) {
        case LinkageActionType::SetValue:
            if (action.value.has_value() && setValueCallback_) {
                result.success = setValueCallback_(action.targetPointId, action.value.value());
                result.message = result.success ? "Value set successfully" : "Failed to set value";
            } else if (!action.value.has_value()) {
                result.success = false;
                result.message = "No value specified for SetValue action";
            } else {
                result.success = false;
                result.message = "SetValue callback not configured";
            }
            break;
            
        case LinkageActionType::SendCommand:
            if (action.command.has_value() && sendCommandCallback_) {
                result.success = sendCommandCallback_(action.targetPointId, action.command.value());
                result.message = result.success ? "Command sent successfully" : "Failed to send command";
            } else if (!action.command.has_value()) {
                result.success = false;
                result.message = "No command specified for SendCommand action";
            } else {
                result.success = false;
                result.message = "SendCommand callback not configured";
            }
            break;
            
        case LinkageActionType::TriggerAlarm:
            if (triggerAlarmCallback_) {
                result.success = triggerAlarmCallback_(action.targetPointId);
                result.message = result.success ? "Alarm triggered successfully" : "Failed to trigger alarm";
            } else {
                result.success = false;
                result.message = "TriggerAlarm callback not configured";
            }
            break;
    }
    
    return result;
}

std::vector<LinkageExecutionResult> LinkageEngine::checkAndExecute() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<LinkageExecutionResult> results;
    
    for (const auto& [ruleId, rule] : rules_) {
        if (!rule.enabled) {
            continue;
        }
        
        LinkageExecutionResult execResult;
        execResult.ruleId = ruleId;
        execResult.ruleName = rule.name;
        execResult.timestamp = std::chrono::system_clock::now();
        execResult.conditionsMet = LinkageConditionEvaluator::evaluateAllConditions(
            rule.conditions, pointValues_);
        
        if (execResult.conditionsMet) {
            for (const auto& action : rule.actions) {
                auto actionResult = executeAction(ruleId, action);
                execResult.actionResults.push_back(actionResult);
            }
        }
        
        results.push_back(execResult);
        
        if (executionCallback_) {
            executionCallback_(execResult);
        }
    }
    
    return results;
}

Result<LinkageExecutionResult, GatewayError> LinkageEngine::executeRule(const std::string& ruleId) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = rules_.find(ruleId);
    if (it == rules_.end()) {
        return Result<LinkageExecutionResult, GatewayError>::err(GatewayError::configError(
            "Linkage rule not found: " + ruleId));
    }
    
    const auto& rule = it->second;
    
    LinkageExecutionResult execResult;
    execResult.ruleId = ruleId;
    execResult.ruleName = rule.name;
    execResult.timestamp = std::chrono::system_clock::now();
    execResult.conditionsMet = LinkageConditionEvaluator::evaluateAllConditions(
        rule.conditions, pointValues_);
    
    if (execResult.conditionsMet) {
        for (const auto& action : rule.actions) {
            auto actionResult = executeAction(ruleId, action);
            execResult.actionResults.push_back(actionResult);
        }
    }
    
    if (executionCallback_) {
        executionCallback_(execResult);
    }
    
    return Result<LinkageExecutionResult, GatewayError>::ok(execResult);
}

// ============================================================================
// LinkageEngine 回调设置
// ============================================================================

void LinkageEngine::setSetValueCallback(SetValueCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    setValueCallback_ = std::move(callback);
}

void LinkageEngine::setSendCommandCallback(SendCommandCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    sendCommandCallback_ = std::move(callback);
}

void LinkageEngine::setTriggerAlarmCallback(TriggerAlarmCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    triggerAlarmCallback_ = std::move(callback);
}

void LinkageEngine::setExecutionCallback(ExecutionCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    executionCallback_ = std::move(callback);
}

} // namespace gateway

#include "gateway/edge/alarm_manager.hpp"
#include <cmath>
#include <algorithm>

namespace gateway {

// ============================================================================
// AlarmChecker 实现
// ============================================================================

bool AlarmChecker::checkGreaterThan(double value, double threshold) {
    return value > threshold;
}

bool AlarmChecker::checkLessThan(double value, double threshold) {
    return value < threshold;
}

bool AlarmChecker::checkEqual(const Value& value, const Value& target) {
    // 如果类型相同，直接比较
    if (value.index() == target.index()) {
        return value == target;
    }
    
    // 尝试数值比较
    auto v1 = extractDouble(value);
    auto v2 = extractDouble(target);
    
    if (v1.has_value() && v2.has_value()) {
        constexpr double epsilon = 1e-9;
        return std::abs(v1.value() - v2.value()) < epsilon;
    }
    
    return false;
}

bool AlarmChecker::checkNotEqual(const Value& value, const Value& target) {
    return !checkEqual(value, target);
}

bool AlarmChecker::checkInRange(double value, double min, double max) {
    return value >= min && value <= max;
}

bool AlarmChecker::checkOutOfRange(double value, double min, double max) {
    return value < min || value > max;
}

std::optional<double> AlarmChecker::extractDouble(const Value& value) {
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

bool AlarmChecker::checkCondition(const Value& value, const AlarmCondition& condition) {
    return std::visit([&value](auto&& cond) -> bool {
        using T = std::decay_t<decltype(cond)>;
        
        if constexpr (std::is_same_v<T, GreaterThan>) {
            auto v = extractDouble(value);
            return v.has_value() && checkGreaterThan(v.value(), cond.threshold);
        } else if constexpr (std::is_same_v<T, LessThan>) {
            auto v = extractDouble(value);
            return v.has_value() && checkLessThan(v.value(), cond.threshold);
        } else if constexpr (std::is_same_v<T, Equal>) {
            return checkEqual(value, cond.value);
        } else if constexpr (std::is_same_v<T, NotEqual>) {
            return checkNotEqual(value, cond.value);
        } else if constexpr (std::is_same_v<T, InRange>) {
            auto v = extractDouble(value);
            return v.has_value() && checkInRange(v.value(), cond.min, cond.max);
        } else if constexpr (std::is_same_v<T, OutOfRange>) {
            auto v = extractDouble(value);
            return v.has_value() && checkOutOfRange(v.value(), cond.min, cond.max);
        }
        return false;
    }, condition);
}

// ============================================================================
// AlarmManager 规则管理
// ============================================================================

void AlarmManager::addRule(const AlarmRule& rule) {
    std::lock_guard<std::mutex> lock(mutex_);
    rules_[rule.id] = rule;
    alarmStates_[rule.id] = AlarmState::Normal;
}

void AlarmManager::removeRule(const std::string& ruleId) {
    std::lock_guard<std::mutex> lock(mutex_);
    rules_.erase(ruleId);
    alarmStates_.erase(ruleId);
    lastTriggerValues_.erase(ruleId);
    alarmTimes_.erase(ruleId);
}

std::optional<AlarmRule> AlarmManager::getRule(const std::string& ruleId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = rules_.find(ruleId);
    if (it != rules_.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::vector<AlarmRule> AlarmManager::getAllRules() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<AlarmRule> result;
    result.reserve(rules_.size());
    for (const auto& [id, rule] : rules_) {
        result.push_back(rule);
    }
    return result;
}

std::vector<AlarmRule> AlarmManager::getRulesForPoint(const std::string& pointId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<AlarmRule> result;
    for (const auto& [id, rule] : rules_) {
        if (rule.pointId == pointId) {
            result.push_back(rule);
        }
    }
    return result;
}

// ============================================================================
// AlarmManager 告警检测
// ============================================================================

std::vector<AlarmEvent> AlarmManager::checkValue(const std::string& pointId, const Value& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<AlarmEvent> events;
    
    auto valueDouble = AlarmChecker::extractDouble(value);
    double triggerValue = valueDouble.value_or(0.0);
    
    for (const auto& [ruleId, rule] : rules_) {
        if (rule.pointId != pointId) {
            continue;
        }
        
        bool conditionMet = AlarmChecker::checkCondition(value, rule.condition);
        AlarmState currentState = alarmStates_[ruleId];
        
        if (conditionMet && currentState != AlarmState::Active) {
            // 触发告警
            alarmStates_[ruleId] = AlarmState::Active;
            lastTriggerValues_[ruleId] = triggerValue;
            alarmTimes_[ruleId] = std::chrono::system_clock::now();
            
            AlarmEvent event;
            event.ruleId = ruleId;
            event.ruleName = rule.name;
            event.pointId = pointId;
            event.state = AlarmState::Active;
            event.severity = rule.severity;
            event.message = rule.message;
            event.triggerValue = triggerValue;
            event.timestamp = alarmTimes_[ruleId];
            
            events.push_back(event);
            
            if (alarmCallback_) {
                alarmCallback_(event);
            }
        } else if (!conditionMet && currentState == AlarmState::Active) {
            // 告警恢复
            alarmStates_[ruleId] = AlarmState::Recovered;
            
            AlarmEvent event;
            event.ruleId = ruleId;
            event.ruleName = rule.name;
            event.pointId = pointId;
            event.state = AlarmState::Recovered;
            event.severity = rule.severity;
            event.message = "Alarm recovered: " + rule.message;
            event.triggerValue = triggerValue;
            event.timestamp = std::chrono::system_clock::now();
            
            events.push_back(event);
            
            if (recoveryCallback_) {
                recoveryCallback_(event);
            }
            
            // 恢复后重置为正常状态
            alarmStates_[ruleId] = AlarmState::Normal;
        }
    }
    
    return events;
}

std::vector<AlarmEvent> AlarmManager::getActiveAlarms() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<AlarmEvent> events;
    
    for (const auto& [ruleId, state] : alarmStates_) {
        if (state == AlarmState::Active) {
            auto ruleIt = rules_.find(ruleId);
            if (ruleIt == rules_.end()) continue;
            
            const auto& rule = ruleIt->second;
            
            AlarmEvent event;
            event.ruleId = ruleId;
            event.ruleName = rule.name;
            event.pointId = rule.pointId;
            event.state = AlarmState::Active;
            event.severity = rule.severity;
            event.message = rule.message;
            
            auto valueIt = lastTriggerValues_.find(ruleId);
            event.triggerValue = (valueIt != lastTriggerValues_.end()) ? valueIt->second : 0.0;
            
            auto timeIt = alarmTimes_.find(ruleId);
            event.timestamp = (timeIt != alarmTimes_.end()) ? 
                timeIt->second : std::chrono::system_clock::now();
            
            events.push_back(event);
        }
    }
    
    return events;
}

AlarmState AlarmManager::getAlarmState(const std::string& ruleId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = alarmStates_.find(ruleId);
    if (it != alarmStates_.end()) {
        return it->second;
    }
    return AlarmState::Normal;
}

void AlarmManager::clearAlarm(const std::string& ruleId) {
    std::lock_guard<std::mutex> lock(mutex_);
    alarmStates_[ruleId] = AlarmState::Normal;
    lastTriggerValues_.erase(ruleId);
    alarmTimes_.erase(ruleId);
}

void AlarmManager::clearAllAlarms() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [ruleId, state] : alarmStates_) {
        state = AlarmState::Normal;
    }
    lastTriggerValues_.clear();
    alarmTimes_.clear();
}

// ============================================================================
// AlarmManager 回调设置
// ============================================================================

void AlarmManager::setAlarmCallback(AlarmCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    alarmCallback_ = std::move(callback);
}

void AlarmManager::setRecoveryCallback(AlarmCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    recoveryCallback_ = std::move(callback);
}

void AlarmManager::triggerAlarm(const AlarmRule& rule, double value) {
    // Internal helper - called with lock held
    alarmStates_[rule.id] = AlarmState::Active;
    lastTriggerValues_[rule.id] = value;
    alarmTimes_[rule.id] = std::chrono::system_clock::now();
}

void AlarmManager::recoverAlarm(const AlarmRule& rule, double value) {
    // Internal helper - called with lock held
    alarmStates_[rule.id] = AlarmState::Recovered;
}

} // namespace gateway

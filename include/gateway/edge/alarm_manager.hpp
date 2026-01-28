#pragma once

#include "gateway/model/rules.hpp"
#include "gateway/model/data_types.hpp"
#include "gateway/core/result.hpp"

#include <chrono>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <vector>

namespace gateway {

/**
 * @brief 告警状态
 */
enum class AlarmState {
    Normal,     // 正常状态
    Active,     // 告警激活
    Recovered   // 告警恢复
};

inline const char* alarm_state_to_string(AlarmState state) {
    switch (state) {
        case AlarmState::Normal:    return "normal";
        case AlarmState::Active:    return "active";
        case AlarmState::Recovered: return "recovered";
        default:                    return "unknown";
    }
}

/**
 * @brief 告警事件
 */
struct AlarmEvent {
    std::string ruleId;
    std::string ruleName;
    std::string pointId;
    AlarmState state;
    AlarmSeverity severity;
    std::string message;
    double triggerValue;
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief 告警条件检查器
 * 提供静态方法检查各种告警条件
 */
class AlarmChecker {
public:
    /// 检查 GreaterThan 条件
    static bool checkGreaterThan(double value, double threshold);
    
    /// 检查 LessThan 条件
    static bool checkLessThan(double value, double threshold);
    
    /// 检查 Equal 条件
    static bool checkEqual(const Value& value, const Value& target);
    
    /// 检查 NotEqual 条件
    static bool checkNotEqual(const Value& value, const Value& target);
    
    /// 检查 InRange 条件
    static bool checkInRange(double value, double min, double max);
    
    /// 检查 OutOfRange 条件
    static bool checkOutOfRange(double value, double min, double max);
    
    /// 检查任意告警条件
    static bool checkCondition(const Value& value, const AlarmCondition& condition);
    
    /// 从 Value 提取 double 值（用于数值比较）
    static std::optional<double> extractDouble(const Value& value);
};

/**
 * @brief 告警管理器
 * 管理告警规则，检测告警条件，触发告警事件
 */
class AlarmManager {
public:
    AlarmManager() = default;
    
    // ========================================================================
    // 规则管理
    // ========================================================================
    
    /// 添加告警规则
    void addRule(const AlarmRule& rule);
    
    /// 移除告警规则
    void removeRule(const std::string& ruleId);
    
    /// 获取告警规则
    std::optional<AlarmRule> getRule(const std::string& ruleId) const;
    
    /// 获取所有规则
    std::vector<AlarmRule> getAllRules() const;
    
    /// 获取指定数据点的所有规则
    std::vector<AlarmRule> getRulesForPoint(const std::string& pointId) const;
    
    // ========================================================================
    // 告警检测
    // ========================================================================
    
    /// 检查数据点值是否触发告警
    std::vector<AlarmEvent> checkValue(const std::string& pointId, const Value& value);
    
    /// 获取当前激活的告警
    std::vector<AlarmEvent> getActiveAlarms() const;
    
    /// 获取指定规则的告警状态
    AlarmState getAlarmState(const std::string& ruleId) const;
    
    /// 清除指定告警
    void clearAlarm(const std::string& ruleId);
    
    /// 清除所有告警
    void clearAllAlarms();
    
    // ========================================================================
    // 回调设置
    // ========================================================================
    
    /// 告警触发回调
    using AlarmCallback = std::function<void(const AlarmEvent&)>;
    void setAlarmCallback(AlarmCallback callback);
    
    /// 告警恢复回调
    void setRecoveryCallback(AlarmCallback callback);

private:
    std::unordered_map<std::string, AlarmRule> rules_;           // ruleId -> rule
    std::unordered_map<std::string, AlarmState> alarmStates_;    // ruleId -> state
    std::unordered_map<std::string, double> lastTriggerValues_;  // ruleId -> value
    std::unordered_map<std::string, std::chrono::system_clock::time_point> alarmTimes_; // ruleId -> time
    
    AlarmCallback alarmCallback_;
    AlarmCallback recoveryCallback_;
    mutable std::mutex mutex_;
    
    void triggerAlarm(const AlarmRule& rule, double value);
    void recoverAlarm(const AlarmRule& rule, double value);
};

} // namespace gateway

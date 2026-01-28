#pragma once

#include "data_types.hpp"
#include <string>
#include <variant>
#include <vector>
#include <optional>

namespace gateway {

// ============================================================================
// 告警规则
// ============================================================================

/**
 * @brief 告警严重级别
 */
enum class AlarmSeverity {
    Info,       // 信息
    Warning,    // 警告
    Error,      // 错误
    Critical    // 严重
};

inline const char* alarm_severity_to_string(AlarmSeverity s) {
    switch (s) {
        case AlarmSeverity::Info:     return "info";
        case AlarmSeverity::Warning:  return "warning";
        case AlarmSeverity::Error:    return "error";
        case AlarmSeverity::Critical: return "critical";
        default:                      return "unknown";
    }
}

inline std::optional<AlarmSeverity> alarm_severity_from_string(const std::string& str) {
    if (str == "info")     return AlarmSeverity::Info;
    if (str == "warning")  return AlarmSeverity::Warning;
    if (str == "error")    return AlarmSeverity::Error;
    if (str == "critical") return AlarmSeverity::Critical;
    return std::nullopt;
}

/**
 * @brief 告警条件类型
 */
struct GreaterThan { 
    double threshold; 
    bool operator==(const GreaterThan& other) const { return threshold == other.threshold; }
};

struct LessThan { 
    double threshold; 
    bool operator==(const LessThan& other) const { return threshold == other.threshold; }
};

struct Equal { 
    Value value; 
    bool operator==(const Equal& other) const { return value == other.value; }
};

struct NotEqual { 
    Value value; 
    bool operator==(const NotEqual& other) const { return value == other.value; }
};

struct InRange { 
    double min; 
    double max; 
    bool operator==(const InRange& other) const { return min == other.min && max == other.max; }
};

struct OutOfRange { 
    double min; 
    double max; 
    bool operator==(const OutOfRange& other) const { return min == other.min && max == other.max; }
};

/**
 * @brief 告警条件变体类型
 */
using AlarmCondition = std::variant<
    GreaterThan,
    LessThan,
    Equal,
    NotEqual,
    InRange,
    OutOfRange
>;

/**
 * @brief 告警规则
 */
struct AlarmRule {
    std::string id;                 // 规则 ID
    std::string name;               // 规则名称
    std::string pointId;            // 关联的数据点 ID
    AlarmCondition condition;       // 告警条件
    AlarmSeverity severity = AlarmSeverity::Warning; // 严重级别
    std::string message;            // 告警消息

    bool operator==(const AlarmRule& other) const {
        return id == other.id &&
               name == other.name &&
               pointId == other.pointId &&
               condition == other.condition &&
               severity == other.severity &&
               message == other.message;
    }
};

// ============================================================================
// 联动规则
// ============================================================================

/**
 * @brief 联动条件操作符
 */
enum class LinkageOperator {
    Equal,
    NotEqual,
    GreaterThan,
    LessThan,
    GreaterOrEqual,
    LessOrEqual
};

inline const char* linkage_operator_to_string(LinkageOperator op) {
    switch (op) {
        case LinkageOperator::Equal:          return "eq";
        case LinkageOperator::NotEqual:       return "ne";
        case LinkageOperator::GreaterThan:    return "gt";
        case LinkageOperator::LessThan:       return "lt";
        case LinkageOperator::GreaterOrEqual: return "ge";
        case LinkageOperator::LessOrEqual:    return "le";
        default:                              return "unknown";
    }
}

/**
 * @brief 联动条件
 */
struct LinkageCondition {
    std::string pointId;            // 数据点 ID
    LinkageOperator op;             // 操作符
    Value value;                    // 比较值

    bool operator==(const LinkageCondition& other) const {
        return pointId == other.pointId &&
               op == other.op &&
               value == other.value;
    }
};

/**
 * @brief 联动动作类型
 */
enum class LinkageActionType {
    SetValue,       // 设置数据点值
    SendCommand,    // 发送命令
    TriggerAlarm    // 触发告警
};

/**
 * @brief 联动动作
 */
struct LinkageAction {
    LinkageActionType type;         // 动作类型
    std::string targetPointId;      // 目标数据点 ID
    std::optional<Value> value;     // 设置的值（SetValue 时使用）
    std::optional<std::string> command; // 命令（SendCommand 时使用）

    bool operator==(const LinkageAction& other) const {
        return type == other.type &&
               targetPointId == other.targetPointId &&
               value == other.value &&
               command == other.command;
    }
};

/**
 * @brief 联动规则
 */
struct LinkageRule {
    std::string id;                         // 规则 ID
    std::string name;                       // 规则名称
    std::vector<LinkageCondition> conditions; // 条件列表（AND 关系）
    std::vector<LinkageAction> actions;     // 动作列表
    bool enabled = true;                    // 是否启用

    bool operator==(const LinkageRule& other) const {
        return id == other.id &&
               name == other.name &&
               conditions == other.conditions &&
               actions == other.actions &&
               enabled == other.enabled;
    }
};

// ============================================================================
// 数据聚合规则
// ============================================================================

/**
 * @brief 聚合类型
 */
enum class AggregationType {
    Average,    // 平均值
    Max,        // 最大值
    Min,        // 最小值
    Sum,        // 求和
    Count       // 计数
};

inline const char* aggregation_type_to_string(AggregationType type) {
    switch (type) {
        case AggregationType::Average: return "average";
        case AggregationType::Max:     return "max";
        case AggregationType::Min:     return "min";
        case AggregationType::Sum:     return "sum";
        case AggregationType::Count:   return "count";
        default:                       return "unknown";
    }
}

inline std::optional<AggregationType> aggregation_type_from_string(const std::string& str) {
    if (str == "average") return AggregationType::Average;
    if (str == "max")     return AggregationType::Max;
    if (str == "min")     return AggregationType::Min;
    if (str == "sum")     return AggregationType::Sum;
    if (str == "count")   return AggregationType::Count;
    return std::nullopt;
}

/**
 * @brief 数据聚合规则
 */
struct AggregationRule {
    std::string id;                 // 规则 ID
    std::string name;               // 规则名称
    std::string sourcePointId;      // 源数据点 ID
    std::string targetPointId;      // 目标数据点 ID（存储聚合结果）
    AggregationType type;           // 聚合类型
    uint32_t windowSizeMs = 60000;  // 滑动窗口大小（毫秒）
    uint32_t intervalMs = 10000;    // 计算间隔（毫秒）

    bool operator==(const AggregationRule& other) const {
        return id == other.id &&
               name == other.name &&
               sourcePointId == other.sourcePointId &&
               targetPointId == other.targetPointId &&
               type == other.type &&
               windowSizeMs == other.windowSizeMs &&
               intervalMs == other.intervalMs;
    }
};

} // namespace gateway

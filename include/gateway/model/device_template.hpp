#pragma once

#include "data_point.hpp"
#include "protocol_config.hpp"
#include "rules.hpp"
#include <string>
#include <vector>
#include <optional>

namespace gateway {

/**
 * @brief 设备模板
 * 描述南向设备协议、数据点、解析规则的配置
 */
struct DeviceTemplate {
    std::string id;                          // 模板唯一标识
    std::string version;                     // 模板版本 (如 "1.0.0")
    std::string name;                        // 模板名称
    std::optional<std::string> description;  // 模板描述
    ProtocolConfig protocol;                 // 协议配置
    std::vector<DataPointDef> dataPoints;    // 数据点定义列表
    std::vector<AlarmRule> alarms;           // 告警规则
    std::vector<LinkageRule> linkages;       // 联动规则
    std::vector<AggregationRule> aggregations; // 数据聚合规则

    bool operator==(const DeviceTemplate& other) const {
        return id == other.id &&
               version == other.version &&
               name == other.name &&
               description == other.description &&
               protocol == other.protocol &&
               dataPoints == other.dataPoints &&
               alarms == other.alarms &&
               linkages == other.linkages &&
               aggregations == other.aggregations;
    }

    /**
     * @brief 获取协议类型
     */
    ProtocolType getProtocolType() const {
        return gateway::getProtocolType(protocol);
    }

    /**
     * @brief 根据 ID 查找数据点定义
     */
    const DataPointDef* findDataPoint(const std::string& pointId) const {
        for (const auto& dp : dataPoints) {
            if (dp.id == pointId) {
                return &dp;
            }
        }
        return nullptr;
    }

    /**
     * @brief 根据 ID 查找告警规则
     */
    const AlarmRule* findAlarmRule(const std::string& ruleId) const {
        for (const auto& rule : alarms) {
            if (rule.id == ruleId) {
                return &rule;
            }
        }
        return nullptr;
    }
};

/**
 * @brief 模板 ID 类型别名
 */
using TemplateId = std::string;

} // namespace gateway

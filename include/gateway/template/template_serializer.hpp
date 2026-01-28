#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/model/device_template.hpp"
#include <nlohmann/json.hpp>
#include <string>

namespace gateway {

/**
 * @brief 模板序列化器接口
 */
class ITemplateSerializer {
public:
    virtual ~ITemplateSerializer() = default;
    
    /**
     * @brief 将设备模板序列化为 JSON 字符串
     * @param tmpl 设备模板
     * @return 序列化结果，成功返回 JSON 字符串，失败返回 GatewayError
     */
    virtual Result<std::string, GatewayError> serialize(const DeviceTemplate& tmpl) = 0;
    
    /**
     * @brief 将设备模板序列化为格式化的 JSON 字符串
     * @param tmpl 设备模板
     * @param indent 缩进空格数
     * @return 序列化结果，成功返回格式化的 JSON 字符串，失败返回 GatewayError
     */
    virtual Result<std::string, GatewayError> serializePretty(const DeviceTemplate& tmpl, int indent = 2) = 0;
};

/**
 * @brief JSON 模板序列化器实现
 */
class JsonTemplateSerializer : public ITemplateSerializer {
public:
    JsonTemplateSerializer() = default;
    
    Result<std::string, GatewayError> serialize(const DeviceTemplate& tmpl) override;
    Result<std::string, GatewayError> serializePretty(const DeviceTemplate& tmpl, int indent = 2) override;

private:
    // 序列化各部分
    nlohmann::json serializeTemplate(const DeviceTemplate& tmpl);
    nlohmann::json serializeProtocol(const ProtocolConfig& protocol);
    nlohmann::json serializeDataPoint(const DataPointDef& dp);
    nlohmann::json serializeAlarmRule(const AlarmRule& alarm);
    nlohmann::json serializeAlarmCondition(const AlarmCondition& condition);
    nlohmann::json serializeLinkageRule(const LinkageRule& linkage);
    nlohmann::json serializeLinkageCondition(const LinkageCondition& condition);
    nlohmann::json serializeLinkageAction(const LinkageAction& action);
    nlohmann::json serializeAggregationRule(const AggregationRule& agg);
    
    // 序列化协议配置
    nlohmann::json serializeModbusRtu(const ModbusRtuConfig& config);
    nlohmann::json serializeModbusTcp(const ModbusTcpConfig& config);
    nlohmann::json serializeMqtt(const MqttConfig& config);
    nlohmann::json serializeOpcUa(const OpcUaConfig& config);
    nlohmann::json serializeBacnetIp(const BacnetIpConfig& config);
    nlohmann::json serializeDlt645(const Dlt645Config& config);
    nlohmann::json serializeXiaomiCloud(const XiaomiCloudConfig& config);
    nlohmann::json serializeTuyaCloud(const TuyaCloudConfig& config);
    
    // 序列化 Value 类型
    nlohmann::json serializeValue(const Value& value);
};

} // namespace gateway

#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/model/device_template.hpp"
#include "gateway/template/schema_validator.hpp"
#include <nlohmann/json.hpp>
#include <string>
#include <memory>

namespace gateway {

/**
 * @brief 模板解析器接口
 */
class ITemplateParser {
public:
    virtual ~ITemplateParser() = default;
    
    /**
     * @brief 解析 JSON 字符串为设备模板
     * @param json JSON 字符串
     * @return 解析结果，成功返回 DeviceTemplate，失败返回 GatewayError
     */
    virtual Result<DeviceTemplate, GatewayError> parse(const std::string& json) = 0;
    
    /**
     * @brief 验证 JSON 是否符合 Schema
     * @param json JSON 字符串
     * @return 验证结果，成功返回 void，失败返回 GatewayError
     */
    virtual Result<void, GatewayError> validate(const std::string& json) = 0;
};

/**
 * @brief JSON 模板解析器实现
 * 
 * 使用 nlohmann/json 解析设备模板 JSON
 */
class JsonTemplateParser : public ITemplateParser {
public:
    JsonTemplateParser();
    
    Result<DeviceTemplate, GatewayError> parse(const std::string& json) override;
    Result<void, GatewayError> validate(const std::string& json) override;

private:
    // 解析各部分
    Result<ProtocolConfig, GatewayError> parseProtocol(const nlohmann::json& protocol);
    Result<DataPointDef, GatewayError> parseDataPoint(const nlohmann::json& dp);
    Result<AlarmRule, GatewayError> parseAlarmRule(const nlohmann::json& alarm);
    Result<LinkageRule, GatewayError> parseLinkageRule(const nlohmann::json& linkage);
    Result<AggregationRule, GatewayError> parseAggregationRule(const nlohmann::json& agg);
    
    // 解析协议配置
    Result<ModbusRtuConfig, GatewayError> parseModbusRtu(const nlohmann::json& protocol);
    Result<ModbusTcpConfig, GatewayError> parseModbusTcp(const nlohmann::json& protocol);
    Result<MqttConfig, GatewayError> parseMqtt(const nlohmann::json& protocol);
    Result<OpcUaConfig, GatewayError> parseOpcUa(const nlohmann::json& protocol);
    Result<BacnetIpConfig, GatewayError> parseBacnetIp(const nlohmann::json& protocol);
    Result<Dlt645Config, GatewayError> parseDlt645(const nlohmann::json& protocol);
    Result<XiaomiCloudConfig, GatewayError> parseXiaomiCloud(const nlohmann::json& protocol);
    Result<TuyaCloudConfig, GatewayError> parseTuyaCloud(const nlohmann::json& protocol);
    
    // 解析告警条件
    Result<AlarmCondition, GatewayError> parseAlarmCondition(const nlohmann::json& condition);
    
    // 解析联动条件和动作
    Result<LinkageCondition, GatewayError> parseLinkageCondition(const nlohmann::json& condition);
    Result<LinkageAction, GatewayError> parseLinkageAction(const nlohmann::json& action);
    
    // 辅助方法
    template<typename T>
    T getOrDefault(const nlohmann::json& json, const std::string& key, T defaultValue);
    
    std::unique_ptr<DeviceTemplateSchemaValidator> validator_;
};

} // namespace gateway

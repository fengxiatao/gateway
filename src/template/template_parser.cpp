#include "gateway/template/template_parser.hpp"

namespace gateway {

JsonTemplateParser::JsonTemplateParser()
    : validator_(std::make_unique<DeviceTemplateSchemaValidator>()) {}

Result<void, GatewayError> JsonTemplateParser::validate(const std::string& json) {
    auto validationResult = validator_->validate(json);
    if (!validationResult.valid) {
        std::string location;
        if (!validationResult.errors.empty()) {
            const auto& firstError = validationResult.errors[0];
            if (firstError.line >= 0) {
                location = "line " + std::to_string(firstError.line);
                if (firstError.column >= 0) {
                    location += ", column " + std::to_string(firstError.column);
                }
            } else if (!firstError.path.empty()) {
                location = firstError.path;
            }
        }
        return Result<void, GatewayError>::err(
            GatewayError::templateValidationError(validationResult.getErrorSummary(), location));
    }
    return Result<void, GatewayError>::ok();
}

Result<DeviceTemplate, GatewayError> JsonTemplateParser::parse(const std::string& jsonStr) {
    // 首先验证
    auto validationResult = validate(jsonStr);
    if (validationResult.is_err()) {
        return Result<DeviceTemplate, GatewayError>::err(validationResult.error());
    }
    
    try {
        auto json = nlohmann::json::parse(jsonStr);
        
        DeviceTemplate tmpl;
        tmpl.id = json["id"].get<std::string>();
        tmpl.version = json["version"].get<std::string>();
        tmpl.name = json["name"].get<std::string>();
        
        if (json.contains("description") && !json["description"].is_null()) {
            tmpl.description = json["description"].get<std::string>();
        }
        
        // 解析协议配置
        auto protocolResult = parseProtocol(json["protocol"]);
        if (protocolResult.is_err()) {
            return Result<DeviceTemplate, GatewayError>::err(protocolResult.error());
        }
        tmpl.protocol = protocolResult.value();
        
        // 解析数据点
        for (const auto& dp : json["data_points"]) {
            auto dpResult = parseDataPoint(dp);
            if (dpResult.is_err()) {
                return Result<DeviceTemplate, GatewayError>::err(dpResult.error());
            }
            tmpl.dataPoints.push_back(dpResult.value());
        }
        
        // 解析告警规则 (可选)
        if (json.contains("alarms") && json["alarms"].is_array()) {
            for (const auto& alarm : json["alarms"]) {
                auto alarmResult = parseAlarmRule(alarm);
                if (alarmResult.is_err()) {
                    return Result<DeviceTemplate, GatewayError>::err(alarmResult.error());
                }
                tmpl.alarms.push_back(alarmResult.value());
            }
        }
        
        // 解析联动规则 (可选)
        if (json.contains("linkages") && json["linkages"].is_array()) {
            for (const auto& linkage : json["linkages"]) {
                auto linkageResult = parseLinkageRule(linkage);
                if (linkageResult.is_err()) {
                    return Result<DeviceTemplate, GatewayError>::err(linkageResult.error());
                }
                tmpl.linkages.push_back(linkageResult.value());
            }
        }
        
        // 解析聚合规则 (可选)
        if (json.contains("aggregations") && json["aggregations"].is_array()) {
            for (const auto& agg : json["aggregations"]) {
                auto aggResult = parseAggregationRule(agg);
                if (aggResult.is_err()) {
                    return Result<DeviceTemplate, GatewayError>::err(aggResult.error());
                }
                tmpl.aggregations.push_back(aggResult.value());
            }
        }
        
        return Result<DeviceTemplate, GatewayError>::ok(std::move(tmpl));
        
    } catch (const nlohmann::json::exception& e) {
        return Result<DeviceTemplate, GatewayError>::err(
            GatewayError::templateParseError(e.what()));
    }
}

Result<ProtocolConfig, GatewayError> JsonTemplateParser::parseProtocol(const nlohmann::json& protocol) {
    std::string type = protocol["type"].get<std::string>();
    
    if (type == "modbus_rtu") {
        auto result = parseModbusRtu(protocol);
        if (result.is_err()) return Result<ProtocolConfig, GatewayError>::err(result.error());
        return Result<ProtocolConfig, GatewayError>::ok(result.value());
    } else if (type == "modbus_tcp") {
        auto result = parseModbusTcp(protocol);
        if (result.is_err()) return Result<ProtocolConfig, GatewayError>::err(result.error());
        return Result<ProtocolConfig, GatewayError>::ok(result.value());
    } else if (type == "mqtt") {
        auto result = parseMqtt(protocol);
        if (result.is_err()) return Result<ProtocolConfig, GatewayError>::err(result.error());
        return Result<ProtocolConfig, GatewayError>::ok(result.value());
    } else if (type == "opc_ua") {
        auto result = parseOpcUa(protocol);
        if (result.is_err()) return Result<ProtocolConfig, GatewayError>::err(result.error());
        return Result<ProtocolConfig, GatewayError>::ok(result.value());
    } else if (type == "bacnet_ip") {
        auto result = parseBacnetIp(protocol);
        if (result.is_err()) return Result<ProtocolConfig, GatewayError>::err(result.error());
        return Result<ProtocolConfig, GatewayError>::ok(result.value());
    } else if (type == "dlt645") {
        auto result = parseDlt645(protocol);
        if (result.is_err()) return Result<ProtocolConfig, GatewayError>::err(result.error());
        return Result<ProtocolConfig, GatewayError>::ok(result.value());
    } else if (type == "xiaomi_cloud") {
        auto result = parseXiaomiCloud(protocol);
        if (result.is_err()) return Result<ProtocolConfig, GatewayError>::err(result.error());
        return Result<ProtocolConfig, GatewayError>::ok(result.value());
    } else if (type == "tuya_cloud") {
        auto result = parseTuyaCloud(protocol);
        if (result.is_err()) return Result<ProtocolConfig, GatewayError>::err(result.error());
        return Result<ProtocolConfig, GatewayError>::ok(result.value());
    }
    
    return Result<ProtocolConfig, GatewayError>::err(
        GatewayError::templateParseError("Unknown protocol type: " + type));
}

Result<ModbusRtuConfig, GatewayError> JsonTemplateParser::parseModbusRtu(const nlohmann::json& protocol) {
    ModbusRtuConfig config;
    config.port = protocol["port"].get<std::string>();
    config.baudRate = getOrDefault<uint32_t>(protocol, "baud_rate", 9600);
    config.dataBits = getOrDefault<uint8_t>(protocol, "data_bits", 8);
    config.stopBits = getOrDefault<uint8_t>(protocol, "stop_bits", 1);
    config.slaveId = protocol["slave_id"].get<uint8_t>();
    
    if (protocol.contains("parity")) {
        auto parity = parity_from_string(protocol["parity"].get<std::string>());
        if (parity) {
            config.parity = *parity;
        }
    }
    
    return Result<ModbusRtuConfig, GatewayError>::ok(config);
}

Result<ModbusTcpConfig, GatewayError> JsonTemplateParser::parseModbusTcp(const nlohmann::json& protocol) {
    ModbusTcpConfig config;
    config.host = protocol["host"].get<std::string>();
    config.port = getOrDefault<uint16_t>(protocol, "port", 502);
    config.unitId = getOrDefault<uint8_t>(protocol, "unit_id", 1);
    return Result<ModbusTcpConfig, GatewayError>::ok(config);
}

Result<MqttConfig, GatewayError> JsonTemplateParser::parseMqtt(const nlohmann::json& protocol) {
    MqttConfig config;
    config.broker = protocol["broker"].get<std::string>();
    config.port = getOrDefault<uint16_t>(protocol, "port", 1883);
    config.clientId = protocol["client_id"].get<std::string>();
    
    if (protocol.contains("username") && !protocol["username"].is_null()) {
        config.username = protocol["username"].get<std::string>();
    }
    if (protocol.contains("password") && !protocol["password"].is_null()) {
        config.password = protocol["password"].get<std::string>();
    }
    if (protocol.contains("use_tls")) {
        config.useTls = protocol["use_tls"].get<bool>();
    }
    
    if (protocol.contains("topics") && protocol["topics"].is_array()) {
        for (const auto& topic : protocol["topics"]) {
            MqttTopic t;
            t.topic = topic["topic"].get<std::string>();
            t.qos = getOrDefault<int>(topic, "qos", 0);
            t.subscribe = getOrDefault<bool>(topic, "subscribe", true);
            config.topics.push_back(t);
        }
    }
    
    return Result<MqttConfig, GatewayError>::ok(config);
}

Result<OpcUaConfig, GatewayError> JsonTemplateParser::parseOpcUa(const nlohmann::json& protocol) {
    OpcUaConfig config;
    config.endpoint = protocol["endpoint"].get<std::string>();
    
    if (protocol.contains("security_policy")) {
        std::string policy = protocol["security_policy"].get<std::string>();
        if (policy == "none") config.securityPolicy = SecurityPolicy::None;
        else if (policy == "basic128rsa15") config.securityPolicy = SecurityPolicy::Basic128Rsa15;
        else if (policy == "basic256") config.securityPolicy = SecurityPolicy::Basic256;
        else if (policy == "basic256sha256") config.securityPolicy = SecurityPolicy::Basic256Sha256;
    }
    
    if (protocol.contains("username") && !protocol["username"].is_null()) {
        config.username = protocol["username"].get<std::string>();
    }
    if (protocol.contains("password") && !protocol["password"].is_null()) {
        config.password = protocol["password"].get<std::string>();
    }
    
    return Result<OpcUaConfig, GatewayError>::ok(config);
}

Result<BacnetIpConfig, GatewayError> JsonTemplateParser::parseBacnetIp(const nlohmann::json& protocol) {
    BacnetIpConfig config;
    config.deviceId = protocol["device_id"].get<uint32_t>();
    config.network = protocol["network"].get<std::string>();
    return Result<BacnetIpConfig, GatewayError>::ok(config);
}

Result<Dlt645Config, GatewayError> JsonTemplateParser::parseDlt645(const nlohmann::json& protocol) {
    Dlt645Config config;
    config.port = protocol["port"].get<std::string>();
    config.baudRate = getOrDefault<uint32_t>(protocol, "baud_rate", 2400);
    config.meterAddress = protocol["meter_address"].get<std::string>();
    return Result<Dlt645Config, GatewayError>::ok(config);
}

Result<XiaomiCloudConfig, GatewayError> JsonTemplateParser::parseXiaomiCloud(const nlohmann::json& protocol) {
    XiaomiCloudConfig config;
    config.appId = protocol["app_id"].get<std::string>();
    config.appSecret = protocol["app_secret"].get<std::string>();
    config.region = protocol["region"].get<std::string>();
    return Result<XiaomiCloudConfig, GatewayError>::ok(config);
}

Result<TuyaCloudConfig, GatewayError> JsonTemplateParser::parseTuyaCloud(const nlohmann::json& protocol) {
    TuyaCloudConfig config;
    config.accessId = protocol["access_id"].get<std::string>();
    config.accessSecret = protocol["access_secret"].get<std::string>();
    config.region = protocol["region"].get<std::string>();
    return Result<TuyaCloudConfig, GatewayError>::ok(config);
}


Result<DataPointDef, GatewayError> JsonTemplateParser::parseDataPoint(const nlohmann::json& dp) {
    DataPointDef point;
    point.id = dp["id"].get<std::string>();
    point.name = dp["name"].get<std::string>();
    
    // 数据类型
    auto dataType = data_type_from_string(dp["data_type"].get<std::string>());
    if (!dataType) {
        return Result<DataPointDef, GatewayError>::err(
            GatewayError::templateParseError("Invalid data type: " + dp["data_type"].get<std::string>()));
    }
    point.dataType = *dataType;
    
    // 访问模式
    auto accessMode = access_mode_from_string(dp["access"].get<std::string>());
    if (!accessMode) {
        return Result<DataPointDef, GatewayError>::err(
            GatewayError::templateParseError("Invalid access mode: " + dp["access"].get<std::string>()));
    }
    point.access = *accessMode;
    
    // 地址配置
    point.address = dp["address"];
    
    // 字节序 (可选)
    if (dp.contains("byte_order")) {
        auto byteOrder = byte_order_from_string(dp["byte_order"].get<std::string>());
        if (byteOrder) {
            point.byteOrder = *byteOrder;
        }
    }
    
    // 位域配置 (可选)
    if (dp.contains("bit_field") && dp["bit_field"].is_object()) {
        BitFieldConfig bitField;
        bitField.startBit = dp["bit_field"]["start_bit"].get<uint8_t>();
        bitField.bitCount = dp["bit_field"]["bit_count"].get<uint8_t>();
        point.bitField = bitField;
    }
    
    // 转换配置 (可选)
    if (dp.contains("transform") && dp["transform"].is_object()) {
        TransformConfig transform;
        transform.scale = dp["transform"]["scale"].get<double>();
        transform.offset = dp["transform"]["offset"].get<double>();
        point.transform = transform;
    }
    
    // 采集周期 (可选)
    point.pollIntervalMs = getOrDefault<uint32_t>(dp, "poll_interval_ms", 1000);
    
    // 单位 (可选)
    if (dp.contains("unit") && !dp["unit"].is_null()) {
        point.unit = dp["unit"].get<std::string>();
    }
    
    // 描述 (可选)
    if (dp.contains("description") && !dp["description"].is_null()) {
        point.description = dp["description"].get<std::string>();
    }
    
    return Result<DataPointDef, GatewayError>::ok(point);
}

Result<AlarmRule, GatewayError> JsonTemplateParser::parseAlarmRule(const nlohmann::json& alarm) {
    AlarmRule rule;
    rule.id = alarm["id"].get<std::string>();
    rule.name = alarm["name"].get<std::string>();
    rule.pointId = alarm["point_id"].get<std::string>();
    rule.message = alarm["message"].get<std::string>();
    
    // 严重级别 (可选)
    if (alarm.contains("severity")) {
        auto severity = alarm_severity_from_string(alarm["severity"].get<std::string>());
        if (severity) {
            rule.severity = *severity;
        }
    }
    
    // 告警条件
    auto conditionResult = parseAlarmCondition(alarm["condition"]);
    if (conditionResult.is_err()) {
        return Result<AlarmRule, GatewayError>::err(conditionResult.error());
    }
    rule.condition = conditionResult.value();
    
    return Result<AlarmRule, GatewayError>::ok(rule);
}

Result<AlarmCondition, GatewayError> JsonTemplateParser::parseAlarmCondition(const nlohmann::json& condition) {
    std::string type = condition["type"].get<std::string>();
    
    if (type == "greater_than") {
        return Result<AlarmCondition, GatewayError>::ok(GreaterThan{condition["value"].get<double>()});
    } else if (type == "less_than") {
        return Result<AlarmCondition, GatewayError>::ok(LessThan{condition["value"].get<double>()});
    } else if (type == "equal") {
        // 支持多种值类型
        if (condition["value"].is_boolean()) {
            return Result<AlarmCondition, GatewayError>::ok(Equal{condition["value"].get<bool>()});
        } else if (condition["value"].is_number_integer()) {
            return Result<AlarmCondition, GatewayError>::ok(Equal{condition["value"].get<int64_t>()});
        } else if (condition["value"].is_number_float()) {
            return Result<AlarmCondition, GatewayError>::ok(Equal{condition["value"].get<double>()});
        } else if (condition["value"].is_string()) {
            return Result<AlarmCondition, GatewayError>::ok(Equal{condition["value"].get<std::string>()});
        }
    } else if (type == "not_equal") {
        if (condition["value"].is_boolean()) {
            return Result<AlarmCondition, GatewayError>::ok(NotEqual{condition["value"].get<bool>()});
        } else if (condition["value"].is_number_integer()) {
            return Result<AlarmCondition, GatewayError>::ok(NotEqual{condition["value"].get<int64_t>()});
        } else if (condition["value"].is_number_float()) {
            return Result<AlarmCondition, GatewayError>::ok(NotEqual{condition["value"].get<double>()});
        } else if (condition["value"].is_string()) {
            return Result<AlarmCondition, GatewayError>::ok(NotEqual{condition["value"].get<std::string>()});
        }
    } else if (type == "in_range") {
        return Result<AlarmCondition, GatewayError>::ok(
            InRange{condition["min"].get<double>(), condition["max"].get<double>()});
    } else if (type == "out_of_range") {
        return Result<AlarmCondition, GatewayError>::ok(
            OutOfRange{condition["min"].get<double>(), condition["max"].get<double>()});
    }
    
    return Result<AlarmCondition, GatewayError>::err(
        GatewayError::templateParseError("Unknown alarm condition type: " + type));
}

Result<LinkageRule, GatewayError> JsonTemplateParser::parseLinkageRule(const nlohmann::json& linkage) {
    LinkageRule rule;
    rule.id = linkage["id"].get<std::string>();
    rule.name = linkage["name"].get<std::string>();
    rule.enabled = getOrDefault<bool>(linkage, "enabled", true);
    
    // 解析条件
    for (const auto& cond : linkage["conditions"]) {
        auto condResult = parseLinkageCondition(cond);
        if (condResult.is_err()) {
            return Result<LinkageRule, GatewayError>::err(condResult.error());
        }
        rule.conditions.push_back(condResult.value());
    }
    
    // 解析动作
    for (const auto& action : linkage["actions"]) {
        auto actionResult = parseLinkageAction(action);
        if (actionResult.is_err()) {
            return Result<LinkageRule, GatewayError>::err(actionResult.error());
        }
        rule.actions.push_back(actionResult.value());
    }
    
    return Result<LinkageRule, GatewayError>::ok(rule);
}

Result<LinkageCondition, GatewayError> JsonTemplateParser::parseLinkageCondition(const nlohmann::json& condition) {
    LinkageCondition cond;
    cond.pointId = condition["point_id"].get<std::string>();
    
    // 操作符
    std::string op = condition["operator"].get<std::string>();
    if (op == "eq") cond.op = LinkageOperator::Equal;
    else if (op == "ne") cond.op = LinkageOperator::NotEqual;
    else if (op == "gt") cond.op = LinkageOperator::GreaterThan;
    else if (op == "lt") cond.op = LinkageOperator::LessThan;
    else if (op == "ge") cond.op = LinkageOperator::GreaterOrEqual;
    else if (op == "le") cond.op = LinkageOperator::LessOrEqual;
    else {
        return Result<LinkageCondition, GatewayError>::err(
            GatewayError::templateParseError("Unknown linkage operator: " + op));
    }
    
    // 值
    if (condition["value"].is_boolean()) {
        cond.value = condition["value"].get<bool>();
    } else if (condition["value"].is_number_integer()) {
        cond.value = condition["value"].get<int64_t>();
    } else if (condition["value"].is_number_float()) {
        cond.value = condition["value"].get<double>();
    } else if (condition["value"].is_string()) {
        cond.value = condition["value"].get<std::string>();
    }
    
    return Result<LinkageCondition, GatewayError>::ok(cond);
}

Result<LinkageAction, GatewayError> JsonTemplateParser::parseLinkageAction(const nlohmann::json& action) {
    LinkageAction act;
    
    std::string type = action["type"].get<std::string>();
    if (type == "set_value") act.type = LinkageActionType::SetValue;
    else if (type == "send_command") act.type = LinkageActionType::SendCommand;
    else if (type == "trigger_alarm") act.type = LinkageActionType::TriggerAlarm;
    else {
        return Result<LinkageAction, GatewayError>::err(
            GatewayError::templateParseError("Unknown linkage action type: " + type));
    }
    
    act.targetPointId = action["target_point_id"].get<std::string>();
    
    if (action.contains("value") && !action["value"].is_null()) {
        if (action["value"].is_boolean()) {
            act.value = action["value"].get<bool>();
        } else if (action["value"].is_number_integer()) {
            act.value = action["value"].get<int64_t>();
        } else if (action["value"].is_number_float()) {
            act.value = action["value"].get<double>();
        } else if (action["value"].is_string()) {
            act.value = action["value"].get<std::string>();
        }
    }
    
    if (action.contains("command") && !action["command"].is_null()) {
        act.command = action["command"].get<std::string>();
    }
    
    return Result<LinkageAction, GatewayError>::ok(act);
}

Result<AggregationRule, GatewayError> JsonTemplateParser::parseAggregationRule(const nlohmann::json& agg) {
    AggregationRule rule;
    rule.id = agg["id"].get<std::string>();
    rule.name = agg["name"].get<std::string>();
    rule.sourcePointId = agg["source_point_id"].get<std::string>();
    rule.targetPointId = agg["target_point_id"].get<std::string>();
    
    auto aggType = aggregation_type_from_string(agg["type"].get<std::string>());
    if (!aggType) {
        return Result<AggregationRule, GatewayError>::err(
            GatewayError::templateParseError("Invalid aggregation type: " + agg["type"].get<std::string>()));
    }
    rule.type = *aggType;
    
    rule.windowSizeMs = getOrDefault<uint32_t>(agg, "window_size_ms", 60000);
    rule.intervalMs = getOrDefault<uint32_t>(agg, "interval_ms", 10000);
    
    return Result<AggregationRule, GatewayError>::ok(rule);
}

template<typename T>
T JsonTemplateParser::getOrDefault(const nlohmann::json& json, const std::string& key, T defaultValue) {
    if (json.contains(key) && !json[key].is_null()) {
        return json[key].get<T>();
    }
    return defaultValue;
}

// 显式实例化
template uint8_t JsonTemplateParser::getOrDefault<uint8_t>(const nlohmann::json&, const std::string&, uint8_t);
template uint16_t JsonTemplateParser::getOrDefault<uint16_t>(const nlohmann::json&, const std::string&, uint16_t);
template uint32_t JsonTemplateParser::getOrDefault<uint32_t>(const nlohmann::json&, const std::string&, uint32_t);
template int JsonTemplateParser::getOrDefault<int>(const nlohmann::json&, const std::string&, int);
template bool JsonTemplateParser::getOrDefault<bool>(const nlohmann::json&, const std::string&, bool);

} // namespace gateway

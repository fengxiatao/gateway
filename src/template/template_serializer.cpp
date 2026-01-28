#include "gateway/template/template_serializer.hpp"

namespace gateway {

Result<std::string, GatewayError> JsonTemplateSerializer::serialize(const DeviceTemplate& tmpl) {
    try {
        auto json = serializeTemplate(tmpl);
        return Result<std::string, GatewayError>::ok(json.dump());
    } catch (const std::exception& e) {
        return Result<std::string, GatewayError>::err(
            GatewayError::templateParseError(std::string("Serialization error: ") + e.what()));
    }
}

Result<std::string, GatewayError> JsonTemplateSerializer::serializePretty(const DeviceTemplate& tmpl, int indent) {
    try {
        auto json = serializeTemplate(tmpl);
        return Result<std::string, GatewayError>::ok(json.dump(indent));
    } catch (const std::exception& e) {
        return Result<std::string, GatewayError>::err(
            GatewayError::templateParseError(std::string("Serialization error: ") + e.what()));
    }
}

nlohmann::json JsonTemplateSerializer::serializeTemplate(const DeviceTemplate& tmpl) {
    nlohmann::json json;
    
    json["id"] = tmpl.id;
    json["version"] = tmpl.version;
    json["name"] = tmpl.name;
    
    if (tmpl.description) {
        json["description"] = *tmpl.description;
    }
    
    json["protocol"] = serializeProtocol(tmpl.protocol);
    
    json["data_points"] = nlohmann::json::array();
    for (const auto& dp : tmpl.dataPoints) {
        json["data_points"].push_back(serializeDataPoint(dp));
    }
    
    if (!tmpl.alarms.empty()) {
        json["alarms"] = nlohmann::json::array();
        for (const auto& alarm : tmpl.alarms) {
            json["alarms"].push_back(serializeAlarmRule(alarm));
        }
    }
    
    if (!tmpl.linkages.empty()) {
        json["linkages"] = nlohmann::json::array();
        for (const auto& linkage : tmpl.linkages) {
            json["linkages"].push_back(serializeLinkageRule(linkage));
        }
    }
    
    if (!tmpl.aggregations.empty()) {
        json["aggregations"] = nlohmann::json::array();
        for (const auto& agg : tmpl.aggregations) {
            json["aggregations"].push_back(serializeAggregationRule(agg));
        }
    }
    
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeProtocol(const ProtocolConfig& protocol) {
    return std::visit([this](auto&& config) -> nlohmann::json {
        using T = std::decay_t<decltype(config)>;
        if constexpr (std::is_same_v<T, ModbusRtuConfig>) {
            return serializeModbusRtu(config);
        } else if constexpr (std::is_same_v<T, ModbusTcpConfig>) {
            return serializeModbusTcp(config);
        } else if constexpr (std::is_same_v<T, MqttConfig>) {
            return serializeMqtt(config);
        } else if constexpr (std::is_same_v<T, OpcUaConfig>) {
            return serializeOpcUa(config);
        } else if constexpr (std::is_same_v<T, BacnetIpConfig>) {
            return serializeBacnetIp(config);
        } else if constexpr (std::is_same_v<T, Dlt645Config>) {
            return serializeDlt645(config);
        } else if constexpr (std::is_same_v<T, XiaomiCloudConfig>) {
            return serializeXiaomiCloud(config);
        } else if constexpr (std::is_same_v<T, TuyaCloudConfig>) {
            return serializeTuyaCloud(config);
        }
        return nlohmann::json{};
    }, protocol);
}

nlohmann::json JsonTemplateSerializer::serializeModbusRtu(const ModbusRtuConfig& config) {
    nlohmann::json json;
    json["type"] = "modbus_rtu";
    json["port"] = config.port;
    json["baud_rate"] = config.baudRate;
    json["data_bits"] = config.dataBits;
    json["stop_bits"] = config.stopBits;
    json["parity"] = parity_to_string(config.parity);
    json["slave_id"] = config.slaveId;
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeModbusTcp(const ModbusTcpConfig& config) {
    nlohmann::json json;
    json["type"] = "modbus_tcp";
    json["host"] = config.host;
    json["port"] = config.port;
    json["unit_id"] = config.unitId;
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeMqtt(const MqttConfig& config) {
    nlohmann::json json;
    json["type"] = "mqtt";
    json["broker"] = config.broker;
    json["port"] = config.port;
    json["client_id"] = config.clientId;
    
    if (config.username) {
        json["username"] = *config.username;
    }
    if (config.password) {
        json["password"] = *config.password;
    }
    json["use_tls"] = config.useTls;
    
    if (!config.topics.empty()) {
        json["topics"] = nlohmann::json::array();
        for (const auto& topic : config.topics) {
            nlohmann::json t;
            t["topic"] = topic.topic;
            t["qos"] = topic.qos;
            t["subscribe"] = topic.subscribe;
            json["topics"].push_back(t);
        }
    }
    
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeOpcUa(const OpcUaConfig& config) {
    nlohmann::json json;
    json["type"] = "opc_ua";
    json["endpoint"] = config.endpoint;
    json["security_policy"] = security_policy_to_string(config.securityPolicy);
    
    if (config.username) {
        json["username"] = *config.username;
    }
    if (config.password) {
        json["password"] = *config.password;
    }
    
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeBacnetIp(const BacnetIpConfig& config) {
    nlohmann::json json;
    json["type"] = "bacnet_ip";
    json["device_id"] = config.deviceId;
    json["network"] = config.network;
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeDlt645(const Dlt645Config& config) {
    nlohmann::json json;
    json["type"] = "dlt645";
    json["port"] = config.port;
    json["baud_rate"] = config.baudRate;
    json["meter_address"] = config.meterAddress;
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeXiaomiCloud(const XiaomiCloudConfig& config) {
    nlohmann::json json;
    json["type"] = "xiaomi_cloud";
    json["app_id"] = config.appId;
    json["app_secret"] = config.appSecret;
    json["region"] = config.region;
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeTuyaCloud(const TuyaCloudConfig& config) {
    nlohmann::json json;
    json["type"] = "tuya_cloud";
    json["access_id"] = config.accessId;
    json["access_secret"] = config.accessSecret;
    json["region"] = config.region;
    return json;
}


nlohmann::json JsonTemplateSerializer::serializeDataPoint(const DataPointDef& dp) {
    nlohmann::json json;
    
    json["id"] = dp.id;
    json["name"] = dp.name;
    json["data_type"] = data_type_to_string(dp.dataType);
    json["access"] = access_mode_to_string(dp.access);
    json["address"] = dp.address;
    json["byte_order"] = byte_order_to_string(dp.byteOrder);
    json["poll_interval_ms"] = dp.pollIntervalMs;
    
    if (dp.bitField) {
        json["bit_field"] = {
            {"start_bit", dp.bitField->startBit},
            {"bit_count", dp.bitField->bitCount}
        };
    }
    
    if (dp.transform) {
        json["transform"] = {
            {"scale", dp.transform->scale},
            {"offset", dp.transform->offset}
        };
    }
    
    if (dp.unit) {
        json["unit"] = *dp.unit;
    }
    
    if (dp.description) {
        json["description"] = *dp.description;
    }
    
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeAlarmRule(const AlarmRule& alarm) {
    nlohmann::json json;
    
    json["id"] = alarm.id;
    json["name"] = alarm.name;
    json["point_id"] = alarm.pointId;
    json["condition"] = serializeAlarmCondition(alarm.condition);
    json["severity"] = alarm_severity_to_string(alarm.severity);
    json["message"] = alarm.message;
    
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeAlarmCondition(const AlarmCondition& condition) {
    return std::visit([this](auto&& cond) -> nlohmann::json {
        using T = std::decay_t<decltype(cond)>;
        nlohmann::json json;
        
        if constexpr (std::is_same_v<T, GreaterThan>) {
            json["type"] = "greater_than";
            json["value"] = cond.threshold;
        } else if constexpr (std::is_same_v<T, LessThan>) {
            json["type"] = "less_than";
            json["value"] = cond.threshold;
        } else if constexpr (std::is_same_v<T, Equal>) {
            json["type"] = "equal";
            json["value"] = serializeValue(cond.value);
        } else if constexpr (std::is_same_v<T, NotEqual>) {
            json["type"] = "not_equal";
            json["value"] = serializeValue(cond.value);
        } else if constexpr (std::is_same_v<T, InRange>) {
            json["type"] = "in_range";
            json["min"] = cond.min;
            json["max"] = cond.max;
        } else if constexpr (std::is_same_v<T, OutOfRange>) {
            json["type"] = "out_of_range";
            json["min"] = cond.min;
            json["max"] = cond.max;
        }
        
        return json;
    }, condition);
}

nlohmann::json JsonTemplateSerializer::serializeLinkageRule(const LinkageRule& linkage) {
    nlohmann::json json;
    
    json["id"] = linkage.id;
    json["name"] = linkage.name;
    json["enabled"] = linkage.enabled;
    
    json["conditions"] = nlohmann::json::array();
    for (const auto& cond : linkage.conditions) {
        json["conditions"].push_back(serializeLinkageCondition(cond));
    }
    
    json["actions"] = nlohmann::json::array();
    for (const auto& action : linkage.actions) {
        json["actions"].push_back(serializeLinkageAction(action));
    }
    
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeLinkageCondition(const LinkageCondition& condition) {
    nlohmann::json json;
    
    json["point_id"] = condition.pointId;
    json["operator"] = linkage_operator_to_string(condition.op);
    json["value"] = serializeValue(condition.value);
    
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeLinkageAction(const LinkageAction& action) {
    nlohmann::json json;
    
    switch (action.type) {
        case LinkageActionType::SetValue:
            json["type"] = "set_value";
            break;
        case LinkageActionType::SendCommand:
            json["type"] = "send_command";
            break;
        case LinkageActionType::TriggerAlarm:
            json["type"] = "trigger_alarm";
            break;
    }
    
    json["target_point_id"] = action.targetPointId;
    
    if (action.value) {
        json["value"] = serializeValue(*action.value);
    }
    
    if (action.command) {
        json["command"] = *action.command;
    }
    
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeAggregationRule(const AggregationRule& agg) {
    nlohmann::json json;
    
    json["id"] = agg.id;
    json["name"] = agg.name;
    json["source_point_id"] = agg.sourcePointId;
    json["target_point_id"] = agg.targetPointId;
    json["type"] = aggregation_type_to_string(agg.type);
    json["window_size_ms"] = agg.windowSizeMs;
    json["interval_ms"] = agg.intervalMs;
    
    return json;
}

nlohmann::json JsonTemplateSerializer::serializeValue(const Value& value) {
    return std::visit([](auto&& v) -> nlohmann::json {
        return nlohmann::json(v);
    }, value);
}

} // namespace gateway

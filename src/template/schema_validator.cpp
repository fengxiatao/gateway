#include "gateway/template/schema_validator.hpp"
#include <regex>
#include <algorithm>

namespace gateway {

// 有效值定义
const std::vector<std::string> DeviceTemplateSchemaValidator::VALID_PROTOCOL_TYPES = {
    "modbus_rtu", "modbus_tcp", "mqtt", "opc_ua", "bacnet_ip", "dlt645", "xiaomi_cloud", "tuya_cloud"
};

const std::vector<std::string> DeviceTemplateSchemaValidator::VALID_DATA_TYPES = {
    "bool", "int8", "int16", "int32", "int64", "uint8", "uint16", "uint32", "uint64", "float32", "float64", "string"
};

const std::vector<std::string> DeviceTemplateSchemaValidator::VALID_ACCESS_MODES = {
    "read", "write", "read_write"
};

const std::vector<std::string> DeviceTemplateSchemaValidator::VALID_BYTE_ORDERS = {
    "big_endian", "little_endian", "big_endian_swap", "little_endian_swap"
};

const std::vector<std::string> DeviceTemplateSchemaValidator::VALID_ALARM_SEVERITIES = {
    "info", "warning", "error", "critical"
};

const std::vector<std::string> DeviceTemplateSchemaValidator::VALID_ALARM_CONDITION_TYPES = {
    "greater_than", "less_than", "equal", "not_equal", "in_range", "out_of_range"
};

const std::vector<std::string> DeviceTemplateSchemaValidator::VALID_AGGREGATION_TYPES = {
    "average", "max", "min", "sum", "count"
};

const std::vector<std::string> DeviceTemplateSchemaValidator::VALID_PARITY_VALUES = {
    "none", "odd", "even"
};

ValidationResult DeviceTemplateSchemaValidator::validate(const std::string& jsonStr) {
    ValidationResult result;
    
    try {
        auto json = nlohmann::json::parse(jsonStr);
        return validate(json);
    } catch (const nlohmann::json::parse_error& e) {
        // 提取行号和列号信息
        std::string msg = e.what();
        int line = -1, col = -1;
        
        // nlohmann/json 错误格式: "[json.exception.parse_error.101] parse error at line X, column Y: ..."
        std::regex lineColRegex(R"(at line (\d+), column (\d+))");
        std::smatch match;
        if (std::regex_search(msg, match, lineColRegex)) {
            line = std::stoi(match[1].str());
            col = std::stoi(match[2].str());
        }
        
        // 提取更友好的错误消息
        std::string friendlyMsg = "JSON parse error";
        size_t colonPos = msg.rfind(": ");
        if (colonPos != std::string::npos) {
            friendlyMsg = msg.substr(colonPos + 2);
        }
        
        result.addError("", friendlyMsg, line, col);
    }
    
    return result;
}

ValidationResult DeviceTemplateSchemaValidator::validate(const nlohmann::json& json) {
    ValidationResult result;
    validateRoot(json, result);
    return result;
}

void DeviceTemplateSchemaValidator::validateRoot(const nlohmann::json& json, ValidationResult& result) {
    if (!json.is_object()) {
        result.addError("", "Root must be an object");
        return;
    }
    
    // 必需字段
    checkStringField(json, "id", "", result);
    checkStringField(json, "version", "", result);
    checkStringField(json, "name", "", result);
    
    // 可选字段
    checkStringField(json, "description", "", result, false);
    
    // 验证版本格式 (x.y.z)
    if (json.contains("version") && json["version"].is_string()) {
        std::string version = json["version"].get<std::string>();
        std::regex versionRegex(R"(^\d+\.\d+\.\d+$)");
        if (!std::regex_match(version, versionRegex)) {
            result.addError("/version", "Version must be in format 'x.y.z' (e.g., '1.0.0')");
        }
    }
    
    // 协议配置 (必需)
    if (!json.contains("protocol")) {
        result.addError("/protocol", "Missing required field: protocol");
    } else if (!json["protocol"].is_object()) {
        result.addError("/protocol", "Protocol must be an object");
    } else {
        validateProtocol(json["protocol"], "/protocol", result);
    }
    
    // 数据点 (必需)
    if (!json.contains("data_points")) {
        result.addError("/data_points", "Missing required field: data_points");
    } else if (!json["data_points"].is_array()) {
        result.addError("/data_points", "data_points must be an array");
    } else {
        validateDataPoints(json["data_points"], "/data_points", result);
    }
    
    // 告警规则 (可选)
    if (json.contains("alarms")) {
        if (!json["alarms"].is_array()) {
            result.addError("/alarms", "alarms must be an array");
        } else {
            validateAlarms(json["alarms"], "/alarms", result);
        }
    }
    
    // 联动规则 (可选)
    if (json.contains("linkages")) {
        if (!json["linkages"].is_array()) {
            result.addError("/linkages", "linkages must be an array");
        } else {
            validateLinkages(json["linkages"], "/linkages", result);
        }
    }
    
    // 聚合规则 (可选)
    if (json.contains("aggregations")) {
        if (!json["aggregations"].is_array()) {
            result.addError("/aggregations", "aggregations must be an array");
        } else {
            validateAggregations(json["aggregations"], "/aggregations", result);
        }
    }
}


void DeviceTemplateSchemaValidator::validateProtocol(const nlohmann::json& protocol, 
                                                      const std::string& basePath, 
                                                      ValidationResult& result) {
    // 协议类型 (必需)
    checkEnumField(protocol, "type", VALID_PROTOCOL_TYPES, basePath, result);
    
    if (!protocol.contains("type") || !protocol["type"].is_string()) {
        return; // 无法继续验证特定协议字段
    }
    
    std::string protocolType = protocol["type"].get<std::string>();
    
    // 根据协议类型验证特定字段
    if (protocolType == "modbus_rtu") {
        checkStringField(protocol, "port", basePath, result);
        checkNumberField(protocol, "baud_rate", basePath, result, false);
        checkNumberField(protocol, "data_bits", basePath, result, false);
        checkNumberField(protocol, "stop_bits", basePath, result, false);
        checkEnumField(protocol, "parity", VALID_PARITY_VALUES, basePath, result, false);
        checkNumberField(protocol, "slave_id", basePath, result);
    } else if (protocolType == "modbus_tcp") {
        checkStringField(protocol, "host", basePath, result);
        checkNumberField(protocol, "port", basePath, result, false);
        checkNumberField(protocol, "unit_id", basePath, result, false);
    } else if (protocolType == "mqtt") {
        checkStringField(protocol, "broker", basePath, result);
        checkNumberField(protocol, "port", basePath, result, false);
        checkStringField(protocol, "client_id", basePath, result);
        checkStringField(protocol, "username", basePath, result, false);
        checkStringField(protocol, "password", basePath, result, false);
    } else if (protocolType == "opc_ua") {
        checkStringField(protocol, "endpoint", basePath, result);
    } else if (protocolType == "bacnet_ip") {
        checkNumberField(protocol, "device_id", basePath, result);
        checkStringField(protocol, "network", basePath, result);
    } else if (protocolType == "dlt645") {
        checkStringField(protocol, "port", basePath, result);
        checkNumberField(protocol, "baud_rate", basePath, result, false);
        checkStringField(protocol, "meter_address", basePath, result);
    } else if (protocolType == "xiaomi_cloud") {
        checkStringField(protocol, "app_id", basePath, result);
        checkStringField(protocol, "app_secret", basePath, result);
        checkStringField(protocol, "region", basePath, result);
    } else if (protocolType == "tuya_cloud") {
        checkStringField(protocol, "access_id", basePath, result);
        checkStringField(protocol, "access_secret", basePath, result);
        checkStringField(protocol, "region", basePath, result);
    }
}

void DeviceTemplateSchemaValidator::validateDataPoints(const nlohmann::json& dataPoints,
                                                        const std::string& basePath,
                                                        ValidationResult& result) {
    if (dataPoints.empty()) {
        result.addError(basePath, "data_points array must not be empty");
        return;
    }
    
    for (size_t i = 0; i < dataPoints.size(); ++i) {
        std::string path = basePath + "/" + std::to_string(i);
        if (!dataPoints[i].is_object()) {
            result.addError(path, "Data point must be an object");
            continue;
        }
        validateDataPoint(dataPoints[i], path, result);
    }
}

void DeviceTemplateSchemaValidator::validateDataPoint(const nlohmann::json& dp,
                                                       const std::string& basePath,
                                                       ValidationResult& result) {
    // 必需字段
    checkStringField(dp, "id", basePath, result);
    checkStringField(dp, "name", basePath, result);
    checkEnumField(dp, "data_type", VALID_DATA_TYPES, basePath, result);
    checkEnumField(dp, "access", VALID_ACCESS_MODES, basePath, result);
    
    // address 必需
    if (!dp.contains("address")) {
        result.addError(basePath + "/address", "Missing required field: address");
    } else if (!dp["address"].is_object()) {
        result.addError(basePath + "/address", "address must be an object");
    }
    
    // 可选字段
    checkEnumField(dp, "byte_order", VALID_BYTE_ORDERS, basePath, result, false);
    checkNumberField(dp, "poll_interval_ms", basePath, result, false);
    checkStringField(dp, "unit", basePath, result, false);
    checkStringField(dp, "description", basePath, result, false);
    
    // 位域配置 (可选)
    if (dp.contains("bit_field")) {
        if (!dp["bit_field"].is_object()) {
            result.addError(basePath + "/bit_field", "bit_field must be an object");
        } else {
            checkNumberField(dp["bit_field"], "start_bit", basePath + "/bit_field", result);
            checkNumberField(dp["bit_field"], "bit_count", basePath + "/bit_field", result);
        }
    }
    
    // 转换配置 (可选)
    if (dp.contains("transform")) {
        if (!dp["transform"].is_object()) {
            result.addError(basePath + "/transform", "transform must be an object");
        } else {
            checkNumberField(dp["transform"], "scale", basePath + "/transform", result);
            checkNumberField(dp["transform"], "offset", basePath + "/transform", result);
        }
    }
}

void DeviceTemplateSchemaValidator::validateAlarms(const nlohmann::json& alarms,
                                                    const std::string& basePath,
                                                    ValidationResult& result) {
    for (size_t i = 0; i < alarms.size(); ++i) {
        std::string path = basePath + "/" + std::to_string(i);
        if (!alarms[i].is_object()) {
            result.addError(path, "Alarm rule must be an object");
            continue;
        }
        validateAlarm(alarms[i], path, result);
    }
}

void DeviceTemplateSchemaValidator::validateAlarm(const nlohmann::json& alarm,
                                                   const std::string& basePath,
                                                   ValidationResult& result) {
    checkStringField(alarm, "id", basePath, result);
    checkStringField(alarm, "name", basePath, result);
    checkStringField(alarm, "point_id", basePath, result);
    checkEnumField(alarm, "severity", VALID_ALARM_SEVERITIES, basePath, result, false);
    checkStringField(alarm, "message", basePath, result);
    
    // 条件 (必需)
    if (!alarm.contains("condition")) {
        result.addError(basePath + "/condition", "Missing required field: condition");
    } else if (!alarm["condition"].is_object()) {
        result.addError(basePath + "/condition", "condition must be an object");
    } else {
        checkEnumField(alarm["condition"], "type", VALID_ALARM_CONDITION_TYPES, 
                      basePath + "/condition", result);
        
        // 根据条件类型验证值
        if (alarm["condition"].contains("type") && alarm["condition"]["type"].is_string()) {
            std::string condType = alarm["condition"]["type"].get<std::string>();
            if (condType == "greater_than" || condType == "less_than") {
                checkNumberField(alarm["condition"], "value", basePath + "/condition", result);
            } else if (condType == "in_range" || condType == "out_of_range") {
                checkNumberField(alarm["condition"], "min", basePath + "/condition", result);
                checkNumberField(alarm["condition"], "max", basePath + "/condition", result);
            }
        }
    }
}

void DeviceTemplateSchemaValidator::validateLinkages(const nlohmann::json& linkages,
                                                      const std::string& basePath,
                                                      ValidationResult& result) {
    for (size_t i = 0; i < linkages.size(); ++i) {
        std::string path = basePath + "/" + std::to_string(i);
        if (!linkages[i].is_object()) {
            result.addError(path, "Linkage rule must be an object");
            continue;
        }
        
        const auto& linkage = linkages[i];
        checkStringField(linkage, "id", path, result);
        checkStringField(linkage, "name", path, result);
        checkArrayField(linkage, "conditions", path, result);
        checkArrayField(linkage, "actions", path, result);
    }
}

void DeviceTemplateSchemaValidator::validateAggregations(const nlohmann::json& aggregations,
                                                          const std::string& basePath,
                                                          ValidationResult& result) {
    for (size_t i = 0; i < aggregations.size(); ++i) {
        std::string path = basePath + "/" + std::to_string(i);
        if (!aggregations[i].is_object()) {
            result.addError(path, "Aggregation rule must be an object");
            continue;
        }
        
        const auto& agg = aggregations[i];
        checkStringField(agg, "id", path, result);
        checkStringField(agg, "name", path, result);
        checkStringField(agg, "source_point_id", path, result);
        checkStringField(agg, "target_point_id", path, result);
        checkEnumField(agg, "type", VALID_AGGREGATION_TYPES, path, result);
        checkNumberField(agg, "window_size_ms", path, result, false);
        checkNumberField(agg, "interval_ms", path, result, false);
    }
}

// 辅助方法实现
void DeviceTemplateSchemaValidator::checkRequiredField(const nlohmann::json& json, 
                                                        const std::string& field,
                                                        const std::string& basePath, 
                                                        ValidationResult& result) {
    if (!json.contains(field)) {
        result.addError(basePath + "/" + field, "Missing required field: " + field);
    }
}

void DeviceTemplateSchemaValidator::checkStringField(const nlohmann::json& json,
                                                      const std::string& field,
                                                      const std::string& basePath,
                                                      ValidationResult& result,
                                                      bool required) {
    if (!json.contains(field)) {
        if (required) {
            result.addError(basePath + "/" + field, "Missing required field: " + field);
        }
        return;
    }
    
    if (!json[field].is_string()) {
        result.addError(basePath + "/" + field, field + " must be a string");
    } else if (required && json[field].get<std::string>().empty()) {
        result.addError(basePath + "/" + field, field + " must not be empty");
    }
}

void DeviceTemplateSchemaValidator::checkNumberField(const nlohmann::json& json,
                                                      const std::string& field,
                                                      const std::string& basePath,
                                                      ValidationResult& result,
                                                      bool required) {
    if (!json.contains(field)) {
        if (required) {
            result.addError(basePath + "/" + field, "Missing required field: " + field);
        }
        return;
    }
    
    if (!json[field].is_number()) {
        result.addError(basePath + "/" + field, field + " must be a number");
    }
}

void DeviceTemplateSchemaValidator::checkArrayField(const nlohmann::json& json,
                                                     const std::string& field,
                                                     const std::string& basePath,
                                                     ValidationResult& result,
                                                     bool required) {
    if (!json.contains(field)) {
        if (required) {
            result.addError(basePath + "/" + field, "Missing required field: " + field);
        }
        return;
    }
    
    if (!json[field].is_array()) {
        result.addError(basePath + "/" + field, field + " must be an array");
    }
}

void DeviceTemplateSchemaValidator::checkEnumField(const nlohmann::json& json,
                                                    const std::string& field,
                                                    const std::vector<std::string>& validValues,
                                                    const std::string& basePath,
                                                    ValidationResult& result,
                                                    bool required) {
    if (!json.contains(field)) {
        if (required) {
            result.addError(basePath + "/" + field, "Missing required field: " + field);
        }
        return;
    }
    
    if (!json[field].is_string()) {
        result.addError(basePath + "/" + field, field + " must be a string");
        return;
    }
    
    std::string value = json[field].get<std::string>();
    if (std::find(validValues.begin(), validValues.end(), value) == validValues.end()) {
        std::string validList;
        for (size_t i = 0; i < validValues.size(); ++i) {
            if (i > 0) validList += ", ";
            validList += "'" + validValues[i] + "'";
        }
        result.addError(basePath + "/" + field, 
                       "Invalid value '" + value + "' for " + field + ". Valid values: " + validList);
    }
}

} // namespace gateway

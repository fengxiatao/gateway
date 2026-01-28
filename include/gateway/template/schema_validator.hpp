#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include <optional>

namespace gateway {

/**
 * @brief Schema 验证错误详情
 */
struct ValidationError {
    std::string path;       // JSON 路径 (如 "/protocol/type")
    std::string message;    // 错误消息
    int line = -1;          // 行号 (-1 表示未知)
    int column = -1;        // 列号 (-1 表示未知)
    
    std::string to_string() const {
        std::string result = message;
        if (!path.empty()) {
            result += " at path: " + path;
        }
        if (line >= 0) {
            result += " (line " + std::to_string(line);
            if (column >= 0) {
                result += ", column " + std::to_string(column);
            }
            result += ")";
        }
        return result;
    }
};

/**
 * @brief Schema 验证结果
 */
struct ValidationResult {
    bool valid = true;
    std::vector<ValidationError> errors;
    
    void addError(const std::string& path, const std::string& message, int line = -1, int col = -1) {
        valid = false;
        errors.push_back({path, message, line, col});
    }
    
    std::string getErrorSummary() const {
        if (valid) return "Validation successful";
        std::string summary;
        for (const auto& err : errors) {
            if (!summary.empty()) summary += "; ";
            summary += err.to_string();
        }
        return summary;
    }
};

/**
 * @brief JSON Schema 验证器接口
 */
class ISchemaValidator {
public:
    virtual ~ISchemaValidator() = default;
    
    /**
     * @brief 验证 JSON 字符串是否符合 Schema
     * @param json JSON 字符串
     * @return 验证结果
     */
    virtual ValidationResult validate(const std::string& json) = 0;
    
    /**
     * @brief 验证 JSON 对象是否符合 Schema
     * @param json JSON 对象
     * @return 验证结果
     */
    virtual ValidationResult validate(const nlohmann::json& json) = 0;
};

/**
 * @brief 设备模板 Schema 验证器
 * 
 * 验证设备模板 JSON 是否符合预定义的 Schema
 */
class DeviceTemplateSchemaValidator : public ISchemaValidator {
public:
    DeviceTemplateSchemaValidator() = default;
    
    ValidationResult validate(const std::string& jsonStr) override;
    ValidationResult validate(const nlohmann::json& json) override;

private:
    // 验证各部分
    void validateRoot(const nlohmann::json& json, ValidationResult& result);
    void validateProtocol(const nlohmann::json& protocol, const std::string& basePath, ValidationResult& result);
    void validateDataPoints(const nlohmann::json& dataPoints, const std::string& basePath, ValidationResult& result);
    void validateDataPoint(const nlohmann::json& dp, const std::string& basePath, ValidationResult& result);
    void validateAlarms(const nlohmann::json& alarms, const std::string& basePath, ValidationResult& result);
    void validateAlarm(const nlohmann::json& alarm, const std::string& basePath, ValidationResult& result);
    void validateLinkages(const nlohmann::json& linkages, const std::string& basePath, ValidationResult& result);
    void validateAggregations(const nlohmann::json& aggregations, const std::string& basePath, ValidationResult& result);
    
    // 辅助方法
    void checkRequiredField(const nlohmann::json& json, const std::string& field, 
                           const std::string& basePath, ValidationResult& result);
    void checkStringField(const nlohmann::json& json, const std::string& field,
                         const std::string& basePath, ValidationResult& result, bool required = true);
    void checkNumberField(const nlohmann::json& json, const std::string& field,
                         const std::string& basePath, ValidationResult& result, bool required = true);
    void checkArrayField(const nlohmann::json& json, const std::string& field,
                        const std::string& basePath, ValidationResult& result, bool required = true);
    void checkEnumField(const nlohmann::json& json, const std::string& field,
                       const std::vector<std::string>& validValues,
                       const std::string& basePath, ValidationResult& result, bool required = true);
    
    // 有效值列表
    static const std::vector<std::string> VALID_PROTOCOL_TYPES;
    static const std::vector<std::string> VALID_DATA_TYPES;
    static const std::vector<std::string> VALID_ACCESS_MODES;
    static const std::vector<std::string> VALID_BYTE_ORDERS;
    static const std::vector<std::string> VALID_ALARM_SEVERITIES;
    static const std::vector<std::string> VALID_ALARM_CONDITION_TYPES;
    static const std::vector<std::string> VALID_AGGREGATION_TYPES;
    static const std::vector<std::string> VALID_PARITY_VALUES;
};

} // namespace gateway

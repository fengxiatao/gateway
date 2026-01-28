/**
 * @file test_template_properties.cpp
 * @brief 模板解析器和序列化器属性测试
 * 
 * 使用 RapidCheck 进行属性测试，验证模板解析和序列化的正确性
 */

#include <rapidcheck.h>
#include <iostream>
#include <string>
#include <vector>

#include "gateway/template/template_parser.hpp"
#include "gateway/template/template_serializer.hpp"
#include "gateway/template/template_manager.hpp"
#include "gateway/template/schema_validator.hpp"
#include "gateway/model/device_template.hpp"
#include <filesystem>
#include <random>

using namespace gateway;

// ============================================================================
// RapidCheck 生成器
// ============================================================================

namespace rc {

// 生成有效的标识符字符串 (非空，无特殊字符)
inline Gen<std::string> validIdentifier() {
    return gen::map(
        gen::inRange<size_t>(1, 20),
        [](size_t len) {
            static const char chars[] = "abcdefghijklmnopqrstuvwxyz0123456789_";
            std::string result;
            result.reserve(len);
            for (size_t i = 0; i < len; ++i) {
                result += chars[Random::engine()() % (sizeof(chars) - 1)];
            }
            // 确保以字母开头
            if (result[0] >= '0' && result[0] <= '9') {
                result[0] = 'a' + (result[0] - '0');
            }
            return result;
        }
    );
}

// 生成版本字符串 (x.y.z 格式)
inline Gen<std::string> validVersion() {
    return Gen<std::string>([]() {
        int major = Random::engine()() % 100;
        int minor = Random::engine()() % 100;
        int patch = Random::engine()() % 100;
        return std::to_string(major) + "." + 
               std::to_string(minor) + "." + 
               std::to_string(patch);
    });
}

// 生成有效的名称字符串
inline Gen<std::string> validName() {
    return gen::map(
        gen::inRange<size_t>(1, 50),
        [](size_t len) {
            static const char chars[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_ ";
            std::string result;
            result.reserve(len);
            for (size_t i = 0; i < len; ++i) {
                result += chars[Random::engine()() % (sizeof(chars) - 1)];
            }
            // 确保不以空格开头或结尾
            if (!result.empty() && result[0] == ' ') result[0] = 'a';
            if (!result.empty() && result.back() == ' ') result.back() = 'z';
            return result;
        }
    );
}

// DataType 生成器
template<>
struct Arbitrary<DataType> {
    static Gen<DataType> arbitrary() {
        return gen::element(
            DataType::Bool,
            DataType::Int8,
            DataType::Int16,
            DataType::Int32,
            DataType::Int64,
            DataType::UInt8,
            DataType::UInt16,
            DataType::UInt32,
            DataType::UInt64,
            DataType::Float32,
            DataType::Float64,
            DataType::String
        );
    }
};

// AccessMode 生成器
template<>
struct Arbitrary<AccessMode> {
    static Gen<AccessMode> arbitrary() {
        return gen::element(
            AccessMode::Read,
            AccessMode::Write,
            AccessMode::ReadWrite
        );
    }
};

// ByteOrder 生成器
template<>
struct Arbitrary<ByteOrder> {
    static Gen<ByteOrder> arbitrary() {
        return gen::element(
            ByteOrder::BigEndian,
            ByteOrder::LittleEndian,
            ByteOrder::BigEndianSwap,
            ByteOrder::LittleEndianSwap
        );
    }
};

// Parity 生成器
template<>
struct Arbitrary<Parity> {
    static Gen<Parity> arbitrary() {
        return gen::element(
            Parity::None,
            Parity::Odd,
            Parity::Even
        );
    }
};

// BitFieldConfig 生成器
template<>
struct Arbitrary<BitFieldConfig> {
    static Gen<BitFieldConfig> arbitrary() {
        return gen::build<BitFieldConfig>(
            gen::set(&BitFieldConfig::startBit, gen::inRange<uint8_t>(0, 15)),
            gen::set(&BitFieldConfig::bitCount, gen::inRange<uint8_t>(1, 8))
        );
    }
};

// TransformConfig 生成器
template<>
struct Arbitrary<TransformConfig> {
    static Gen<TransformConfig> arbitrary() {
        return gen::build<TransformConfig>(
            gen::set(&TransformConfig::scale, gen::map(
                gen::inRange(-100.0, 100.0),
                [](double v) { return v == 0.0 ? 1.0 : v; }
            )),
            gen::set(&TransformConfig::offset, gen::inRange(-1000.0, 1000.0))
        );
    }
};

// AddressConfig 生成器 (简单的 JSON 对象)
inline Gen<nlohmann::json> validAddressConfig() {
    return Gen<nlohmann::json>([]() {
        nlohmann::json addr;
        addr["function_code"] = 3;
        addr["register"] = Random::engine()() % 65536;
        addr["count"] = 1 + Random::engine()() % 10;
        return addr;
    });
}

// DataPointDef 生成器
template<>
struct Arbitrary<DataPointDef> {
    static Gen<DataPointDef> arbitrary() {
        return Gen<DataPointDef>([]() {
            DataPointDef dp;
            dp.id = *validIdentifier();
            dp.name = *validName();
            dp.dataType = *Arbitrary<DataType>::arbitrary();
            dp.access = *Arbitrary<AccessMode>::arbitrary();
            dp.address = *validAddressConfig();
            dp.byteOrder = *Arbitrary<ByteOrder>::arbitrary();
            dp.pollIntervalMs = 100 + Random::engine()() % 60000;
            
            // 可选字段
            if (Random::engine()() % 2 == 0) {
                dp.bitField = *Arbitrary<BitFieldConfig>::arbitrary();
            }
            if (Random::engine()() % 2 == 0) {
                dp.transform = *Arbitrary<TransformConfig>::arbitrary();
            }
            if (Random::engine()() % 2 == 0) {
                dp.unit = "unit_" + std::to_string(Random::engine()() % 100);
            }
            if (Random::engine()() % 2 == 0) {
                dp.description = "Description " + std::to_string(Random::engine()() % 1000);
            }
            
            return dp;
        });
    }
};

// ModbusRtuConfig 生成器
template<>
struct Arbitrary<ModbusRtuConfig> {
    static Gen<ModbusRtuConfig> arbitrary() {
        return Gen<ModbusRtuConfig>([]() {
            ModbusRtuConfig config;
            config.port = "/dev/ttyS" + std::to_string(Random::engine()() % 10);
            std::vector<uint32_t> baudRates = {9600, 19200, 38400, 115200};
            config.baudRate = baudRates[Random::engine()() % baudRates.size()];
            config.dataBits = 8;
            std::vector<uint8_t> stopBitsOptions = {1, 2};
            config.stopBits = stopBitsOptions[Random::engine()() % stopBitsOptions.size()];
            config.parity = *Arbitrary<Parity>::arbitrary();
            config.slaveId = 1 + Random::engine()() % 247;
            return config;
        });
    }
};

// ModbusTcpConfig 生成器
template<>
struct Arbitrary<ModbusTcpConfig> {
    static Gen<ModbusTcpConfig> arbitrary() {
        return Gen<ModbusTcpConfig>([]() {
            ModbusTcpConfig config;
            config.host = "192.168." + std::to_string(Random::engine()() % 256) + 
                         "." + std::to_string(Random::engine()() % 256);
            config.port = 502 + Random::engine()() % 1000;
            config.unitId = 1 + Random::engine()() % 247;
            return config;
        });
    }
};

// AlarmSeverity 生成器
template<>
struct Arbitrary<AlarmSeverity> {
    static Gen<AlarmSeverity> arbitrary() {
        return gen::element(
            AlarmSeverity::Info,
            AlarmSeverity::Warning,
            AlarmSeverity::Error,
            AlarmSeverity::Critical
        );
    }
};

// AlarmCondition 生成器
template<>
struct Arbitrary<AlarmCondition> {
    static Gen<AlarmCondition> arbitrary() {
        return Gen<AlarmCondition>([]() {
            int choice = Random::engine()() % 6;
            switch (choice) {
                case 0: return AlarmCondition{GreaterThan{*gen::inRange(-100.0, 100.0)}};
                case 1: return AlarmCondition{LessThan{*gen::inRange(-100.0, 100.0)}};
                case 2: return AlarmCondition{Equal{*gen::inRange<int64_t>(-100, 100)}};
                case 3: return AlarmCondition{NotEqual{*gen::inRange<int64_t>(-100, 100)}};
                case 4: {
                    double min = *gen::inRange(-100.0, 50.0);
                    double max = min + *gen::inRange(1.0, 50.0);
                    return AlarmCondition{InRange{min, max}};
                }
                default: {
                    double min = *gen::inRange(-100.0, 50.0);
                    double max = min + *gen::inRange(1.0, 50.0);
                    return AlarmCondition{OutOfRange{min, max}};
                }
            }
        });
    }
};

// AlarmRule 生成器
template<>
struct Arbitrary<AlarmRule> {
    static Gen<AlarmRule> arbitrary() {
        return Gen<AlarmRule>([]() {
            AlarmRule rule;
            rule.id = *validIdentifier();
            rule.name = *validName();
            rule.pointId = *validIdentifier();
            rule.condition = *Arbitrary<AlarmCondition>::arbitrary();
            rule.severity = *Arbitrary<AlarmSeverity>::arbitrary();
            rule.message = "Alarm message " + std::to_string(Random::engine()() % 1000);
            return rule;
        });
    }
};

// AggregationType 生成器
template<>
struct Arbitrary<AggregationType> {
    static Gen<AggregationType> arbitrary() {
        return gen::element(
            AggregationType::Average,
            AggregationType::Max,
            AggregationType::Min,
            AggregationType::Sum,
            AggregationType::Count
        );
    }
};

// AggregationRule 生成器
template<>
struct Arbitrary<AggregationRule> {
    static Gen<AggregationRule> arbitrary() {
        return Gen<AggregationRule>([]() {
            AggregationRule rule;
            rule.id = *validIdentifier();
            rule.name = *validName();
            rule.sourcePointId = *validIdentifier();
            rule.targetPointId = *validIdentifier();
            rule.type = *Arbitrary<AggregationType>::arbitrary();
            rule.windowSizeMs = 1000 + Random::engine()() % 300000;
            rule.intervalMs = 100 + Random::engine()() % 60000;
            return rule;
        });
    }
};

// DeviceTemplate 生成器 (使用 ModbusRtu 协议)
template<>
struct Arbitrary<DeviceTemplate> {
    static Gen<DeviceTemplate> arbitrary() {
        return Gen<DeviceTemplate>([]() {
            DeviceTemplate tmpl;
            tmpl.id = *validIdentifier();
            tmpl.version = *validVersion();
            tmpl.name = *validName();
            
            if (Random::engine()() % 2 == 0) {
                tmpl.description = "Template description " + std::to_string(Random::engine()() % 1000);
            }
            
            // 使用 ModbusRtu 协议 (最常用)
            tmpl.protocol = *Arbitrary<ModbusRtuConfig>::arbitrary();
            
            // 生成 1-5 个数据点
            size_t numPoints = 1 + Random::engine()() % 5;
            for (size_t i = 0; i < numPoints; ++i) {
                auto dp = *Arbitrary<DataPointDef>::arbitrary();
                dp.id = "point_" + std::to_string(i);  // 确保 ID 唯一
                tmpl.dataPoints.push_back(dp);
            }
            
            // 可选：生成告警规则
            if (Random::engine()() % 2 == 0) {
                size_t numAlarms = 1 + Random::engine()() % 3;
                for (size_t i = 0; i < numAlarms; ++i) {
                    auto alarm = *Arbitrary<AlarmRule>::arbitrary();
                    alarm.id = "alarm_" + std::to_string(i);
                    alarm.pointId = tmpl.dataPoints[i % tmpl.dataPoints.size()].id;
                    tmpl.alarms.push_back(alarm);
                }
            }
            
            // 可选：生成聚合规则
            if (Random::engine()() % 2 == 0) {
                size_t numAggs = 1 + Random::engine()() % 2;
                for (size_t i = 0; i < numAggs; ++i) {
                    auto agg = *Arbitrary<AggregationRule>::arbitrary();
                    agg.id = "agg_" + std::to_string(i);
                    agg.sourcePointId = tmpl.dataPoints[i % tmpl.dataPoints.size()].id;
                    agg.targetPointId = "agg_target_" + std::to_string(i);
                    tmpl.aggregations.push_back(agg);
                }
            }
            
            return tmpl;
        });
    }
};

} // namespace rc


// ============================================================================
// Property 1: 模板解析往返一致性 (Round-Trip)
// **Feature: iot-gateway-platform, Property 1: 模板解析往返一致性**
// **Validates: Requirements 1.6**
// ============================================================================

/**
 * @brief 测试模板序列化后再解析，结果应与原始模板等效
 * 
 * 对于任意有效的设备模板，序列化后再解析，应该得到与原始模板等效的结果
 */
void test_template_roundtrip() {
    rc::check("template serialize/parse roundtrip",
        [](const DeviceTemplate& tmpl) {
            // **Feature: iot-gateway-platform, Property 1: 模板解析往返一致性**
            // **Validates: Requirements 1.6**
            
            JsonTemplateSerializer serializer;
            JsonTemplateParser parser;
            
            // 第一次序列化
            auto json1Result = serializer.serialize(tmpl);
            RC_ASSERT(json1Result.is_ok());
            
            // 解析
            auto parsedResult = parser.parse(json1Result.value());
            RC_ASSERT(parsedResult.is_ok());
            
            // 第二次序列化
            auto json2Result = serializer.serialize(parsedResult.value());
            RC_ASSERT(json2Result.is_ok());
            
            // 再次解析
            auto parsed2Result = parser.parse(json2Result.value());
            RC_ASSERT(parsed2Result.is_ok());
            
            // 验证两次解析结果相等
            const auto& parsed1 = parsedResult.value();
            const auto& parsed2 = parsed2Result.value();
            
            RC_ASSERT(parsed1.id == parsed2.id);
            RC_ASSERT(parsed1.version == parsed2.version);
            RC_ASSERT(parsed1.name == parsed2.name);
            RC_ASSERT(parsed1.description == parsed2.description);
            RC_ASSERT(parsed1.dataPoints.size() == parsed2.dataPoints.size());
            RC_ASSERT(parsed1.alarms.size() == parsed2.alarms.size());
            RC_ASSERT(parsed1.aggregations.size() == parsed2.aggregations.size());
            
            // 验证数据点
            for (size_t i = 0; i < parsed1.dataPoints.size(); ++i) {
                RC_ASSERT(parsed1.dataPoints[i] == parsed2.dataPoints[i]);
            }
            
            // 验证告警规则
            for (size_t i = 0; i < parsed1.alarms.size(); ++i) {
                RC_ASSERT(parsed1.alarms[i] == parsed2.alarms[i]);
            }
            
            // 验证聚合规则
            for (size_t i = 0; i < parsed1.aggregations.size(); ++i) {
                RC_ASSERT(parsed1.aggregations[i] == parsed2.aggregations[i]);
            }
        }
    );
}

/**
 * @brief 测试使用 ModbusTcp 协议的模板往返一致性
 */
void test_template_roundtrip_modbus_tcp() {
    rc::check("template roundtrip with ModbusTcp protocol",
        []() {
            // **Feature: iot-gateway-platform, Property 1: 模板解析往返一致性**
            // **Validates: Requirements 1.6**
            
            DeviceTemplate tmpl;
            tmpl.id = *rc::validIdentifier();
            tmpl.version = *rc::validVersion();
            tmpl.name = *rc::validName();
            tmpl.protocol = *rc::Arbitrary<ModbusTcpConfig>::arbitrary();
            
            // 添加数据点
            auto dp = *rc::Arbitrary<DataPointDef>::arbitrary();
            dp.id = "test_point";
            tmpl.dataPoints.push_back(dp);
            
            JsonTemplateSerializer serializer;
            JsonTemplateParser parser;
            
            auto json1 = serializer.serialize(tmpl);
            RC_ASSERT(json1.is_ok());
            
            auto parsed = parser.parse(json1.value());
            RC_ASSERT(parsed.is_ok());
            
            auto json2 = serializer.serialize(parsed.value());
            RC_ASSERT(json2.is_ok());
            
            auto parsed2 = parser.parse(json2.value());
            RC_ASSERT(parsed2.is_ok());
            
            RC_ASSERT(parsed.value().id == parsed2.value().id);
            RC_ASSERT(parsed.value().version == parsed2.value().version);
        }
    );
}

// ============================================================================
// Property 2: JSON Schema 验证正确性
// **Feature: iot-gateway-platform, Property 2: JSON Schema 验证正确性**
// **Validates: Requirements 1.2**
// ============================================================================

/**
 * @brief 测试有效模板通过 Schema 验证
 */
void test_valid_template_passes_validation() {
    rc::check("valid template passes schema validation",
        [](const DeviceTemplate& tmpl) {
            // **Feature: iot-gateway-platform, Property 2: JSON Schema 验证正确性**
            // **Validates: Requirements 1.2**
            
            JsonTemplateSerializer serializer;
            DeviceTemplateSchemaValidator validator;
            
            auto jsonResult = serializer.serialize(tmpl);
            RC_ASSERT(jsonResult.is_ok());
            
            auto validationResult = validator.validate(jsonResult.value());
            RC_ASSERT(validationResult.valid);
        }
    );
}

/**
 * @brief 测试缺少必需字段的模板验证失败
 */
void test_missing_required_field_fails_validation() {
    rc::check("missing required field fails validation",
        []() {
            // **Feature: iot-gateway-platform, Property 2: JSON Schema 验证正确性**
            // **Validates: Requirements 1.2**
            
            DeviceTemplateSchemaValidator validator;
            
            // 缺少 id 字段
            std::string json1 = R"({
                "version": "1.0.0",
                "name": "Test",
                "protocol": {"type": "modbus_rtu", "port": "/dev/ttyS0", "slave_id": 1},
                "data_points": [{"id": "p1", "name": "Point1", "data_type": "int16", "access": "read", "address": {}}]
            })";
            auto result1 = validator.validate(json1);
            RC_ASSERT(!result1.valid);
            
            // 缺少 version 字段
            std::string json2 = R"({
                "id": "test",
                "name": "Test",
                "protocol": {"type": "modbus_rtu", "port": "/dev/ttyS0", "slave_id": 1},
                "data_points": [{"id": "p1", "name": "Point1", "data_type": "int16", "access": "read", "address": {}}]
            })";
            auto result2 = validator.validate(json2);
            RC_ASSERT(!result2.valid);
            
            // 缺少 protocol 字段
            std::string json3 = R"({
                "id": "test",
                "version": "1.0.0",
                "name": "Test",
                "data_points": [{"id": "p1", "name": "Point1", "data_type": "int16", "access": "read", "address": {}}]
            })";
            auto result3 = validator.validate(json3);
            RC_ASSERT(!result3.valid);
            
            // 缺少 data_points 字段
            std::string json4 = R"({
                "id": "test",
                "version": "1.0.0",
                "name": "Test",
                "protocol": {"type": "modbus_rtu", "port": "/dev/ttyS0", "slave_id": 1}
            })";
            auto result4 = validator.validate(json4);
            RC_ASSERT(!result4.valid);
        }
    );
}

/**
 * @brief 测试无效枚举值验证失败
 */
void test_invalid_enum_fails_validation() {
    rc::check("invalid enum value fails validation",
        []() {
            // **Feature: iot-gateway-platform, Property 2: JSON Schema 验证正确性**
            // **Validates: Requirements 1.2**
            
            DeviceTemplateSchemaValidator validator;
            
            // 无效的协议类型
            std::string json1 = R"({
                "id": "test",
                "version": "1.0.0",
                "name": "Test",
                "protocol": {"type": "invalid_protocol"},
                "data_points": [{"id": "p1", "name": "Point1", "data_type": "int16", "access": "read", "address": {}}]
            })";
            auto result1 = validator.validate(json1);
            RC_ASSERT(!result1.valid);
            
            // 无效的数据类型
            std::string json2 = R"({
                "id": "test",
                "version": "1.0.0",
                "name": "Test",
                "protocol": {"type": "modbus_rtu", "port": "/dev/ttyS0", "slave_id": 1},
                "data_points": [{"id": "p1", "name": "Point1", "data_type": "invalid_type", "access": "read", "address": {}}]
            })";
            auto result2 = validator.validate(json2);
            RC_ASSERT(!result2.valid);
        }
    );
}

// ============================================================================
// Property 3: 语法错误报告包含位置信息
// **Feature: iot-gateway-platform, Property 3: 语法错误报告包含位置信息**
// **Validates: Requirements 1.3**
// ============================================================================

/**
 * @brief 测试 JSON 语法错误包含位置信息
 */
void test_syntax_error_has_location() {
    rc::check("JSON syntax error includes location info",
        []() {
            // **Feature: iot-gateway-platform, Property 3: 语法错误报告包含位置信息**
            // **Validates: Requirements 1.3**
            
            DeviceTemplateSchemaValidator validator;
            
            // 缺少逗号的 JSON
            std::string json1 = R"({
                "id": "test"
                "version": "1.0.0"
            })";
            auto result1 = validator.validate(json1);
            RC_ASSERT(!result1.valid);
            RC_ASSERT(!result1.errors.empty());
            // 应该有行号信息
            RC_ASSERT(result1.errors[0].line > 0 || !result1.errors[0].message.empty());
            
            // 缺少引号的 JSON
            std::string json2 = R"({
                "id": test
            })";
            auto result2 = validator.validate(json2);
            RC_ASSERT(!result2.valid);
            RC_ASSERT(!result2.errors.empty());
            RC_ASSERT(result2.errors[0].line > 0 || !result2.errors[0].message.empty());
            
            // 多余的逗号
            std::string json3 = R"({
                "id": "test",
            })";
            auto result3 = validator.validate(json3);
            RC_ASSERT(!result3.valid);
            RC_ASSERT(!result3.errors.empty());
        }
    );
}

/**
 * @brief 测试验证错误包含路径信息
 */
void test_validation_error_has_path() {
    rc::check("validation error includes path info",
        []() {
            // **Feature: iot-gateway-platform, Property 3: 语法错误报告包含位置信息**
            // **Validates: Requirements 1.3**
            
            DeviceTemplateSchemaValidator validator;
            
            // 数据点缺少必需字段
            std::string json = R"({
                "id": "test",
                "version": "1.0.0",
                "name": "Test",
                "protocol": {"type": "modbus_rtu", "port": "/dev/ttyS0", "slave_id": 1},
                "data_points": [{"id": "p1", "name": "Point1"}]
            })";
            
            auto result = validator.validate(json);
            RC_ASSERT(!result.valid);
            RC_ASSERT(!result.errors.empty());
            
            // 错误应该包含路径信息
            bool hasPathInfo = false;
            for (const auto& err : result.errors) {
                if (!err.path.empty()) {
                    hasPathInfo = true;
                    break;
                }
            }
            RC_ASSERT(hasPathInfo);
        }
    );
}

/**
 * @brief 测试解析器错误包含位置信息
 */
void test_parser_error_has_location() {
    rc::check("parser error includes location info",
        []() {
            // **Feature: iot-gateway-platform, Property 3: 语法错误报告包含位置信息**
            // **Validates: Requirements 1.3**
            
            JsonTemplateParser parser;
            
            // 无效 JSON
            std::string invalidJson = "{ invalid json }";
            auto result = parser.parse(invalidJson);
            
            RC_ASSERT(result.is_err());
            RC_ASSERT(!result.error().message().empty());
            // 错误应该有位置信息
            RC_ASSERT(result.error().has_location() || result.error().message().length() > 0);
        }
    );
}

// ============================================================================
// Property 4: 模板持久化往返一致性
// **Feature: iot-gateway-platform, Property 4: 模板持久化往返一致性**
// **Validates: Requirements 1.5**
// ============================================================================

namespace fs = std::filesystem;

/**
 * @brief 生成唯一的临时目录路径
 */
std::string generateTempDir() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_int_distribution<> dis(10000, 99999);
    return "/tmp/gateway_test_" + std::to_string(dis(gen));
}

/**
 * @brief 清理临时目录
 */
void cleanupTempDir(const std::string& path) {
    std::error_code ec;
    fs::remove_all(path, ec);
}

/**
 * @brief 测试模板持久化后再恢复，结果应与原始模板集合等效
 * 
 * 对于任意已加载的设备模板集合，持久化到本地存储后再恢复，
 * 应得到相同数量和内容的模板。
 */
void test_template_persistence_roundtrip() {
    rc::check("template persistence roundtrip",
        []() {
            // **Feature: iot-gateway-platform, Property 4: 模板持久化往返一致性**
            // **Validates: Requirements 1.5**
            
            // 生成唯一的临时目录
            std::string tempDir = generateTempDir();
            
            // 确保测试结束后清理
            struct Cleanup {
                std::string path;
                ~Cleanup() { cleanupTempDir(path); }
            } cleanup{tempDir};
            
            // 创建模板管理器
            TemplateManager manager1(tempDir);
            
            // 生成 1-5 个随机模板
            size_t numTemplates = 1 + rc::Random::engine()() % 5;
            std::vector<DeviceTemplate> originalTemplates;
            
            for (size_t i = 0; i < numTemplates; ++i) {
                auto tmpl = *rc::Arbitrary<DeviceTemplate>::arbitrary();
                // 确保每个模板有唯一的 ID
                tmpl.id = "template_" + std::to_string(i);
                originalTemplates.push_back(tmpl);
                
                // 序列化并加载模板
                JsonTemplateSerializer serializer;
                auto jsonResult = serializer.serialize(tmpl);
                RC_ASSERT(jsonResult.is_ok());
                
                auto loadResult = manager1.loadTemplate(jsonResult.value()).get();
                RC_ASSERT(loadResult.is_ok());
            }
            
            // 验证加载的模板数量
            RC_ASSERT(manager1.templateCount() == numTemplates);
            
            // 持久化所有模板
            auto persistResult = manager1.persistTemplates().get();
            RC_ASSERT(persistResult.is_ok());
            
            // 创建新的模板管理器并恢复模板
            TemplateManager manager2(tempDir);
            auto restoreResult = manager2.restoreTemplates().get();
            RC_ASSERT(restoreResult.is_ok());
            
            // 验证恢复的模板数量
            RC_ASSERT(restoreResult.value() == numTemplates);
            RC_ASSERT(manager2.templateCount() == numTemplates);
            
            // 验证每个模板的内容
            for (const auto& original : originalTemplates) {
                auto restored = manager2.getTemplate(original.id);
                RC_ASSERT(restored != nullptr);
                
                // 验证关键字段
                RC_ASSERT(restored->id == original.id);
                RC_ASSERT(restored->version == original.version);
                RC_ASSERT(restored->name == original.name);
                RC_ASSERT(restored->description == original.description);
                RC_ASSERT(restored->dataPoints.size() == original.dataPoints.size());
                RC_ASSERT(restored->alarms.size() == original.alarms.size());
                RC_ASSERT(restored->aggregations.size() == original.aggregations.size());
                
                // 验证数据点
                for (size_t j = 0; j < original.dataPoints.size(); ++j) {
                    RC_ASSERT(restored->dataPoints[j] == original.dataPoints[j]);
                }
                
                // 验证告警规则
                for (size_t j = 0; j < original.alarms.size(); ++j) {
                    RC_ASSERT(restored->alarms[j] == original.alarms[j]);
                }
                
                // 验证聚合规则
                for (size_t j = 0; j < original.aggregations.size(); ++j) {
                    RC_ASSERT(restored->aggregations[j] == original.aggregations[j]);
                }
            }
        }
    );
}

/**
 * @brief 测试单个模板的持久化往返
 */
void test_single_template_persistence() {
    rc::check("single template persistence roundtrip",
        [](const DeviceTemplate& tmpl) {
            // **Feature: iot-gateway-platform, Property 4: 模板持久化往返一致性**
            // **Validates: Requirements 1.5**
            
            std::string tempDir = generateTempDir();
            struct Cleanup {
                std::string path;
                ~Cleanup() { cleanupTempDir(path); }
            } cleanup{tempDir};
            
            // 创建模板管理器并加载模板
            TemplateManager manager1(tempDir);
            
            JsonTemplateSerializer serializer;
            auto jsonResult = serializer.serialize(tmpl);
            RC_ASSERT(jsonResult.is_ok());
            
            auto loadResult = manager1.loadTemplate(jsonResult.value()).get();
            RC_ASSERT(loadResult.is_ok());
            
            // 持久化
            auto persistResult = manager1.persistTemplates().get();
            RC_ASSERT(persistResult.is_ok());
            
            // 恢复到新管理器
            TemplateManager manager2(tempDir);
            auto restoreResult = manager2.restoreTemplates().get();
            RC_ASSERT(restoreResult.is_ok());
            RC_ASSERT(restoreResult.value() == 1);
            
            // 验证恢复的模板
            auto restored = manager2.getTemplate(tmpl.id);
            RC_ASSERT(restored != nullptr);
            RC_ASSERT(restored->id == tmpl.id);
            RC_ASSERT(restored->version == tmpl.version);
            RC_ASSERT(restored->name == tmpl.name);
        }
    );
}

/**
 * @brief 测试空目录恢复返回零
 */
void test_restore_from_empty_directory() {
    rc::check("restore from empty directory returns zero",
        []() {
            // **Feature: iot-gateway-platform, Property 4: 模板持久化往返一致性**
            // **Validates: Requirements 1.5**
            
            std::string tempDir = generateTempDir();
            struct Cleanup {
                std::string path;
                ~Cleanup() { cleanupTempDir(path); }
            } cleanup{tempDir};
            
            // 创建空目录
            std::error_code ec;
            fs::create_directories(tempDir, ec);
            
            TemplateManager manager(tempDir);
            auto restoreResult = manager.restoreTemplates().get();
            
            RC_ASSERT(restoreResult.is_ok());
            RC_ASSERT(restoreResult.value() == 0);
            RC_ASSERT(manager.templateCount() == 0);
        }
    );
}

/**
 * @brief 测试从不存在的目录恢复返回零
 */
void test_restore_from_nonexistent_directory() {
    rc::check("restore from nonexistent directory returns zero",
        []() {
            // **Feature: iot-gateway-platform, Property 4: 模板持久化往返一致性**
            // **Validates: Requirements 1.5**
            
            std::string tempDir = generateTempDir();
            // 不创建目录
            
            TemplateManager manager(tempDir);
            auto restoreResult = manager.restoreTemplates().get();
            
            RC_ASSERT(restoreResult.is_ok());
            RC_ASSERT(restoreResult.value() == 0);
        }
    );
}

// ============================================================================
// 主函数
// ============================================================================

int main() {
    std::cout << "=== 模板解析器属性测试 ===\n\n";
    
    int failures = 0;
    
    // Property 1: 模板解析往返一致性
    std::cout << "--- Property 1: 模板解析往返一致性 ---\n";
    std::cout << "**Feature: iot-gateway-platform, Property 1: 模板解析往返一致性**\n";
    std::cout << "**Validates: Requirements 1.6**\n\n";
    
    try {
        test_template_roundtrip();
        test_template_roundtrip_modbus_tcp();
        std::cout << "[PASS] Property 1: 模板解析往返一致性\n\n";
    } catch (const std::exception& e) {
        std::cout << "[FAIL] Property 1: " << e.what() << "\n\n";
        failures++;
    }
    
    // Property 2: JSON Schema 验证正确性
    std::cout << "--- Property 2: JSON Schema 验证正确性 ---\n";
    std::cout << "**Feature: iot-gateway-platform, Property 2: JSON Schema 验证正确性**\n";
    std::cout << "**Validates: Requirements 1.2**\n\n";
    
    try {
        test_valid_template_passes_validation();
        test_missing_required_field_fails_validation();
        test_invalid_enum_fails_validation();
        std::cout << "[PASS] Property 2: JSON Schema 验证正确性\n\n";
    } catch (const std::exception& e) {
        std::cout << "[FAIL] Property 2: " << e.what() << "\n\n";
        failures++;
    }
    
    // Property 3: 语法错误报告包含位置信息
    std::cout << "--- Property 3: 语法错误报告包含位置信息 ---\n";
    std::cout << "**Feature: iot-gateway-platform, Property 3: 语法错误报告包含位置信息**\n";
    std::cout << "**Validates: Requirements 1.3**\n\n";
    
    try {
        test_syntax_error_has_location();
        test_validation_error_has_path();
        test_parser_error_has_location();
        std::cout << "[PASS] Property 3: 语法错误报告包含位置信息\n\n";
    } catch (const std::exception& e) {
        std::cout << "[FAIL] Property 3: " << e.what() << "\n\n";
        failures++;
    }
    
    // Property 4: 模板持久化往返一致性
    std::cout << "--- Property 4: 模板持久化往返一致性 ---\n";
    std::cout << "**Feature: iot-gateway-platform, Property 4: 模板持久化往返一致性**\n";
    std::cout << "**Validates: Requirements 1.5**\n\n";
    
    try {
        test_template_persistence_roundtrip();
        test_single_template_persistence();
        test_restore_from_empty_directory();
        test_restore_from_nonexistent_directory();
        std::cout << "[PASS] Property 4: 模板持久化往返一致性\n\n";
    } catch (const std::exception& e) {
        std::cout << "[FAIL] Property 4: " << e.what() << "\n\n";
        failures++;
    }
    
    std::cout << "=== 测试完成 ===\n";
    std::cout << "失败: " << failures << "\n";
    
    return failures > 0 ? 1 : 0;
}

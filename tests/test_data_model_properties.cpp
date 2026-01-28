/**
 * @file test_data_model_properties.cpp
 * @brief 数据模型属性测试
 * 
 * 使用 RapidCheck 进行属性测试，验证数据模型的正确性
 */

#include <rapidcheck.h>
#include <iostream>
#include <cmath>
#include <limits>

#include "gateway/model/data_types.hpp"
#include "gateway/model/data_codec.hpp"

using namespace gateway;

// ============================================================================
// RapidCheck 生成器
// ============================================================================

namespace rc {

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
            DataType::Float64
        );
    }
};

// ByteOrder 生成器
template<>
struct Arbitrary<ByteOrder> {
    static Gen<ByteOrder> arbitrary() {
        return gen::element(
            ByteOrder::BigEndian,
            ByteOrder::LittleEndian
        );
    }
};

// BitFieldConfig 生成器 (确保有效范围)
template<>
struct Arbitrary<BitFieldConfig> {
    static Gen<BitFieldConfig> arbitrary() {
        return gen::build<BitFieldConfig>(
            gen::set(&BitFieldConfig::startBit, gen::inRange<uint8_t>(0, 15)),
            gen::set(&BitFieldConfig::bitCount, gen::inRange<uint8_t>(1, 8))
        );
    }
};

// TransformConfig 生成器 (避免极端值)
template<>
struct Arbitrary<TransformConfig> {
    static Gen<TransformConfig> arbitrary() {
        return gen::build<TransformConfig>(
            gen::set(&TransformConfig::scale, gen::map(
                gen::inRange(-1000.0, 1000.0),
                [](double v) { return v == 0.0 ? 1.0 : v; }  // 避免 scale 为 0
            )),
            gen::set(&TransformConfig::offset, gen::inRange(-10000.0, 10000.0))
        );
    }
};

} // namespace rc

// ============================================================================
// Property 5: 数据类型解析正确性
// **Feature: iot-gateway-platform, Property 5: 数据类型解析正确性**
// **Validates: Requirements 3.1**
// ============================================================================

/**
 * @brief 测试 int16 编解码往返一致性
 */
void test_int16_roundtrip() {
    rc::check("int16 encode/decode roundtrip",
        [](int16_t value) {
            auto bytes = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result = DataCodec::decode<int16_t>(bytes, ByteOrder::BigEndian);
            RC_ASSERT(result.is_ok());
            RC_ASSERT(result.value() == value);
        }
    );
}

/**
 * @brief 测试 int32 编解码往返一致性
 */
void test_int32_roundtrip() {
    rc::check("int32 encode/decode roundtrip",
        [](int32_t value) {
            auto bytes = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result = DataCodec::decode<int32_t>(bytes, ByteOrder::BigEndian);
            RC_ASSERT(result.is_ok());
            RC_ASSERT(result.value() == value);
        }
    );
}

/**
 * @brief 测试 int64 编解码往返一致性
 */
void test_int64_roundtrip() {
    rc::check("int64 encode/decode roundtrip",
        [](int64_t value) {
            auto bytes = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result = DataCodec::decode<int64_t>(bytes, ByteOrder::BigEndian);
            RC_ASSERT(result.is_ok());
            RC_ASSERT(result.value() == value);
        }
    );
}

/**
 * @brief 测试 uint16 编解码往返一致性
 */
void test_uint16_roundtrip() {
    rc::check("uint16 encode/decode roundtrip",
        [](uint16_t value) {
            auto bytes = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result = DataCodec::decode<uint16_t>(bytes, ByteOrder::BigEndian);
            RC_ASSERT(result.is_ok());
            RC_ASSERT(result.value() == value);
        }
    );
}

/**
 * @brief 测试 uint32 编解码往返一致性
 */
void test_uint32_roundtrip() {
    rc::check("uint32 encode/decode roundtrip",
        [](uint32_t value) {
            auto bytes = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result = DataCodec::decode<uint32_t>(bytes, ByteOrder::BigEndian);
            RC_ASSERT(result.is_ok());
            RC_ASSERT(result.value() == value);
        }
    );
}

/**
 * @brief 测试 float32 编解码往返一致性
 */
void test_float32_roundtrip() {
    rc::check("float32 encode/decode roundtrip",
        [](float value) {
            // 跳过 NaN，因为 NaN != NaN
            RC_PRE(!std::isnan(value));
            
            auto bytes = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result = DataCodec::decode<float>(bytes, ByteOrder::BigEndian);
            RC_ASSERT(result.is_ok());
            
            if (std::isinf(value)) {
                RC_ASSERT(std::isinf(result.value()));
                RC_ASSERT((value > 0) == (result.value() > 0));
            } else {
                RC_ASSERT(result.value() == value);
            }
        }
    );
}

/**
 * @brief 测试 float64 编解码往返一致性
 */
void test_float64_roundtrip() {
    rc::check("float64 encode/decode roundtrip",
        [](double value) {
            // 跳过 NaN，因为 NaN != NaN
            RC_PRE(!std::isnan(value));
            
            auto bytes = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result = DataCodec::decode<double>(bytes, ByteOrder::BigEndian);
            RC_ASSERT(result.is_ok());
            
            if (std::isinf(value)) {
                RC_ASSERT(std::isinf(result.value()));
                RC_ASSERT((value > 0) == (result.value() > 0));
            } else {
                RC_ASSERT(result.value() == value);
            }
        }
    );
}

/**
 * @brief 测试 bool 编解码往返一致性
 */
void test_bool_roundtrip() {
    rc::check("bool encode/decode roundtrip",
        [](bool value) {
            auto bytes = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result = DataCodec::decode<bool>(bytes, ByteOrder::BigEndian);
            RC_ASSERT(result.is_ok());
            RC_ASSERT(result.value() == value);
        }
    );
}

// ============================================================================
// Property 6: 字节序解析正确性
// **Feature: iot-gateway-platform, Property 6: 字节序解析正确性**
// **Validates: Requirements 3.2**
// ============================================================================

/**
 * @brief 测试大端和小端编码后解码结果一致
 */
void test_byte_order_consistency() {
    rc::check("byte order consistency for int32",
        [](int32_t value) {
            // 用大端编码，用大端解码
            auto bytes_be = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result_be = DataCodec::decode<int32_t>(bytes_be, ByteOrder::BigEndian);
            
            // 用小端编码，用小端解码
            auto bytes_le = DataCodec::encode(value, ByteOrder::LittleEndian);
            auto result_le = DataCodec::decode<int32_t>(bytes_le, ByteOrder::LittleEndian);
            
            RC_ASSERT(result_be.is_ok());
            RC_ASSERT(result_le.is_ok());
            RC_ASSERT(result_be.value() == value);
            RC_ASSERT(result_le.value() == value);
            RC_ASSERT(result_be.value() == result_le.value());
        }
    );
}

/**
 * @brief 测试 uint16 字节序一致性
 */
void test_byte_order_uint16() {
    rc::check("byte order consistency for uint16",
        [](uint16_t value) {
            auto bytes_be = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result_be = DataCodec::decode<uint16_t>(bytes_be, ByteOrder::BigEndian);
            
            auto bytes_le = DataCodec::encode(value, ByteOrder::LittleEndian);
            auto result_le = DataCodec::decode<uint16_t>(bytes_le, ByteOrder::LittleEndian);
            
            RC_ASSERT(result_be.is_ok());
            RC_ASSERT(result_le.is_ok());
            RC_ASSERT(result_be.value() == result_le.value());
            RC_ASSERT(result_be.value() == value);
        }
    );
}

/**
 * @brief 测试 float 字节序一致性
 */
void test_byte_order_float() {
    rc::check("byte order consistency for float",
        [](float value) {
            RC_PRE(!std::isnan(value));
            
            auto bytes_be = DataCodec::encode(value, ByteOrder::BigEndian);
            auto result_be = DataCodec::decode<float>(bytes_be, ByteOrder::BigEndian);
            
            auto bytes_le = DataCodec::encode(value, ByteOrder::LittleEndian);
            auto result_le = DataCodec::decode<float>(bytes_le, ByteOrder::LittleEndian);
            
            RC_ASSERT(result_be.is_ok());
            RC_ASSERT(result_le.is_ok());
            
            if (std::isinf(value)) {
                RC_ASSERT(std::isinf(result_be.value()) && std::isinf(result_le.value()));
            } else {
                RC_ASSERT(result_be.value() == result_le.value());
                RC_ASSERT(result_be.value() == value);
            }
        }
    );
}

// ============================================================================
// Property 7: 位域提取正确性
// **Feature: iot-gateway-platform, Property 7: 位域提取正确性**
// **Validates: Requirements 3.3**
// ============================================================================

/**
 * @brief 测试位域提取正确性
 * 提取的值应等于 (value >> startBit) & ((1 << bitCount) - 1)
 */
void test_bit_field_extraction() {
    rc::check("bit field extraction correctness",
        [](uint16_t value) {
            // 生成有效的位域配置
            uint8_t startBit = *rc::gen::inRange<uint8_t>(0, 15);
            uint8_t maxBitCount = 16 - startBit;
            uint8_t bitCount = *rc::gen::inRange<uint8_t>(1, maxBitCount + 1);
            
            uint16_t extracted = DataCodec::extractBits(value, startBit, bitCount);
            
            // 计算期望值
            uint16_t mask = static_cast<uint16_t>((1u << bitCount) - 1);
            uint16_t expected = (value >> startBit) & mask;
            
            RC_ASSERT(extracted == expected);
        }
    );
}

/**
 * @brief 测试 32 位位域提取正确性
 */
void test_bit_field_extraction_32() {
    rc::check("bit field extraction correctness (32-bit)",
        [](uint32_t value) {
            uint8_t startBit = *rc::gen::inRange<uint8_t>(0, 31);
            uint8_t maxBitCount = 32 - startBit;
            uint8_t bitCount = *rc::gen::inRange<uint8_t>(1, std::min<uint8_t>(maxBitCount + 1, 32));
            
            uint32_t extracted = DataCodec::extractBits(value, startBit, bitCount);
            
            uint32_t mask = (bitCount >= 32) ? 0xFFFFFFFF : ((1u << bitCount) - 1);
            uint32_t expected = (value >> startBit) & mask;
            
            RC_ASSERT(extracted == expected);
        }
    );
}

/**
 * @brief 测试位域提取边界情况
 */
void test_bit_field_boundary() {
    rc::check("bit field extraction boundary",
        [](uint16_t value) {
            // 提取全部 16 位
            uint16_t all_bits = DataCodec::extractBits(value, 0, 16);
            RC_ASSERT(all_bits == value);
            
            // 提取单个位
            for (uint8_t i = 0; i < 16; i++) {
                uint16_t single_bit = DataCodec::extractBits(value, i, 1);
                uint16_t expected = (value >> i) & 1;
                RC_ASSERT(single_bit == expected);
            }
        }
    );
}

// ============================================================================
// Property 8: 线性变换正确性
// **Feature: iot-gateway-platform, Property 8: 线性变换正确性**
// **Validates: Requirements 3.4**
// ============================================================================

/**
 * @brief 测试线性变换正确性
 * y = scale * x + offset
 */
void test_linear_transform() {
    rc::check("linear transform correctness",
        []() {
            // 使用有限范围的值避免溢出
            double rawValue = *rc::gen::inRange(-1000.0, 1000.0);
            double scale = *rc::gen::inRange(-100.0, 100.0);
            double offset = *rc::gen::inRange(-1000.0, 1000.0);
            
            // 避免 scale 为 0
            if (std::abs(scale) < 1e-10) {
                scale = 1.0;
            }
            
            double transformed = DataCodec::applyTransform(rawValue, scale, offset);
            double expected = scale * rawValue + offset;
            
            // 使用相对误差比较
            double epsilon = std::max(1e-9, std::abs(expected) * 1e-9);
            RC_ASSERT(std::abs(transformed - expected) < epsilon);
        }
    );
}

/**
 * @brief 测试线性变换往返一致性
 */
void test_linear_transform_roundtrip() {
    rc::check("linear transform roundtrip",
        []() {
            double rawValue = *rc::gen::inRange(-1000.0, 1000.0);
            double scale = *rc::gen::inRange(-100.0, 100.0);
            double offset = *rc::gen::inRange(-1000.0, 1000.0);
            
            // 避免 scale 为 0
            if (std::abs(scale) < 1e-10) {
                scale = 1.0;
            }
            
            double transformed = DataCodec::applyTransform(rawValue, scale, offset);
            auto reversed = DataCodec::reverseTransform(transformed, scale, offset);
            
            RC_ASSERT(reversed.is_ok());
            
            double epsilon = std::max(1e-9, std::abs(rawValue) * 1e-9);
            RC_ASSERT(std::abs(reversed.value() - rawValue) < epsilon);
        }
    );
}

/**
 * @brief 测试使用 TransformConfig 的线性变换
 */
void test_linear_transform_with_config() {
    rc::check("linear transform with TransformConfig",
        [](const TransformConfig& config) {
            double rawValue = *rc::gen::inRange(-1000.0, 1000.0);
            
            double transformed = DataCodec::applyTransform(rawValue, config);
            double expected = config.scale * rawValue + config.offset;
            
            double epsilon = std::max(1e-9, std::abs(expected) * 1e-9);
            RC_ASSERT(std::abs(transformed - expected) < epsilon);
        }
    );
}

// ============================================================================
// 主函数
// ============================================================================

int main() {
    std::cout << "=== 数据模型属性测试 ===\n\n";
    
    int failures = 0;
    
    // Property 5: 数据类型解析正确性
    std::cout << "--- Property 5: 数据类型解析正确性 ---\n";
    std::cout << "**Feature: iot-gateway-platform, Property 5: 数据类型解析正确性**\n";
    std::cout << "**Validates: Requirements 3.1**\n\n";
    
    try {
        test_bool_roundtrip();
        test_int16_roundtrip();
        test_int32_roundtrip();
        test_int64_roundtrip();
        test_uint16_roundtrip();
        test_uint32_roundtrip();
        test_float32_roundtrip();
        test_float64_roundtrip();
        std::cout << "[PASS] Property 5: 数据类型解析正确性\n\n";
    } catch (const std::exception& e) {
        std::cout << "[FAIL] Property 5: " << e.what() << "\n\n";
        failures++;
    }
    
    // Property 6: 字节序解析正确性
    std::cout << "--- Property 6: 字节序解析正确性 ---\n";
    std::cout << "**Feature: iot-gateway-platform, Property 6: 字节序解析正确性**\n";
    std::cout << "**Validates: Requirements 3.2**\n\n";
    
    try {
        test_byte_order_consistency();
        test_byte_order_uint16();
        test_byte_order_float();
        std::cout << "[PASS] Property 6: 字节序解析正确性\n\n";
    } catch (const std::exception& e) {
        std::cout << "[FAIL] Property 6: " << e.what() << "\n\n";
        failures++;
    }
    
    // Property 7: 位域提取正确性
    std::cout << "--- Property 7: 位域提取正确性 ---\n";
    std::cout << "**Feature: iot-gateway-platform, Property 7: 位域提取正确性**\n";
    std::cout << "**Validates: Requirements 3.3**\n\n";
    
    try {
        test_bit_field_extraction();
        test_bit_field_extraction_32();
        test_bit_field_boundary();
        std::cout << "[PASS] Property 7: 位域提取正确性\n\n";
    } catch (const std::exception& e) {
        std::cout << "[FAIL] Property 7: " << e.what() << "\n\n";
        failures++;
    }
    
    // Property 8: 线性变换正确性
    std::cout << "--- Property 8: 线性变换正确性 ---\n";
    std::cout << "**Feature: iot-gateway-platform, Property 8: 线性变换正确性**\n";
    std::cout << "**Validates: Requirements 3.4**\n\n";
    
    try {
        test_linear_transform();
        test_linear_transform_roundtrip();
        test_linear_transform_with_config();
        std::cout << "[PASS] Property 8: 线性变换正确性\n\n";
    } catch (const std::exception& e) {
        std::cout << "[FAIL] Property 8: " << e.what() << "\n\n";
        failures++;
    }
    
    std::cout << "=== 测试完成 ===\n";
    std::cout << "失败: " << failures << "\n";
    
    return failures > 0 ? 1 : 0;
}

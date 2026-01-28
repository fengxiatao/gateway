#pragma once

#include <cstdint>
#include <string>
#include <variant>
#include <chrono>
#include <optional>
#include <ostream>
#include <cstring>
#include <cmath>
#include <algorithm>

namespace gateway {

/**
 * @brief 数据类型枚举
 * 支持的数据点数据类型
 */
enum class DataType {
    Bool,
    Int8,
    Int16,
    Int32,
    Int64,
    UInt8,
    UInt16,
    UInt32,
    UInt64,
    Float32,
    Float64,
    String
};

/**
 * @brief 将 DataType 转换为字符串
 */
inline const char* data_type_to_string(DataType type) {
    switch (type) {
        case DataType::Bool:    return "bool";
        case DataType::Int8:    return "int8";
        case DataType::Int16:   return "int16";
        case DataType::Int32:   return "int32";
        case DataType::Int64:   return "int64";
        case DataType::UInt8:   return "uint8";
        case DataType::UInt16:  return "uint16";
        case DataType::UInt32:  return "uint32";
        case DataType::UInt64:  return "uint64";
        case DataType::Float32: return "float32";
        case DataType::Float64: return "float64";
        case DataType::String:  return "string";
        default:                return "unknown";
    }
}

/**
 * @brief 从字符串解析 DataType
 */
inline std::optional<DataType> data_type_from_string(const std::string& str) {
    if (str == "bool")    return DataType::Bool;
    if (str == "int8")    return DataType::Int8;
    if (str == "int16")   return DataType::Int16;
    if (str == "int32")   return DataType::Int32;
    if (str == "int64")   return DataType::Int64;
    if (str == "uint8")   return DataType::UInt8;
    if (str == "uint16")  return DataType::UInt16;
    if (str == "uint32")  return DataType::UInt32;
    if (str == "uint64")  return DataType::UInt64;
    if (str == "float32") return DataType::Float32;
    if (str == "float64") return DataType::Float64;
    if (str == "string")  return DataType::String;
    return std::nullopt;
}

/**
 * @brief 字节序枚举
 */
enum class ByteOrder {
    BigEndian,       // 大端序 (ABCD)
    LittleEndian,    // 小端序 (DCBA)
    BigEndianSwap,   // 大端交换 (CDAB)
    LittleEndianSwap // 小端交换 (BADC)
};

inline const char* byte_order_to_string(ByteOrder order) {
    switch (order) {
        case ByteOrder::BigEndian:       return "big_endian";
        case ByteOrder::LittleEndian:    return "little_endian";
        case ByteOrder::BigEndianSwap:   return "big_endian_swap";
        case ByteOrder::LittleEndianSwap: return "little_endian_swap";
        default:                          return "unknown";
    }
}

inline std::optional<ByteOrder> byte_order_from_string(const std::string& str) {
    if (str == "big_endian")        return ByteOrder::BigEndian;
    if (str == "little_endian")     return ByteOrder::LittleEndian;
    if (str == "big_endian_swap")   return ByteOrder::BigEndianSwap;
    if (str == "little_endian_swap") return ByteOrder::LittleEndianSwap;
    return std::nullopt;
}

/**
 * @brief 访问模式枚举
 */
enum class AccessMode {
    Read,      // 只读
    Write,     // 只写
    ReadWrite  // 读写
};

inline const char* access_mode_to_string(AccessMode mode) {
    switch (mode) {
        case AccessMode::Read:      return "read";
        case AccessMode::Write:     return "write";
        case AccessMode::ReadWrite: return "read_write";
        default:                    return "unknown";
    }
}

inline std::optional<AccessMode> access_mode_from_string(const std::string& str) {
    if (str == "read")       return AccessMode::Read;
    if (str == "write")      return AccessMode::Write;
    if (str == "read_write") return AccessMode::ReadWrite;
    return std::nullopt;
}

/**
 * @brief 数据质量枚举
 */
enum class Quality {
    Good,      // 数据有效
    Bad,       // 数据无效
    Uncertain  // 数据不确定
};

inline const char* quality_to_string(Quality q) {
    switch (q) {
        case Quality::Good:      return "good";
        case Quality::Bad:       return "bad";
        case Quality::Uncertain: return "uncertain";
        default:                 return "unknown";
    }
}

/**
 * @brief 值类型 - 使用 std::variant 实现多态值
 */
using Value = std::variant<bool, int64_t, double, std::string>;

/**
 * @brief 位域配置
 * 用于从寄存器中提取特定位
 */
struct BitFieldConfig {
    uint8_t startBit;  // 起始位 (0-15 for 16-bit register)
    uint8_t bitCount;  // 位数量

    bool operator==(const BitFieldConfig& other) const {
        return startBit == other.startBit && bitCount == other.bitCount;
    }
};

/**
 * @brief 数值转换配置
 * 线性变换: y = scale * x + offset
 */
struct TransformConfig {
    double scale;   // 缩放系数
    double offset;  // 偏移量

    bool operator==(const TransformConfig& other) const {
        constexpr double epsilon = 1e-9;
        return std::abs(scale - other.scale) < epsilon &&
               std::abs(offset - other.offset) < epsilon;
    }
};

// 流输出操作符
inline std::ostream& operator<<(std::ostream& os, DataType type) {
    return os << data_type_to_string(type);
}

inline std::ostream& operator<<(std::ostream& os, ByteOrder order) {
    return os << byte_order_to_string(order);
}

inline std::ostream& operator<<(std::ostream& os, AccessMode mode) {
    return os << access_mode_to_string(mode);
}

inline std::ostream& operator<<(std::ostream& os, Quality q) {
    return os << quality_to_string(q);
}

} // namespace gateway

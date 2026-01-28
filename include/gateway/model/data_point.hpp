#pragma once

#include "data_types.hpp"
#include <nlohmann/json.hpp>
#include <string>
#include <optional>
#include <chrono>
#include <variant>

namespace gateway {

/**
 * @brief 地址配置 - 协议特定的地址信息
 * 使用 JSON 对象存储，因为不同协议的地址格式不同
 */
using AddressConfig = nlohmann::json;

/**
 * @brief 数据点定义
 * 描述设备上的一个可读写数据项
 */
struct DataPointDef {
    std::string id;                          // 数据点唯一标识
    std::string name;                        // 数据点名称
    DataType dataType;                       // 数据类型
    AccessMode access;                       // 访问模式
    AddressConfig address;                   // 协议特定地址配置
    ByteOrder byteOrder = ByteOrder::BigEndian; // 字节序
    std::optional<BitFieldConfig> bitField;  // 位域配置
    std::optional<TransformConfig> transform; // 数值转换配置
    uint32_t pollIntervalMs = 1000;          // 采集周期（毫秒）
    std::optional<std::string> unit;         // 单位
    std::optional<std::string> description;  // 描述

    bool operator==(const DataPointDef& other) const {
        return id == other.id &&
               name == other.name &&
               dataType == other.dataType &&
               access == other.access &&
               address == other.address &&
               byteOrder == other.byteOrder &&
               bitField == other.bitField &&
               transform == other.transform &&
               pollIntervalMs == other.pollIntervalMs &&
               unit == other.unit &&
               description == other.description;
    }
};

/**
 * @brief 数据点值
 * 表示数据点的当前值及其元数据
 */
struct DataPointValue {
    std::string pointId;                     // 数据点 ID
    Value value;                             // 值
    std::chrono::system_clock::time_point timestamp; // 时间戳
    Quality quality = Quality::Good;         // 质量标志

    bool operator==(const DataPointValue& other) const {
        return pointId == other.pointId &&
               value == other.value &&
               timestamp == other.timestamp &&
               quality == other.quality;
    }
};

} // namespace gateway

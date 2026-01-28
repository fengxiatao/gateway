#pragma once

#include "data_types.hpp"
#include "../core/result.hpp"
#include "../core/gateway_error.hpp"
#include <vector>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace gateway {

/**
 * @brief 数据编解码器
 * 提供数据类型的编码和解码功能
 */
class DataCodec {
public:
    /**
     * @brief 编码值为字节数组
     */
    template<typename T>
    static std::vector<uint8_t> encode(T value, ByteOrder order = ByteOrder::BigEndian) {
        std::vector<uint8_t> bytes(sizeof(T));
        std::memcpy(bytes.data(), &value, sizeof(T));
        
        // 本机是小端序，需要根据目标字节序调整
        if (order == ByteOrder::BigEndian) {
            std::reverse(bytes.begin(), bytes.end());
        } else if (order == ByteOrder::BigEndianSwap && sizeof(T) == 4) {
            // CDAB: 交换每两个字节的位置
            std::swap(bytes[0], bytes[2]);
            std::swap(bytes[1], bytes[3]);
        } else if (order == ByteOrder::LittleEndianSwap && sizeof(T) == 4) {
            // BADC: 先反转再交换
            std::swap(bytes[0], bytes[1]);
            std::swap(bytes[2], bytes[3]);
        }
        // LittleEndian 不需要处理，因为本机就是小端序
        
        return bytes;
    }

    /**
     * @brief 从字节数组解码值
     */
    template<typename T>
    static Result<T, GatewayError> decode(const std::vector<uint8_t>& bytes, 
                                          ByteOrder order = ByteOrder::BigEndian) {
        if (bytes.size() < sizeof(T)) {
            return Result<T, GatewayError>::err(
                GatewayError::dataParseError("Insufficient bytes for decoding"));
        }

        std::vector<uint8_t> adjusted = bytes;
        adjusted.resize(sizeof(T));
        
        // 根据源字节序调整为本机字节序（小端）
        if (order == ByteOrder::BigEndian) {
            std::reverse(adjusted.begin(), adjusted.end());
        } else if (order == ByteOrder::BigEndianSwap && sizeof(T) == 4) {
            // CDAB -> ABCD (本机小端 DCBA)
            std::swap(adjusted[0], adjusted[2]);
            std::swap(adjusted[1], adjusted[3]);
        } else if (order == ByteOrder::LittleEndianSwap && sizeof(T) == 4) {
            // BADC -> DCBA
            std::swap(adjusted[0], adjusted[1]);
            std::swap(adjusted[2], adjusted[3]);
        }
        // LittleEndian 不需要处理
        
        T result;
        std::memcpy(&result, adjusted.data(), sizeof(T));
        return Result<T, GatewayError>::ok(result);
    }

    /**
     * @brief 提取位域
     * @param value 原始寄存器值
     * @param startBit 起始位 (0-based)
     * @param bitCount 位数量
     * @return 提取的值
     */
    static uint32_t extractBits(uint32_t value, uint8_t startBit, uint8_t bitCount) {
        if (bitCount == 0 || startBit + bitCount > 32) {
            return 0;
        }
        uint32_t mask = ((1u << bitCount) - 1);
        return (value >> startBit) & mask;
    }

    /**
     * @brief 提取位域（16位版本）
     */
    static uint16_t extractBits(uint16_t value, uint8_t startBit, uint8_t bitCount) {
        if (bitCount == 0 || startBit + bitCount > 16) {
            return 0;
        }
        uint16_t mask = static_cast<uint16_t>((1u << bitCount) - 1);
        return (value >> startBit) & mask;
    }

    /**
     * @brief 应用线性变换
     * y = scale * x + offset
     */
    static double applyTransform(double rawValue, double scale, double offset) {
        return scale * rawValue + offset;
    }

    /**
     * @brief 应用线性变换（使用 TransformConfig）
     */
    static double applyTransform(double rawValue, const TransformConfig& config) {
        return applyTransform(rawValue, config.scale, config.offset);
    }

    /**
     * @brief 逆向线性变换
     * x = (y - offset) / scale
     */
    static Result<double, GatewayError> reverseTransform(double transformedValue, 
                                                          double scale, double offset) {
        if (std::abs(scale) < 1e-15) {
            return Result<double, GatewayError>::err(
                GatewayError::dataParseError("Scale cannot be zero for reverse transform"));
        }
        return Result<double, GatewayError>::ok((transformedValue - offset) / scale);
    }
};

// 特化 bool 类型的编码
template<>
inline std::vector<uint8_t> DataCodec::encode<bool>(bool value, ByteOrder /*order*/) {
    return {static_cast<uint8_t>(value ? 1 : 0)};
}

// 特化 bool 类型的解码
template<>
inline Result<bool, GatewayError> DataCodec::decode<bool>(const std::vector<uint8_t>& bytes, 
                                                           ByteOrder /*order*/) {
    if (bytes.empty()) {
        return Result<bool, GatewayError>::err(
            GatewayError::dataParseError("Empty bytes for bool decoding"));
    }
    return Result<bool, GatewayError>::ok(bytes[0] != 0);
}

} // namespace gateway

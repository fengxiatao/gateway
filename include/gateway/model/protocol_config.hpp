#pragma once

#include <string>
#include <optional>
#include <variant>
#include <vector>
#include <cstdint>

namespace gateway {

/**
 * @brief 串口校验位枚举
 */
enum class Parity {
    None,
    Odd,
    Even
};

inline const char* parity_to_string(Parity p) {
    switch (p) {
        case Parity::None: return "none";
        case Parity::Odd:  return "odd";
        case Parity::Even: return "even";
        default:           return "unknown";
    }
}

inline std::optional<Parity> parity_from_string(const std::string& str) {
    if (str == "none") return Parity::None;
    if (str == "odd")  return Parity::Odd;
    if (str == "even") return Parity::Even;
    return std::nullopt;
}

/**
 * @brief OPC-UA 安全策略枚举
 */
enum class SecurityPolicy {
    None,
    Basic128Rsa15,
    Basic256,
    Basic256Sha256
};

inline const char* security_policy_to_string(SecurityPolicy p) {
    switch (p) {
        case SecurityPolicy::None:           return "none";
        case SecurityPolicy::Basic128Rsa15:  return "basic128rsa15";
        case SecurityPolicy::Basic256:       return "basic256";
        case SecurityPolicy::Basic256Sha256: return "basic256sha256";
        default:                             return "unknown";
    }
}

/**
 * @brief Modbus RTU 配置
 */
struct ModbusRtuConfig {
    std::string port;           // 串口路径，如 /dev/ttyS7
    uint32_t baudRate = 9600;   // 波特率
    uint8_t dataBits = 8;       // 数据位
    uint8_t stopBits = 1;       // 停止位
    Parity parity = Parity::None; // 校验位
    uint8_t slaveId = 1;        // 从站地址

    bool operator==(const ModbusRtuConfig& other) const {
        return port == other.port &&
               baudRate == other.baudRate &&
               dataBits == other.dataBits &&
               stopBits == other.stopBits &&
               parity == other.parity &&
               slaveId == other.slaveId;
    }
};

/**
 * @brief Modbus TCP 配置
 */
struct ModbusTcpConfig {
    std::string host;           // 主机地址
    uint16_t port = 502;        // 端口号
    uint8_t unitId = 1;         // 单元标识

    bool operator==(const ModbusTcpConfig& other) const {
        return host == other.host &&
               port == other.port &&
               unitId == other.unitId;
    }
};

/**
 * @brief MQTT 主题配置
 */
struct MqttTopic {
    std::string topic;          // 主题名称
    int qos = 0;                // QoS 级别 (0, 1, 2)
    bool subscribe = true;      // 是否订阅

    bool operator==(const MqttTopic& other) const {
        return topic == other.topic &&
               qos == other.qos &&
               subscribe == other.subscribe;
    }
};

/**
 * @brief MQTT 配置
 */
struct MqttConfig {
    std::string broker;                     // Broker 地址
    uint16_t port = 1883;                   // 端口号
    std::string clientId;                   // 客户端 ID
    std::optional<std::string> username;    // 用户名
    std::optional<std::string> password;    // 密码
    std::vector<MqttTopic> topics;          // 主题列表
    bool useTls = false;                    // 是否使用 TLS

    bool operator==(const MqttConfig& other) const {
        return broker == other.broker &&
               port == other.port &&
               clientId == other.clientId &&
               username == other.username &&
               password == other.password &&
               topics == other.topics &&
               useTls == other.useTls;
    }
};

/**
 * @brief OPC-UA 配置
 */
struct OpcUaConfig {
    std::string endpoint;                   // 端点 URL
    SecurityPolicy securityPolicy = SecurityPolicy::None;
    std::optional<std::string> username;    // 用户名
    std::optional<std::string> password;    // 密码

    bool operator==(const OpcUaConfig& other) const {
        return endpoint == other.endpoint &&
               securityPolicy == other.securityPolicy &&
               username == other.username &&
               password == other.password;
    }
};

/**
 * @brief BACnet/IP 配置
 */
struct BacnetIpConfig {
    uint32_t deviceId;          // 设备 ID
    std::string network;        // 网络接口

    bool operator==(const BacnetIpConfig& other) const {
        return deviceId == other.deviceId &&
               network == other.network;
    }
};

/**
 * @brief DL/T645 电表协议配置
 */
struct Dlt645Config {
    std::string port;           // 串口路径
    uint32_t baudRate = 2400;   // 波特率
    std::string meterAddress;   // 电表地址 (12位BCD码)

    bool operator==(const Dlt645Config& other) const {
        return port == other.port &&
               baudRate == other.baudRate &&
               meterAddress == other.meterAddress;
    }
};

/**
 * @brief 小米 IoT 云平台配置
 */
struct XiaomiCloudConfig {
    std::string appId;          // 应用 ID
    std::string appSecret;      // 应用密钥
    std::string region;         // 区域 (cn, us, eu, etc.)

    bool operator==(const XiaomiCloudConfig& other) const {
        return appId == other.appId &&
               appSecret == other.appSecret &&
               region == other.region;
    }
};

/**
 * @brief 涂鸦 Tuya 云平台配置
 */
struct TuyaCloudConfig {
    std::string accessId;       // Access ID
    std::string accessSecret;   // Access Secret
    std::string region;         // 区域 (cn, us, eu, etc.)

    bool operator==(const TuyaCloudConfig& other) const {
        return accessId == other.accessId &&
               accessSecret == other.accessSecret &&
               region == other.region;
    }
};

/**
 * @brief 协议配置变体类型
 * 使用 std::variant 实现多态协议配置
 */
using ProtocolConfig = std::variant<
    ModbusRtuConfig,
    ModbusTcpConfig,
    MqttConfig,
    OpcUaConfig,
    BacnetIpConfig,
    Dlt645Config,
    XiaomiCloudConfig,
    TuyaCloudConfig
>;

/**
 * @brief 协议类型枚举
 */
enum class ProtocolType {
    ModbusRtu,
    ModbusTcp,
    Mqtt,
    OpcUa,
    BacnetIp,
    Dlt645,
    XiaomiCloud,
    TuyaCloud
};

inline const char* protocol_type_to_string(ProtocolType type) {
    switch (type) {
        case ProtocolType::ModbusRtu:   return "modbus_rtu";
        case ProtocolType::ModbusTcp:   return "modbus_tcp";
        case ProtocolType::Mqtt:        return "mqtt";
        case ProtocolType::OpcUa:       return "opc_ua";
        case ProtocolType::BacnetIp:    return "bacnet_ip";
        case ProtocolType::Dlt645:      return "dlt645";
        case ProtocolType::XiaomiCloud: return "xiaomi_cloud";
        case ProtocolType::TuyaCloud:   return "tuya_cloud";
        default:                        return "unknown";
    }
}

inline std::optional<ProtocolType> protocol_type_from_string(const std::string& str) {
    if (str == "modbus_rtu")   return ProtocolType::ModbusRtu;
    if (str == "modbus_tcp")   return ProtocolType::ModbusTcp;
    if (str == "mqtt")         return ProtocolType::Mqtt;
    if (str == "opc_ua")       return ProtocolType::OpcUa;
    if (str == "bacnet_ip")    return ProtocolType::BacnetIp;
    if (str == "dlt645")       return ProtocolType::Dlt645;
    if (str == "xiaomi_cloud") return ProtocolType::XiaomiCloud;
    if (str == "tuya_cloud")   return ProtocolType::TuyaCloud;
    return std::nullopt;
}

/**
 * @brief 获取 ProtocolConfig 的协议类型
 */
inline ProtocolType getProtocolType(const ProtocolConfig& config) {
    return std::visit([](auto&& arg) -> ProtocolType {
        using T = std::decay_t<decltype(arg)>;
        if constexpr (std::is_same_v<T, ModbusRtuConfig>)   return ProtocolType::ModbusRtu;
        if constexpr (std::is_same_v<T, ModbusTcpConfig>)   return ProtocolType::ModbusTcp;
        if constexpr (std::is_same_v<T, MqttConfig>)        return ProtocolType::Mqtt;
        if constexpr (std::is_same_v<T, OpcUaConfig>)       return ProtocolType::OpcUa;
        if constexpr (std::is_same_v<T, BacnetIpConfig>)    return ProtocolType::BacnetIp;
        if constexpr (std::is_same_v<T, Dlt645Config>)      return ProtocolType::Dlt645;
        if constexpr (std::is_same_v<T, XiaomiCloudConfig>) return ProtocolType::XiaomiCloud;
        if constexpr (std::is_same_v<T, TuyaCloudConfig>)   return ProtocolType::TuyaCloud;
        return ProtocolType::ModbusRtu; // fallback
    }, config);
}

} // namespace gateway

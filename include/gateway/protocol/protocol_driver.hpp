#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/model/protocol_config.hpp"
#include "gateway/model/data_point.hpp"
#include <memory>
#include <vector>
#include <functional>
#include <future>
#include <unordered_map>

namespace gateway {

/**
 * @brief 连接配置 - 用于协议驱动连接
 */
struct ConnectionConfig {
    ProtocolConfig protocol;
    uint32_t timeoutMs = 3000;      // 超时时间（毫秒）
    uint32_t retryCount = 3;        // 重试次数
    uint32_t retryDelayMs = 1000;   // 重试间隔（毫秒）
};

/**
 * @brief 协议驱动接口
 * 统一的协议驱动接口，各协议实现此接口
 */
class IProtocolDriver {
public:
    virtual ~IProtocolDriver() = default;

    /// 协议类型标识
    virtual ProtocolType protocolType() const = 0;

    /// 连接设备
    virtual Result<void, GatewayError> connect(const ConnectionConfig& config) = 0;

    /// 断开连接
    virtual Result<void, GatewayError> disconnect() = 0;

    /// 读取数据点
    virtual Result<std::vector<DataPointValue>, GatewayError> readPoints(
        const std::vector<DataPointDef>& points) = 0;

    /// 写入数据点
    virtual Result<void, GatewayError> writePoint(
        const DataPointDef& point, const Value& value) = 0;

    /// 检查连接状态
    virtual bool isConnected() const = 0;

    /// 获取最后一次错误信息
    virtual std::string lastError() const = 0;
};

/**
 * @brief 协议驱动创建函数类型
 */
using ProtocolDriverCreator = std::function<std::unique_ptr<IProtocolDriver>()>;

/**
 * @brief 协议驱动工厂
 * 负责创建和管理协议驱动实例
 */
class ProtocolDriverFactory {
public:
    static ProtocolDriverFactory& instance();

    /// 注册协议驱动
    void registerDriver(ProtocolType type, ProtocolDriverCreator creator);

    /// 创建协议驱动
    std::unique_ptr<IProtocolDriver> createDriver(ProtocolType type);

    /// 检查协议是否已注册
    bool hasDriver(ProtocolType type) const;

    /// 获取已注册的协议类型列表
    std::vector<ProtocolType> registeredTypes() const;

private:
    ProtocolDriverFactory() = default;
    std::unordered_map<ProtocolType, ProtocolDriverCreator> creators_;
};

} // namespace gateway

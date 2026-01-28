#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/protocol/modbus_rtu_driver.hpp"

#include <string>
#include <memory>
#include <vector>
#include <functional>
#include <chrono>
#include <nlohmann/json.hpp>

namespace gateway {

/**
 * @brief 设备类型枚举
 */
enum class DeviceType {
    Unknown,
    RelayController,      // 继电器控制器 (门禁)
    AirConditioner,       // 空调控制器
    CurtainController,    // 窗帘控制器
    LightController,      // 灯控开关
    SmartLock,            // 智能门锁
    FaceAccess,           // 人脸门禁
    Camera,               // 摄像头
    Sensor                // 传感器
};

inline const char* deviceTypeToString(DeviceType type) {
    switch (type) {
        case DeviceType::RelayController:   return "relay_controller";
        case DeviceType::AirConditioner:    return "air_conditioner";
        case DeviceType::CurtainController: return "curtain_controller";
        case DeviceType::LightController:   return "light_controller";
        case DeviceType::SmartLock:         return "smart_lock";
        case DeviceType::FaceAccess:        return "face_access";
        case DeviceType::Camera:            return "camera";
        case DeviceType::Sensor:            return "sensor";
        default:                            return "unknown";
    }
}

/**
 * @brief 设备驱动状态
 */
struct DeviceDriverStatus {
    bool isOnline = false;
    std::chrono::system_clock::time_point lastCommunication;
    uint32_t errorCount = 0;
    std::string lastError;
};

/**
 * @brief 设备驱动基类
 * 所有具体设备驱动继承此类
 */
class IDeviceDriver {
public:
    virtual ~IDeviceDriver() = default;
    
    /**
     * @brief 获取设备类型
     */
    virtual DeviceType deviceType() const = 0;
    
    /**
     * @brief 获取设备 ID
     */
    virtual const std::string& deviceId() const = 0;
    
    /**
     * @brief 初始化设备
     * @param config 设备配置 (JSON 格式)
     */
    virtual Result<void, GatewayError> initialize(const nlohmann::json& config) = 0;
    
    /**
     * @brief 启动设备通信
     */
    virtual Result<void, GatewayError> start() = 0;
    
    /**
     * @brief 停止设备通信
     */
    virtual void stop() = 0;
    
    /**
     * @brief 检查设备是否运行中
     */
    virtual bool isRunning() const = 0;
    
    /**
     * @brief 获取设备状态
     */
    virtual DeviceDriverStatus status() const = 0;
    
    /**
     * @brief 执行设备轮询 (读取状态)
     */
    virtual Result<void, GatewayError> poll() = 0;
    
    /**
     * @brief 获取设备状态 (JSON 格式)
     */
    virtual nlohmann::json getState() const = 0;
};

/**
 * @brief RS485 设备驱动基类
 * 用于通过 Modbus RTU 协议控制的设备
 */
class Rs485DeviceDriver : public IDeviceDriver {
public:
    Rs485DeviceDriver(const std::string& deviceId, std::shared_ptr<ModbusRtuDriver> modbusDriver);
    ~Rs485DeviceDriver() override = default;
    
    const std::string& deviceId() const override { return deviceId_; }
    
    /**
     * @brief 设置 Modbus 从站地址
     */
    void setSlaveId(uint8_t slaveId) { slaveId_ = slaveId; }
    uint8_t slaveId() const { return slaveId_; }
    
    /**
     * @brief 获取 Modbus 驱动
     */
    std::shared_ptr<ModbusRtuDriver> modbusDriver() const { return modbusDriver_; }
    
    DeviceDriverStatus status() const override;

protected:
    std::string deviceId_;
    std::shared_ptr<ModbusRtuDriver> modbusDriver_;
    uint8_t slaveId_ = 1;
    DeviceDriverStatus status_;
    mutable std::mutex statusMutex_;
    
    // 更新通信状态
    void updateCommunicationSuccess();
    void updateCommunicationError(const std::string& error);
};

} // namespace gateway

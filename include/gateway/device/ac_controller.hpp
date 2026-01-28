#pragma once

#include "gateway/device/device_driver.hpp"
#include <atomic>

namespace gateway {

/**
 * @brief 空调运行模式
 */
enum class AcMode {
    Off = 0,        // 关闭
    Cool = 1,       // 制冷
    Heat = 2,       // 制热
    Fan = 3,        // 送风
    Dry = 4,        // 除湿
    Auto = 5        // 自动
};

inline const char* acModeToString(AcMode mode) {
    switch (mode) {
        case AcMode::Off:   return "off";
        case AcMode::Cool:  return "cool";
        case AcMode::Heat:  return "heat";
        case AcMode::Fan:   return "fan";
        case AcMode::Dry:   return "dry";
        case AcMode::Auto:  return "auto";
        default:            return "unknown";
    }
}

inline AcMode acModeFromString(const std::string& str) {
    if (str == "off")   return AcMode::Off;
    if (str == "cool")  return AcMode::Cool;
    if (str == "heat")  return AcMode::Heat;
    if (str == "fan")   return AcMode::Fan;
    if (str == "dry")   return AcMode::Dry;
    if (str == "auto")  return AcMode::Auto;
    return AcMode::Off;
}

/**
 * @brief 风速等级
 */
enum class FanSpeed {
    Auto = 0,       // 自动
    Low = 1,        // 低速
    Medium = 2,     // 中速
    High = 3        // 高速
};

inline const char* fanSpeedToString(FanSpeed speed) {
    switch (speed) {
        case FanSpeed::Auto:   return "auto";
        case FanSpeed::Low:    return "low";
        case FanSpeed::Medium: return "medium";
        case FanSpeed::High:   return "high";
        default:               return "unknown";
    }
}

/**
 * @brief 空调状态
 */
struct AcState {
    bool powerOn = false;                // 电源开关
    AcMode mode = AcMode::Off;           // 运行模式
    double targetTemp = 26.0;            // 设定温度 (°C)
    double currentTemp = 0.0;            // 当前室温 (°C)
    FanSpeed fanSpeed = FanSpeed::Auto;  // 风速
    bool swing = false;                  // 摆风开关
    bool sleep = false;                  // 睡眠模式
    bool eco = false;                    // 节能模式
    uint8_t humidity = 0;                // 室内湿度 (%)
    uint8_t errorCode = 0;               // 故障码
    
    std::chrono::system_clock::time_point lastUpdate;
};

/**
 * @brief 空调控制器
 * 
 * 通过 Modbus RTU 协议控制中央空调末端
 * 支持温度设定、模式切换、风速调节等功能
 * 
 * 典型寄存器映射 (可配置):
 * - 保持寄存器 0x0000: 电源开关 (0=关, 1=开)
 * - 保持寄存器 0x0001: 运行模式
 * - 保持寄存器 0x0002: 设定温度 (x10, 如 260 = 26.0°C)
 * - 保持寄存器 0x0003: 风速
 * - 输入寄存器 0x0000: 当前室温 (x10)
 * - 输入寄存器 0x0001: 室内湿度 (%)
 * - 输入寄存器 0x0002: 故障码
 */
class AcController : public Rs485DeviceDriver {
public:
    /**
     * @brief 构造函数
     * @param deviceId 设备 ID
     * @param modbusDriver Modbus RTU 驱动实例
     */
    AcController(const std::string& deviceId, std::shared_ptr<ModbusRtuDriver> modbusDriver);
    ~AcController() override;
    
    // IDeviceDriver 接口实现
    DeviceType deviceType() const override { return DeviceType::AirConditioner; }
    Result<void, GatewayError> initialize(const nlohmann::json& config) override;
    Result<void, GatewayError> start() override;
    void stop() override;
    bool isRunning() const override { return running_; }
    Result<void, GatewayError> poll() override;
    nlohmann::json getState() const override;
    
    // ========================================================================
    // 空调控制接口
    // ========================================================================
    
    /**
     * @brief 开机
     */
    Result<void, GatewayError> powerOn();
    
    /**
     * @brief 关机
     */
    Result<void, GatewayError> powerOff();
    
    /**
     * @brief 设置电源状态
     * @param on 开关状态
     */
    Result<void, GatewayError> setPower(bool on);
    
    /**
     * @brief 设置运行模式
     * @param mode 运行模式
     */
    Result<void, GatewayError> setMode(AcMode mode);
    
    /**
     * @brief 设置目标温度
     * @param tempCelsius 温度 (°C), 范围 16.0 ~ 30.0
     */
    Result<void, GatewayError> setTargetTemperature(double tempCelsius);
    
    /**
     * @brief 设置风速
     * @param speed 风速等级
     */
    Result<void, GatewayError> setFanSpeed(FanSpeed speed);
    
    /**
     * @brief 设置摆风
     * @param enable 是否启用
     */
    Result<void, GatewayError> setSwing(bool enable);
    
    /**
     * @brief 设置睡眠模式
     * @param enable 是否启用
     */
    Result<void, GatewayError> setSleepMode(bool enable);
    
    /**
     * @brief 设置节能模式
     * @param enable 是否启用
     */
    Result<void, GatewayError> setEcoMode(bool enable);
    
    /**
     * @brief 快速设置 (一次性设置多个参数)
     * @param power 电源
     * @param mode 模式
     * @param temp 温度
     * @param fanSpeed 风速
     */
    Result<void, GatewayError> quickSet(bool power, AcMode mode, double temp, FanSpeed fanSpeed);
    
    // ========================================================================
    // 状态查询接口
    // ========================================================================
    
    /**
     * @brief 获取当前空调状态
     */
    AcState getAcState() const;
    
    /**
     * @brief 获取当前室温
     */
    double getCurrentTemperature() const;
    
    /**
     * @brief 获取设定温度
     */
    double getTargetTemperature() const;
    
    /**
     * @brief 检查是否开机
     */
    bool isPowerOn() const;
    
    /**
     * @brief 获取当前模式
     */
    AcMode getMode() const;
    
    /**
     * @brief 检查是否有故障
     */
    bool hasError() const;
    
    /**
     * @brief 获取故障码
     */
    uint8_t getErrorCode() const;
    
    // ========================================================================
    // 配置接口
    // ========================================================================
    
    /**
     * @brief 设置温度范围
     * @param minTemp 最低温度
     * @param maxTemp 最高温度
     */
    void setTemperatureRange(double minTemp, double maxTemp);
    
    /**
     * @brief 配置寄存器地址
     */
    void setPowerRegister(uint16_t address) { regPower_ = address; }
    void setModeRegister(uint16_t address) { regMode_ = address; }
    void setTargetTempRegister(uint16_t address) { regTargetTemp_ = address; }
    void setFanSpeedRegister(uint16_t address) { regFanSpeed_ = address; }
    void setCurrentTempRegister(uint16_t address) { regCurrentTemp_ = address; }
    void setHumidityRegister(uint16_t address) { regHumidity_ = address; }
    void setErrorRegister(uint16_t address) { regError_ = address; }
    
    /**
     * @brief 设置温度缩放因子 (默认 10, 即寄存器值 260 = 26.0°C)
     */
    void setTemperatureScale(double scale) { tempScale_ = scale; }

private:
    // 读取空调状态
    Result<void, GatewayError> readState();
    
    // 写入单个寄存器
    Result<void, GatewayError> writeRegister(uint16_t address, uint16_t value);
    
    // 状态
    AcState state_;
    mutable std::mutex stateMutex_;
    std::atomic<bool> running_{false};
    
    // 寄存器地址配置 (保持寄存器)
    uint16_t regPower_ = 0x0000;       // 电源开关
    uint16_t regMode_ = 0x0001;        // 运行模式
    uint16_t regTargetTemp_ = 0x0002;  // 设定温度
    uint16_t regFanSpeed_ = 0x0003;    // 风速
    uint16_t regSwing_ = 0x0004;       // 摆风
    uint16_t regSleep_ = 0x0005;       // 睡眠模式
    uint16_t regEco_ = 0x0006;         // 节能模式
    
    // 输入寄存器地址配置
    uint16_t regCurrentTemp_ = 0x0000; // 当前室温
    uint16_t regHumidity_ = 0x0001;    // 湿度
    uint16_t regError_ = 0x0002;       // 故障码
    
    // 参数配置
    double minTemp_ = 16.0;
    double maxTemp_ = 30.0;
    double tempScale_ = 10.0;          // 温度缩放因子
};

} // namespace gateway

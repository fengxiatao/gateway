#pragma once

#include "gateway/device/device_driver.hpp"
#include <array>
#include <atomic>

namespace gateway {

/**
 * @brief 继电器状态
 */
struct RelayState {
    bool isOn = false;                               // 开关状态
    std::chrono::system_clock::time_point lastChange; // 最后变化时间
    uint32_t onCount = 0;                            // 累计开启次数
};

/**
 * @brief 8路继电器控制器
 * 
 * 用于控制办公室门禁系统
 * 支持通过 Modbus RTU 协议控制 8 路继电器
 * 
 * 典型寄存器映射:
 * - 线圈 0x0000 ~ 0x0007: 8路继电器开关控制
 * - 输入寄存器 0x0000: 继电器状态 (位映射)
 */
class RelayController : public Rs485DeviceDriver {
public:
    static constexpr size_t MAX_CHANNELS = 8;
    
    /**
     * @brief 构造函数
     * @param deviceId 设备 ID
     * @param modbusDriver Modbus RTU 驱动实例
     */
    RelayController(const std::string& deviceId, std::shared_ptr<ModbusRtuDriver> modbusDriver);
    ~RelayController() override;
    
    // IDeviceDriver 接口实现
    DeviceType deviceType() const override { return DeviceType::RelayController; }
    Result<void, GatewayError> initialize(const nlohmann::json& config) override;
    Result<void, GatewayError> start() override;
    void stop() override;
    bool isRunning() const override { return running_; }
    Result<void, GatewayError> poll() override;
    nlohmann::json getState() const override;
    
    // ========================================================================
    // 继电器控制接口
    // ========================================================================
    
    /**
     * @brief 打开指定通道的继电器
     * @param channel 通道号 (0-7)
     * @return 操作结果
     */
    Result<void, GatewayError> turnOn(uint8_t channel);
    
    /**
     * @brief 关闭指定通道的继电器
     * @param channel 通道号 (0-7)
     * @return 操作结果
     */
    Result<void, GatewayError> turnOff(uint8_t channel);
    
    /**
     * @brief 切换指定通道的继电器状态
     * @param channel 通道号 (0-7)
     * @return 操作结果
     */
    Result<void, GatewayError> toggle(uint8_t channel);
    
    /**
     * @brief 设置所有继电器状态
     * @param states 8位状态值 (每位对应一个通道)
     * @return 操作结果
     */
    Result<void, GatewayError> setAll(uint8_t states);
    
    /**
     * @brief 关闭所有继电器
     * @return 操作结果
     */
    Result<void, GatewayError> allOff();
    
    /**
     * @brief 脉冲控制 (开启后自动关闭)
     * @param channel 通道号 (0-7)
     * @param durationMs 脉冲持续时间 (毫秒)
     * @return 操作结果
     */
    Result<void, GatewayError> pulse(uint8_t channel, uint32_t durationMs = 500);
    
    /**
     * @brief 开门 (脉冲控制别名)
     * @param doorIndex 门索引 (0-7)
     * @param durationMs 开门持续时间 (毫秒)
     * @return 操作结果
     */
    Result<void, GatewayError> openDoor(uint8_t doorIndex, uint32_t durationMs = 3000);
    
    // ========================================================================
    // 状态查询接口
    // ========================================================================
    
    /**
     * @brief 获取指定通道状态
     * @param channel 通道号 (0-7)
     * @return 继电器状态
     */
    RelayState getChannelState(uint8_t channel) const;
    
    /**
     * @brief 获取所有通道状态
     * @return 所有通道状态数组
     */
    std::array<RelayState, MAX_CHANNELS> getAllStates() const;
    
    /**
     * @brief 检查指定通道是否开启
     * @param channel 通道号 (0-7)
     */
    bool isChannelOn(uint8_t channel) const;
    
    /**
     * @brief 获取当前开启的通道数量
     */
    size_t activeChannelCount() const;
    
    // ========================================================================
    // 配置接口
    // ========================================================================
    
    /**
     * @brief 设置通道名称 (如 "办公室1号门")
     * @param channel 通道号 (0-7)
     * @param name 名称
     */
    void setChannelName(uint8_t channel, const std::string& name);
    
    /**
     * @brief 获取通道名称
     */
    std::string getChannelName(uint8_t channel) const;
    
    /**
     * @brief 设置线圈起始地址
     * @param address 起始地址
     */
    void setCoilBaseAddress(uint16_t address) { coilBaseAddress_ = address; }
    
    /**
     * @brief 设置状态寄存器地址
     * @param address 寄存器地址
     */
    void setStatusRegisterAddress(uint16_t address) { statusRegisterAddress_ = address; }

private:
    // 验证通道号
    bool isValidChannel(uint8_t channel) const { return channel < MAX_CHANNELS; }
    
    // 读取所有继电器状态
    Result<void, GatewayError> readAllStates();
    
    // 写入单个继电器
    Result<void, GatewayError> writeChannel(uint8_t channel, bool state);
    
    // 配置
    uint16_t coilBaseAddress_ = 0x0000;        // 线圈起始地址
    uint16_t statusRegisterAddress_ = 0x0000;  // 状态寄存器地址
    bool useCoilMode_ = true;                   // 是否使用线圈模式 (vs 寄存器模式)
    uint32_t defaultPulseDurationMs_ = 500;    // 默认脉冲持续时间
    
    // 状态
    std::array<RelayState, MAX_CHANNELS> channelStates_;
    std::array<std::string, MAX_CHANNELS> channelNames_;
    mutable std::mutex stateMutex_;
    std::atomic<bool> running_{false};
};

} // namespace gateway

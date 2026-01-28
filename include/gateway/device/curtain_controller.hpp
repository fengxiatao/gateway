#pragma once

#include "gateway/device/device_driver.hpp"
#include <atomic>

namespace gateway {

/**
 * @brief 窗帘运行状态
 */
enum class CurtainMotionState {
    Stopped = 0,    // 停止
    Opening = 1,    // 正在打开
    Closing = 2     // 正在关闭
};

inline const char* curtainMotionStateToString(CurtainMotionState state) {
    switch (state) {
        case CurtainMotionState::Stopped: return "stopped";
        case CurtainMotionState::Opening: return "opening";
        case CurtainMotionState::Closing: return "closing";
        default:                          return "unknown";
    }
}

/**
 * @brief 窗帘状态
 */
struct CurtainState {
    uint8_t position = 0;                    // 当前位置 (0-100, 0=全关, 100=全开)
    uint8_t targetPosition = 0;              // 目标位置
    CurtainMotionState motionState = CurtainMotionState::Stopped;
    bool isCalibrated = false;               // 是否已校准
    uint8_t errorCode = 0;                   // 故障码
    
    std::chrono::system_clock::time_point lastUpdate;
};

/**
 * @brief 窗帘控制器
 * 
 * 通过 Modbus RTU 协议控制电动窗帘
 * 支持位置控制、开合控制等功能
 * 
 * 典型寄存器映射 (可配置):
 * - 保持寄存器 0x0000: 控制命令 (0=停止, 1=打开, 2=关闭)
 * - 保持寄存器 0x0001: 目标位置 (0-100)
 * - 输入寄存器 0x0000: 当前位置 (0-100)
 * - 输入寄存器 0x0001: 运行状态
 * - 输入寄存器 0x0002: 故障码
 */
class CurtainController : public Rs485DeviceDriver {
public:
    /**
     * @brief 构造函数
     * @param deviceId 设备 ID
     * @param modbusDriver Modbus RTU 驱动实例
     */
    CurtainController(const std::string& deviceId, std::shared_ptr<ModbusRtuDriver> modbusDriver);
    ~CurtainController() override;
    
    // IDeviceDriver 接口实现
    DeviceType deviceType() const override { return DeviceType::CurtainController; }
    Result<void, GatewayError> initialize(const nlohmann::json& config) override;
    Result<void, GatewayError> start() override;
    void stop() override;
    bool isRunning() const override { return running_; }
    Result<void, GatewayError> poll() override;
    nlohmann::json getState() const override;
    
    // ========================================================================
    // 窗帘控制接口
    // ========================================================================
    
    /**
     * @brief 打开窗帘 (全开)
     */
    Result<void, GatewayError> open();
    
    /**
     * @brief 关闭窗帘 (全关)
     */
    Result<void, GatewayError> close();
    
    /**
     * @brief 停止窗帘运动
     */
    Result<void, GatewayError> stopMotion();
    
    /**
     * @brief 设置窗帘位置
     * @param position 目标位置 (0-100, 0=全关, 100=全开)
     */
    Result<void, GatewayError> setPosition(uint8_t position);
    
    /**
     * @brief 增量调整位置
     * @param delta 位置增量 (正数打开，负数关闭)
     */
    Result<void, GatewayError> adjustPosition(int8_t delta);
    
    /**
     * @brief 窗帘校准
     * 先全开再全关以校准行程
     */
    Result<void, GatewayError> calibrate();
    
    // ========================================================================
    // 状态查询接口
    // ========================================================================
    
    /**
     * @brief 获取当前窗帘状态
     */
    CurtainState getCurtainState() const;
    
    /**
     * @brief 获取当前位置
     */
    uint8_t getPosition() const;
    
    /**
     * @brief 检查窗帘是否在运动中
     */
    bool isMoving() const;
    
    /**
     * @brief 检查窗帘是否完全打开
     */
    bool isFullyOpen() const;
    
    /**
     * @brief 检查窗帘是否完全关闭
     */
    bool isFullyClosed() const;
    
    /**
     * @brief 检查是否有故障
     */
    bool hasError() const;
    
    // ========================================================================
    // 配置接口
    // ========================================================================
    
    /**
     * @brief 设置窗帘名称
     */
    void setCurtainName(const std::string& name) { curtainName_ = name; }
    std::string getCurtainName() const { return curtainName_; }
    
    /**
     * @brief 配置寄存器地址
     */
    void setCommandRegister(uint16_t address) { regCommand_ = address; }
    void setTargetPositionRegister(uint16_t address) { regTargetPosition_ = address; }
    void setCurrentPositionRegister(uint16_t address) { regCurrentPosition_ = address; }
    void setMotionStateRegister(uint16_t address) { regMotionState_ = address; }
    void setErrorRegister(uint16_t address) { regError_ = address; }
    
    /**
     * @brief 设置运动超时时间 (毫秒)
     */
    void setMotionTimeout(uint32_t timeoutMs) { motionTimeoutMs_ = timeoutMs; }
    
    /**
     * @brief 设置是否反转方向
     */
    void setReverseDirection(bool reverse) { reverseDirection_ = reverse; }

private:
    // 读取窗帘状态
    Result<void, GatewayError> readState();
    
    // 发送控制命令
    Result<void, GatewayError> sendCommand(uint16_t command);
    
    // 写入目标位置
    Result<void, GatewayError> writeTargetPosition(uint8_t position);
    
    // 状态
    CurtainState state_;
    std::string curtainName_;
    mutable std::mutex stateMutex_;
    std::atomic<bool> running_{false};
    
    // 寄存器地址配置
    uint16_t regCommand_ = 0x0000;         // 控制命令
    uint16_t regTargetPosition_ = 0x0001;  // 目标位置
    uint16_t regCurrentPosition_ = 0x0000; // 当前位置 (输入寄存器)
    uint16_t regMotionState_ = 0x0001;     // 运行状态 (输入寄存器)
    uint16_t regError_ = 0x0002;           // 故障码 (输入寄存器)
    
    // 命令定义
    static constexpr uint16_t CMD_STOP = 0;
    static constexpr uint16_t CMD_OPEN = 1;
    static constexpr uint16_t CMD_CLOSE = 2;
    static constexpr uint16_t CMD_SET_POSITION = 3;
    
    // 配置参数
    uint32_t motionTimeoutMs_ = 60000;     // 运动超时 (60秒)
    bool reverseDirection_ = false;         // 是否反转方向
};

} // namespace gateway

#pragma once

#include "gateway/device/device_driver.hpp"
#include "gateway/protocol/modbus_tcp_driver.hpp"
#include <array>
#include <atomic>

namespace gateway {

/**
 * @brief 灯光状态
 */
struct LightState {
    bool isOn = false;                               // 开关状态
    uint8_t brightness = 100;                        // 亮度 (0-100%)
    uint16_t colorTemp = 4000;                       // 色温 (K)
    std::chrono::system_clock::time_point lastChange;
    uint32_t onCount = 0;                            // 累计开启次数
    uint32_t totalOnTimeSeconds = 0;                 // 累计开启时长 (秒)
};

/**
 * @brief 灯光场景
 */
struct LightScene {
    std::string name;
    std::array<bool, 4> states;            // 开关状态
    std::array<uint8_t, 4> brightness;     // 亮度
};

/**
 * @brief 网口4路灯控开关
 * 
 * 通过 Modbus TCP 或 HTTP API 控制
 * 支持开关控制、亮度调节、色温调节等功能
 * 
 * Modbus TCP 寄存器映射:
 * - 线圈 0x0000 ~ 0x0003: 4路灯开关控制
 * - 保持寄存器 0x0000 ~ 0x0003: 4路灯亮度 (0-100)
 * - 保持寄存器 0x0004 ~ 0x0007: 4路灯色温 (2700-6500K)
 */
class LightController : public IDeviceDriver {
public:
    static constexpr size_t MAX_CHANNELS = 4;
    
    /**
     * @brief 构造函数
     * @param deviceId 设备 ID
     */
    explicit LightController(const std::string& deviceId);
    ~LightController() override;
    
    // IDeviceDriver 接口实现
    DeviceType deviceType() const override { return DeviceType::LightController; }
    const std::string& deviceId() const override { return deviceId_; }
    Result<void, GatewayError> initialize(const nlohmann::json& config) override;
    Result<void, GatewayError> start() override;
    void stop() override;
    bool isRunning() const override { return running_; }
    DeviceDriverStatus status() const override;
    Result<void, GatewayError> poll() override;
    nlohmann::json getState() const override;
    
    // ========================================================================
    // 灯光控制接口
    // ========================================================================
    
    /**
     * @brief 打开指定通道的灯
     * @param channel 通道号 (0-3)
     */
    Result<void, GatewayError> turnOn(uint8_t channel);
    
    /**
     * @brief 关闭指定通道的灯
     * @param channel 通道号 (0-3)
     */
    Result<void, GatewayError> turnOff(uint8_t channel);
    
    /**
     * @brief 切换指定通道的灯状态
     * @param channel 通道号 (0-3)
     */
    Result<void, GatewayError> toggle(uint8_t channel);
    
    /**
     * @brief 设置亮度
     * @param channel 通道号 (0-3)
     * @param brightness 亮度 (0-100%)
     */
    Result<void, GatewayError> setBrightness(uint8_t channel, uint8_t brightness);
    
    /**
     * @brief 设置色温
     * @param channel 通道号 (0-3)
     * @param colorTemp 色温 (2700-6500K)
     */
    Result<void, GatewayError> setColorTemperature(uint8_t channel, uint16_t colorTemp);
    
    /**
     * @brief 全开
     */
    Result<void, GatewayError> allOn();
    
    /**
     * @brief 全关
     */
    Result<void, GatewayError> allOff();
    
    /**
     * @brief 设置所有灯的亮度
     * @param brightness 亮度 (0-100%)
     */
    Result<void, GatewayError> setAllBrightness(uint8_t brightness);
    
    /**
     * @brief 应用场景
     * @param scene 场景配置
     */
    Result<void, GatewayError> applyScene(const LightScene& scene);
    
    // ========================================================================
    // 状态查询接口
    // ========================================================================
    
    /**
     * @brief 获取指定通道状态
     */
    LightState getChannelState(uint8_t channel) const;
    
    /**
     * @brief 获取所有通道状态
     */
    std::array<LightState, MAX_CHANNELS> getAllStates() const;
    
    /**
     * @brief 检查指定通道是否开启
     */
    bool isChannelOn(uint8_t channel) const;
    
    /**
     * @brief 获取指定通道亮度
     */
    uint8_t getBrightness(uint8_t channel) const;
    
    /**
     * @brief 获取当前开启的灯数量
     */
    size_t activeLightCount() const;
    
    // ========================================================================
    // 配置接口
    // ========================================================================
    
    /**
     * @brief 设置通道名称
     */
    void setChannelName(uint8_t channel, const std::string& name);
    std::string getChannelName(uint8_t channel) const;
    
    /**
     * @brief 设置连接参数
     */
    void setHost(const std::string& host) { host_ = host; }
    void setPort(uint16_t port) { port_ = port; }
    void setUnitId(uint8_t unitId) { unitId_ = unitId; }
    
    /**
     * @brief 设置亮度范围
     */
    void setBrightnessRange(uint8_t min, uint8_t max);
    
    /**
     * @brief 设置色温范围
     */
    void setColorTempRange(uint16_t min, uint16_t max);

private:
    // 验证通道号
    bool isValidChannel(uint8_t channel) const { return channel < MAX_CHANNELS; }
    
    // 连接设备
    Result<void, GatewayError> connect();
    
    // 断开连接
    void disconnect();
    
    // 读取所有灯状态
    Result<void, GatewayError> readAllStates();
    
    // 写入单个灯开关
    Result<void, GatewayError> writeSwitch(uint8_t channel, bool state);
    
    // 写入亮度
    Result<void, GatewayError> writeBrightness(uint8_t channel, uint8_t brightness);
    
    // 写入色温
    Result<void, GatewayError> writeColorTemp(uint8_t channel, uint16_t colorTemp);
    
    // 更新通信状态
    void updateCommunicationSuccess();
    void updateCommunicationError(const std::string& error);
    
    std::string deviceId_;
    std::shared_ptr<ModbusTcpDriver> modbusDriver_;
    
    // 连接参数
    std::string host_;
    uint16_t port_ = 502;
    uint8_t unitId_ = 1;
    
    // 寄存器地址配置
    uint16_t coilBaseAddress_ = 0x0000;
    uint16_t brightnessBaseAddress_ = 0x0000;
    uint16_t colorTempBaseAddress_ = 0x0004;
    
    // 参数范围
    uint8_t minBrightness_ = 0;
    uint8_t maxBrightness_ = 100;
    uint16_t minColorTemp_ = 2700;
    uint16_t maxColorTemp_ = 6500;
    
    // 状态
    std::array<LightState, MAX_CHANNELS> channelStates_;
    std::array<std::string, MAX_CHANNELS> channelNames_;
    DeviceDriverStatus status_;
    mutable std::mutex stateMutex_;
    std::atomic<bool> running_{false};
    bool connected_ = false;
};

} // namespace gateway

#pragma once

/**
 * @file waveshare_relay.hpp
 * @brief 微雪 Modbus RTU Relay (D) 专用驱动
 * 
 * 参考文档: https://www.waveshare.net/wiki/Modbus_RTU_Relay_(D)
 * 
 * 特性：
 * - 支持 8 路继电器输出
 * - 支持 8 路数字量输入 (DI)
 * - 闪开闪闭功能 (硬件定时自动复位)
 * - 联动模式 (DI 控制继电器)
 */

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include <string>
#include <vector>
#include <cstdint>
#include <mutex>
#include <chrono>
#include <functional>
#include <memory>

namespace gateway {

// ==================== 配置 ====================

/**
 * @brief 微雪继电器配置
 */
struct WaveshareRelayConfig {
    std::string portName = "/dev/ttyUSB0";
    uint32_t baudRate = 9600;           // 默认9600, 支持4800/9600/19200/38400/57600/115200
    uint8_t deviceAddress = 0x01;       // 设备地址 (0x01-0xFF, 0x00为广播)
    uint32_t responseTimeoutMs = 1000;  // 响应超时
    uint32_t retryCount = 3;            // 重试次数
    uint8_t channelCount = 8;           // 通道数
};

// ==================== 枚举 ====================

/**
 * @brief 继电器控制模式 (参考文档)
 */
enum class RelayControlMode : uint8_t {
    Normal = 0x00,      // 普通模式 - 指令控制
    Linkage = 0x01,     // 联动模式 - DI 控制继电器
    FlipFlop = 0x02,    // 触发模式 - DI 触发翻转
};

/**
 * @brief 闪开闪闭类型
 */
enum class FlashType : uint8_t {
    FlashOpen = 0x01,   // 闪开 - 先开后闭
    FlashClose = 0x02   // 闪闭 - 先闭后开
};

// ==================== 数据结构 ====================

/**
 * @brief 继电器状态
 */
struct RelayStatus {
    uint8_t channel;
    bool isOn;
    std::chrono::steady_clock::time_point lastChangeTime;
};

/**
 * @brief 数字量输入状态
 */
struct DigitalInputStatus {
    uint8_t channel;
    bool isActive;
};

// ==================== 主类 ====================

/**
 * @brief 微雪 Modbus RTU 继电器驱动
 * 
 * 线程安全，直接使用 Linux 系统调用
 */
class WaveshareRelayDriver {
public:
    WaveshareRelayDriver();
    ~WaveshareRelayDriver();
    
    // 禁止拷贝
    WaveshareRelayDriver(const WaveshareRelayDriver&) = delete;
    WaveshareRelayDriver& operator=(const WaveshareRelayDriver&) = delete;
    
    // ==================== 初始化 ====================
    
    /**
     * @brief 初始化驱动
     */
    Result<void, GatewayError> initialize(const WaveshareRelayConfig& config);
    
    /**
     * @brief 连接设备
     */
    Result<void, GatewayError> connect();
    
    /**
     * @brief 断开连接
     */
    void disconnect();
    
    /**
     * @brief 是否已连接
     */
    bool isConnected() const;
    
    // ==================== 继电器控制 ====================
    
    /**
     * @brief 控制单个继电器 (功能码 0x05)
     * @param channel 通道号 (0-7)
     * @param on true=吸合, false=释放
     */
    Result<void, GatewayError> setSingleRelay(uint8_t channel, bool on);
    
    /**
     * @brief 控制全部继电器 (功能码 0x0F)
     * @param states 8位掩码，bit0=CH1, bit7=CH8
     */
    Result<void, GatewayError> setAllRelays(uint8_t states);
    
    /**
     * @brief 全部打开
     */
    Result<void, GatewayError> openAll();
    
    /**
     * @brief 全部关闭
     */
    Result<void, GatewayError> closeAll();
    
    // ==================== ⭐ 闪开闪闭 (门禁核心功能) ====================
    
    /**
     * @brief 闪开 - 继电器先吸合，延时后自动释放 (功能码 0x10)
     * 
     * 适用于门禁场景：
     * - 开锁后硬件自动延时关闭
     * - 即使网关断线，继电器也会自动复位
     * - 时间精度：100ms
     * 
     * @param channel 通道号 (0-7)
     * @param delayMs 延时时间 (100ms - 25500ms, 精度100ms)
     */
    Result<void, GatewayError> flashOpen(uint8_t channel, uint16_t delayMs);
    
    /**
     * @brief 闪闭 - 继电器先释放，延时后自动吸合
     * @param channel 通道号 (0-7)
     * @param delayMs 延时时间 (100ms - 25500ms)
     */
    Result<void, GatewayError> flashClose(uint8_t channel, uint16_t delayMs);
    
    // ==================== 状态读取 ====================
    
    /**
     * @brief 读取继电器状态 (功能码 0x01)
     * @return 8个通道的状态
     */
    Result<std::vector<bool>, GatewayError> readRelayStates();
    
    /**
     * @brief 读取单个继电器状态
     */
    Result<bool, GatewayError> readSingleRelayState(uint8_t channel);
    
    /**
     * @brief 读取数字量输入状态 (功能码 0x02)
     * @return 8个DI通道的状态
     */
    Result<std::vector<bool>, GatewayError> readDigitalInputs();
    
    // ==================== 设备配置 ====================
    
    /**
     * @brief 设置继电器控制模式
     * @param channel 通道号 (0-7)
     * @param mode 控制模式
     */
    Result<void, GatewayError> setControlMode(uint8_t channel, RelayControlMode mode);
    
    /**
     * @brief 读取软件版本
     * @return 版本号 (如 "V2.00")
     */
    Result<std::string, GatewayError> readSoftwareVersion();

private:
    // ==================== 串口操作 ====================
    
    /**
     * @brief 配置串口
     */
    bool configureSerialPort();
    
    /**
     * @brief 发送数据
     */
    bool writeData(const std::vector<uint8_t>& data);
    
    /**
     * @brief 读取数据
     */
    Result<std::vector<uint8_t>, GatewayError> readData(size_t maxBytes);
    
    /**
     * @brief 清空缓冲区
     */
    void flushBuffers();
    
    // ==================== Modbus 通信 ====================
    
    /**
     * @brief 发送 Modbus RTU 命令
     * @param functionCode 功能码
     * @param data 数据 (不含地址和功能码)
     * @return 响应数据 (不含地址、功能码和CRC)
     */
    Result<std::vector<uint8_t>, GatewayError> sendCommand(
        uint8_t functionCode, 
        const std::vector<uint8_t>& data);
    
    /**
     * @brief 计算 CRC16 (Modbus)
     */
    uint16_t calculateCRC16(const uint8_t* data, size_t length);
    
    /**
     * @brief 波特率转换为代码
     */
    uint8_t baudRateToCode(uint32_t baudRate);
    
    // ==================== 成员变量 ====================
    
    WaveshareRelayConfig config_;
    int serialFd_ = -1;  // Linux 串口文件描述符
    bool connected_ = false;
    mutable std::mutex mutex_;
    
    // 状态缓存
    std::vector<RelayStatus> relayStates_;
    std::vector<DigitalInputStatus> diStates_;
};

// ==================== 门禁专用包装器 ====================

/**
 * @brief 门禁控制器 - 基于微雪继电器
 * 
 * 使用闪开功能实现安全的门禁控制：
 * - 硬件自动延时关闭（不依赖软件）
 * - 支持并发请求
 * - 防抖动保护
 */
class WaveshareDoorController {
public:
    struct Config {
        WaveshareRelayConfig relay;
        uint16_t unlockDurationMs = 3000;   // 开锁时间 (使用闪开功能)
        uint16_t cooldownMs = 2000;         // 冷却时间
        bool useHardwareTimer = true;       // 使用硬件定时 (推荐)
    };
    
    using UnlockCallback = std::function<void(uint8_t channel, bool success, const std::string& msg)>;
    using DoorInputCallback = std::function<void(uint8_t channel, bool doorOpen)>;
    
    WaveshareDoorController();
    ~WaveshareDoorController();
    
    Result<void, GatewayError> initialize(const Config& config);
    Result<void, GatewayError> start();
    void stop();
    
    /**
     * @brief 开锁 (使用闪开功能)
     * 
     * 优势：
     * - 硬件自动定时关闭，即使软件崩溃也能恢复
     * - 时间精确，不受系统负载影响
     */
    Result<void, GatewayError> unlock(uint8_t channel, uint16_t durationMs = 0);
    
    /**
     * @brief 紧急全开 (消防模式)
     */
    Result<void, GatewayError> emergencyUnlockAll();
    
    /**
     * @brief 紧急全关
     */
    Result<void, GatewayError> emergencyLockAll();
    
    /**
     * @brief 获取门状态 (通过DI输入)
     */
    Result<bool, GatewayError> isDoorOpen(uint8_t channel);
    
    void setUnlockCallback(UnlockCallback callback);
    void setDoorInputCallback(DoorInputCallback callback);

private:
    bool canUnlock(uint8_t channel) const;
    void updateLastUnlockTime(uint8_t channel);
    
    Config config_;
    std::unique_ptr<WaveshareRelayDriver> driver_;
    std::vector<std::chrono::steady_clock::time_point> lastUnlockTimes_;
    mutable std::mutex mutex_;
    bool running_ = false;
    
    UnlockCallback unlockCallback_;
    DoorInputCallback doorInputCallback_;
};

} // namespace gateway

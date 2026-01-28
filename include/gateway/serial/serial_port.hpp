#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/model/protocol_config.hpp"

#include <string>
#include <vector>
#include <cstdint>
#include <memory>
#include <mutex>
#include <chrono>
#include <functional>

namespace gateway {

/**
 * @brief 串口配置
 */
struct SerialConfig {
    std::string port;                    // 串口设备路径 (如 /dev/ttyUSB0)
    uint32_t baudRate = 9600;            // 波特率
    uint8_t dataBits = 8;                // 数据位 (5, 6, 7, 8)
    uint8_t stopBits = 1;                // 停止位 (1, 2)
    Parity parity = Parity::None;        // 校验位
    uint32_t timeoutMs = 1000;           // 读写超时 (毫秒)
    bool flowControl = false;            // 硬件流控制
    
    bool operator==(const SerialConfig& other) const {
        return port == other.port &&
               baudRate == other.baudRate &&
               dataBits == other.dataBits &&
               stopBits == other.stopBits &&
               parity == other.parity &&
               timeoutMs == other.timeoutMs &&
               flowControl == other.flowControl;
    }
};

/**
 * @brief 串口状态
 */
enum class SerialPortStatus {
    Closed,         // 关闭
    Open,           // 打开
    Error           // 错误
};

/**
 * @brief 串口接口 - 抽象基类
 */
class ISerialPort {
public:
    virtual ~ISerialPort() = default;
    
    /**
     * @brief 打开串口
     * @param config 串口配置
     * @return 成功或错误
     */
    virtual Result<void, GatewayError> open(const SerialConfig& config) = 0;
    
    /**
     * @brief 关闭串口
     */
    virtual void close() = 0;
    
    /**
     * @brief 检查串口是否打开
     */
    virtual bool isOpen() const = 0;
    
    /**
     * @brief 获取串口状态
     */
    virtual SerialPortStatus status() const = 0;
    
    /**
     * @brief 写入数据
     * @param data 要写入的数据
     * @return 实际写入的字节数或错误
     */
    virtual Result<size_t, GatewayError> write(const std::vector<uint8_t>& data) = 0;
    
    /**
     * @brief 读取数据
     * @param maxBytes 最大读取字节数
     * @param timeoutMs 超时时间 (毫秒)
     * @return 读取到的数据或错误
     */
    virtual Result<std::vector<uint8_t>, GatewayError> read(size_t maxBytes, uint32_t timeoutMs = 1000) = 0;
    
    /**
     * @brief 写入后立即读取 (事务操作)
     * @param request 要发送的请求数据
     * @param expectedBytes 期望读取的字节数
     * @param timeoutMs 超时时间 (毫秒)
     * @return 响应数据或错误
     */
    virtual Result<std::vector<uint8_t>, GatewayError> transaction(
        const std::vector<uint8_t>& request,
        size_t expectedBytes,
        uint32_t timeoutMs = 1000) = 0;
    
    /**
     * @brief 清空接收缓冲区
     */
    virtual void flushInput() = 0;
    
    /**
     * @brief 清空发送缓冲区
     */
    virtual void flushOutput() = 0;
    
    /**
     * @brief 获取当前配置
     */
    virtual const SerialConfig& config() const = 0;
    
    /**
     * @brief 获取串口路径
     */
    virtual const std::string& portPath() const = 0;
    
    /**
     * @brief 获取最后错误信息
     */
    virtual std::string lastError() const = 0;
};

/**
 * @brief Linux 串口实现 (基于 termios)
 */
class LinuxSerialPort : public ISerialPort {
public:
    LinuxSerialPort();
    ~LinuxSerialPort() override;
    
    // 禁止拷贝
    LinuxSerialPort(const LinuxSerialPort&) = delete;
    LinuxSerialPort& operator=(const LinuxSerialPort&) = delete;
    
    // 移动构造
    LinuxSerialPort(LinuxSerialPort&& other) noexcept;
    LinuxSerialPort& operator=(LinuxSerialPort&& other) noexcept;
    
    // ISerialPort 接口实现
    Result<void, GatewayError> open(const SerialConfig& config) override;
    void close() override;
    bool isOpen() const override;
    SerialPortStatus status() const override;
    Result<size_t, GatewayError> write(const std::vector<uint8_t>& data) override;
    Result<std::vector<uint8_t>, GatewayError> read(size_t maxBytes, uint32_t timeoutMs = 1000) override;
    Result<std::vector<uint8_t>, GatewayError> transaction(
        const std::vector<uint8_t>& request,
        size_t expectedBytes,
        uint32_t timeoutMs = 1000) override;
    void flushInput() override;
    void flushOutput() override;
    const SerialConfig& config() const override { return config_; }
    const std::string& portPath() const override { return config_.port; }
    std::string lastError() const override;

private:
    // 配置波特率
    bool setBaudRate(int fd, uint32_t baudRate);
    
    // 配置数据位、停止位、校验位
    bool setDataFormat(int fd, uint8_t dataBits, uint8_t stopBits, Parity parity);
    
    int fd_ = -1;                        // 文件描述符
    SerialConfig config_;                // 当前配置
    SerialPortStatus status_ = SerialPortStatus::Closed;
    std::string lastError_;
    mutable std::mutex mutex_;
};

/**
 * @brief 创建串口实例的工厂函数
 */
std::unique_ptr<ISerialPort> createSerialPort();

} // namespace gateway

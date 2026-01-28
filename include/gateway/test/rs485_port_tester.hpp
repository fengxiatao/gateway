#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/model/protocol_config.hpp"
#include <string>
#include <vector>
#include <chrono>

namespace gateway {

/**
 * @brief RS485端口测试结果
 */
struct Rs485TestResult {
    std::string port;                   // 端口路径
    bool isAccessible = false;          // 端口是否可访问
    bool canOpen = false;               // 是否能打开端口
    bool canConfigure = false;          // 是否能配置端口参数
    bool canSendReceive = false;        // 是否能发送接收数据
    std::string errorMessage;           // 错误信息
    std::chrono::milliseconds responseTime{0}; // 响应时间
};

/**
 * @brief RS485端口测试配置
 */
struct Rs485TestConfig {
    uint32_t baudRate = 9600;           // 测试波特率
    uint8_t dataBits = 8;               // 数据位
    uint8_t stopBits = 1;               // 停止位
    Parity parity = Parity::None;       // 校验位
    uint32_t timeoutMs = 3000;          // 超时时间
    bool enableLoopback = true;         // 启用回环测试
    std::vector<uint32_t> testBaudRates = {9600, 19200, 38400, 115200}; // 测试多个波特率
};

/**
 * @brief RS485端口测试器
 * 用于测试开发板上的RS485端口是否正常工作
 */
class Rs485PortTester {
public:
    Rs485PortTester() = default;
    ~Rs485PortTester() = default;

    /**
     * @brief 测试单个RS485端口
     * @param port 端口路径 (如 /dev/ttyS7)
     * @param config 测试配置
     * @return 测试结果
     */
    Result<Rs485TestResult, GatewayError> testPort(
        const std::string& port, 
        const Rs485TestConfig& config = Rs485TestConfig{});

    /**
     * @brief 测试多个RS485端口
     * @param ports 端口路径列表
     * @param config 测试配置
     * @return 所有端口的测试结果
     */
    Result<std::vector<Rs485TestResult>, GatewayError> testPorts(
        const std::vector<std::string>& ports,
        const Rs485TestConfig& config = Rs485TestConfig{});

    /**
     * @brief 测试开发板默认的4个RS485端口
     * @param config 测试配置
     * @return 所有端口的测试结果
     */
    Result<std::vector<Rs485TestResult>, GatewayError> testDefaultPorts(
        const Rs485TestConfig& config = Rs485TestConfig{});

    /**
     * @brief 执行Modbus RTU通信测试
     * @param port 端口路径
     * @param slaveId 从站地址
     * @param config 测试配置
     * @return 测试结果
     */
    Result<Rs485TestResult, GatewayError> testModbusRtu(
        const std::string& port,
        uint8_t slaveId = 1,
        const Rs485TestConfig& config = Rs485TestConfig{});

    /**
     * @brief 生成测试报告
     * @param results 测试结果列表
     * @return 格式化的测试报告
     */
    std::string generateReport(const std::vector<Rs485TestResult>& results);

private:
    // 检查端口文件是否存在且可访问
    bool checkPortAccess(const std::string& port);

    // 打开并配置串口
    Result<int, GatewayError> openAndConfigurePort(
        const std::string& port, 
        const Rs485TestConfig& config);

    // 执行回环测试
    Result<bool, GatewayError> performLoopbackTest(
        int fd, 
        const Rs485TestConfig& config);

    // 执行Modbus RTU读取测试
    Result<bool, GatewayError> performModbusTest(
        int fd, 
        uint8_t slaveId,
        const Rs485TestConfig& config);

    // 关闭端口
    void closePort(int fd);

    // 计算CRC16 (Modbus)
    static uint16_t calculateCRC16(const uint8_t* data, size_t length);

    // 格式化错误信息
    std::string formatError(const std::string& operation, int errorCode);
};

} // namespace gateway
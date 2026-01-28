#include "gateway/test/rs485_port_tester.hpp"
#include "gateway/core/logger.hpp"

#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#include <cstring>
#include <chrono>
#include <sstream>
#include <iomanip>

namespace gateway {

// 开发板默认的RS485端口
static const std::vector<std::string> DEFAULT_RS485_PORTS = {
    "/dev/ttyS7",  // 485-1
    "/dev/ttyS8",  // 485-2
    "/dev/ttyS9",  // 485-3
    "/dev/ttyS5"   // 485-4
};

Result<Rs485TestResult, GatewayError> Rs485PortTester::testPort(
    const std::string& port, 
    const Rs485TestConfig& config)
{
    Rs485TestResult result;
    result.port = port;
    
    auto startTime = std::chrono::steady_clock::now();
    
    // 1. 检查端口访问权限
    result.isAccessible = checkPortAccess(port);
    if (!result.isAccessible) {
        result.errorMessage = "Port not accessible or does not exist";
        return Result<Rs485TestResult, GatewayError>::ok(std::move(result));
    }
    
    // 2. 尝试打开并配置端口
    auto fdResult = openAndConfigurePort(port, config);
    if (!fdResult) {
        result.errorMessage = fdResult.error().message();
        return Result<Rs485TestResult, GatewayError>::ok(std::move(result));
    }
    
    int fd = fdResult.value();
    result.canOpen = true;
    result.canConfigure = true;
    
    // 3. 执行回环测试
    if (config.enableLoopback) {
        auto loopbackResult = performLoopbackTest(fd, config);
        if (loopbackResult) {
            result.canSendReceive = loopbackResult.value();
        } else {
            result.errorMessage = loopbackResult.error().message();
        }
    } else {
        result.canSendReceive = true; // 跳过回环测试
    }
    
    closePort(fd);
    
    auto endTime = std::chrono::steady_clock::now();
    result.responseTime = std::chrono::duration_cast<std::chrono::milliseconds>(
        endTime - startTime);
    
    return Result<Rs485TestResult, GatewayError>::ok(std::move(result));
}

Result<std::vector<Rs485TestResult>, GatewayError> Rs485PortTester::testPorts(
    const std::vector<std::string>& ports,
    const Rs485TestConfig& config)
{
    std::vector<Rs485TestResult> results;
    results.reserve(ports.size());
    
    for (const auto& port : ports) {
        auto result = testPort(port, config);
        if (result) {
            results.push_back(std::move(result).value());
        } else {
            Rs485TestResult failedResult;
            failedResult.port = port;
            failedResult.errorMessage = result.error().message();
            results.push_back(std::move(failedResult));
        }
    }
    
    return Result<std::vector<Rs485TestResult>, GatewayError>::ok(std::move(results));
}

Result<std::vector<Rs485TestResult>, GatewayError> Rs485PortTester::testDefaultPorts(
    const Rs485TestConfig& config)
{
    return testPorts(DEFAULT_RS485_PORTS, config);
}

Result<Rs485TestResult, GatewayError> Rs485PortTester::testModbusRtu(
    const std::string& port,
    uint8_t slaveId,
    const Rs485TestConfig& config)
{
    Rs485TestResult result;
    result.port = port;
    
    auto startTime = std::chrono::steady_clock::now();
    
    // 检查端口访问权限
    result.isAccessible = checkPortAccess(port);
    if (!result.isAccessible) {
        result.errorMessage = "Port not accessible or does not exist";
        return Result<Rs485TestResult, GatewayError>::ok(std::move(result));
    }
    
    // 打开并配置端口
    auto fdResult = openAndConfigurePort(port, config);
    if (!fdResult) {
        result.errorMessage = fdResult.error().message();
        return Result<Rs485TestResult, GatewayError>::ok(std::move(result));
    }
    
    int fd = fdResult.value();
    result.canOpen = true;
    result.canConfigure = true;
    
    // 执行Modbus RTU测试
    auto modbusResult = performModbusTest(fd, slaveId, config);
    if (modbusResult) {
        result.canSendReceive = modbusResult.value();
    } else {
        result.errorMessage = modbusResult.error().message();
    }
    
    closePort(fd);
    
    auto endTime = std::chrono::steady_clock::now();
    result.responseTime = std::chrono::duration_cast<std::chrono::milliseconds>(
        endTime - startTime);
    
    return Result<Rs485TestResult, GatewayError>::ok(std::move(result));
}

std::string Rs485PortTester::generateReport(const std::vector<Rs485TestResult>& results)
{
    std::ostringstream report;
    
    report << "=== RS485端口测试报告 ===\n";
    report << "测试时间: " << std::chrono::system_clock::now().time_since_epoch().count() << "\n\n";
    
    for (size_t i = 0; i < results.size(); ++i) {
        const auto& result = results[i];
        
        report << "端口 " << (i + 1) << ": " << result.port << "\n";
        report << "  - 可访问: " << (result.isAccessible ? "是" : "否") << "\n";
        report << "  - 可打开: " << (result.canOpen ? "是" : "否") << "\n";
        report << "  - 可配置: " << (result.canConfigure ? "是" : "否") << "\n";
        report << "  - 通信正常: " << (result.canSendReceive ? "是" : "否") << "\n";
        report << "  - 响应时间: " << result.responseTime.count() << "ms\n";
        
        if (!result.errorMessage.empty()) {
            report << "  - 错误信息: " << result.errorMessage << "\n";
        }
        
        // 总体状态
        bool isHealthy = result.isAccessible && result.canOpen && 
                        result.canConfigure && result.canSendReceive;
        report << "  - 状态: " << (isHealthy ? "正常" : "异常") << "\n";
        
        if (i < results.size() - 1) {
            report << "\n";
        }
    }
    
    // 统计信息
    size_t healthyCount = 0;
    for (const auto& result : results) {
        if (result.isAccessible && result.canOpen && 
            result.canConfigure && result.canSendReceive) {
            healthyCount++;
        }
    }
    
    report << "\n=== 测试统计 ===\n";
    report << "总端口数: " << results.size() << "\n";
    report << "正常端口数: " << healthyCount << "\n";
    report << "异常端口数: " << (results.size() - healthyCount) << "\n";
    report << "成功率: " << std::fixed << std::setprecision(1) 
           << (results.empty() ? 0.0 : (double)healthyCount / results.size() * 100.0) << "%\n";
    
    return report.str();
}

bool Rs485PortTester::checkPortAccess(const std::string& port)
{
    struct stat st;
    if (stat(port.c_str(), &st) != 0) {
        return false;  // 文件不存在
    }
    
    // 检查是否为字符设备
    if (!S_ISCHR(st.st_mode)) {
        return false;
    }
    
    // 检查读写权限
    if (access(port.c_str(), R_OK | W_OK) != 0) {
        return false;
    }
    
    return true;
}

Result<int, GatewayError> Rs485PortTester::openAndConfigurePort(
    const std::string& port, 
    const Rs485TestConfig& config)
{
    // 打开串口
    int fd = open(port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        return Result<int, GatewayError>::err(
            GatewayError::protocolError("RS485", formatError("open", errno)));
    }
    
    // 配置串口参数
    struct termios tty;
    if (tcgetattr(fd, &tty) != 0) {
        close(fd);
        return Result<int, GatewayError>::err(
            GatewayError::protocolError("RS485", formatError("tcgetattr", errno)));
    }
    
    // 设置波特率
    speed_t speed;
    switch (config.baudRate) {
        case 9600:   speed = B9600; break;
        case 19200:  speed = B19200; break;
        case 38400:  speed = B38400; break;
        case 57600:  speed = B57600; break;
        case 115200: speed = B115200; break;
        default:     speed = B9600; break;
    }
    
    cfsetispeed(&tty, speed);
    cfsetospeed(&tty, speed);
    
    // 设置数据位
    tty.c_cflag &= ~CSIZE;
    switch (config.dataBits) {
        case 5: tty.c_cflag |= CS5; break;
        case 6: tty.c_cflag |= CS6; break;
        case 7: tty.c_cflag |= CS7; break;
        case 8: tty.c_cflag |= CS8; break;
        default: tty.c_cflag |= CS8; break;
    }
    
    // 设置停止位
    if (config.stopBits == 2) {
        tty.c_cflag |= CSTOPB;
    } else {
        tty.c_cflag &= ~CSTOPB;
    }
    
    // 设置校验位
    switch (config.parity) {
        case Parity::None:
            tty.c_cflag &= ~PARENB;
            break;
        case Parity::Odd:
            tty.c_cflag |= PARENB;
            tty.c_cflag |= PARODD;
            break;
        case Parity::Even:
            tty.c_cflag |= PARENB;
            tty.c_cflag &= ~PARODD;
            break;
    }
    
    // 其他设置
    tty.c_cflag |= CREAD | CLOCAL;  // 启用接收，忽略调制解调器控制线
    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);  // 原始模式
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);  // 禁用软件流控
    tty.c_oflag &= ~OPOST;  // 原始输出
    
    // 设置超时
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = config.timeoutMs / 100;  // 以0.1秒为单位
    
    if (tcsetattr(fd, TCSANOW, &tty) != 0) {
        close(fd);
        return Result<int, GatewayError>::err(
            GatewayError::protocolError("RS485", formatError("tcsetattr", errno)));
    }
    
    // 清空缓冲区
    tcflush(fd, TCIOFLUSH);
    
    return Result<int, GatewayError>::ok(fd);
}

Result<bool, GatewayError> Rs485PortTester::performLoopbackTest(
    int fd, 
    const Rs485TestConfig& config)
{
    // 测试数据
    const uint8_t testData[] = {0x01, 0x02, 0x03, 0x04, 0x05};
    const size_t testDataSize = sizeof(testData);
    
    // 发送测试数据
    ssize_t written = write(fd, testData, testDataSize);
    if (written != static_cast<ssize_t>(testDataSize)) {
        return Result<bool, GatewayError>::err(
            GatewayError::protocolError("RS485", "Failed to write test data"));
    }
    
    // 等待数据传输完成
    tcdrain(fd);
    
    // 读取回环数据
    uint8_t readBuffer[testDataSize];
    ssize_t totalRead = 0;
    auto startTime = std::chrono::steady_clock::now();
    
    while (totalRead < static_cast<ssize_t>(testDataSize)) {
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime);
        
        if (elapsed.count() > config.timeoutMs) {
            return Result<bool, GatewayError>::err(
                GatewayError::protocolError("RS485", "Loopback test timeout"));
        }
        
        ssize_t bytesRead = read(fd, readBuffer + totalRead, testDataSize - totalRead);
        if (bytesRead > 0) {
            totalRead += bytesRead;
        } else if (bytesRead < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            return Result<bool, GatewayError>::err(
                GatewayError::protocolError("RS485", formatError("read", errno)));
        }
        
        // 短暂休眠避免CPU占用过高
        usleep(1000);  // 1ms
    }
    
    // 验证数据
    if (memcmp(testData, readBuffer, testDataSize) != 0) {
        return Result<bool, GatewayError>::err(
            GatewayError::protocolError("RS485", "Loopback data mismatch"));
    }
    
    return Result<bool, GatewayError>::ok(true);
}

Result<bool, GatewayError> Rs485PortTester::performModbusTest(
    int fd, 
    uint8_t slaveId,
    const Rs485TestConfig& config)
{
    // 构造Modbus RTU读保持寄存器请求 (功能码0x03)
    // 读取地址0x0000开始的1个寄存器
    uint8_t request[] = {
        slaveId,    // 从站地址
        0x03,       // 功能码：读保持寄存器
        0x00, 0x00, // 起始地址 (高字节, 低字节)
        0x00, 0x01, // 寄存器数量 (高字节, 低字节)
        0x00, 0x00  // CRC16 (将被计算填入)
    };
    
    // 计算并填入CRC16
    uint16_t crc = calculateCRC16(request, 6);
    request[6] = crc & 0xFF;        // CRC低字节
    request[7] = (crc >> 8) & 0xFF; // CRC高字节
    
    // 发送请求
    ssize_t written = write(fd, request, sizeof(request));
    if (written != sizeof(request)) {
        return Result<bool, GatewayError>::err(
            GatewayError::protocolError("RS485", "Failed to send Modbus request"));
    }
    
    tcdrain(fd);
    
    // 读取响应 (最少5字节：地址+功能码+字节数+数据+CRC)
    uint8_t response[256];
    ssize_t totalRead = 0;
    auto startTime = std::chrono::steady_clock::now();
    
    while (totalRead < 5) {  // 至少读取5字节
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime);
        
        if (elapsed.count() > config.timeoutMs) {
            // 超时不一定是错误，可能没有从站设备
            return Result<bool, GatewayError>::ok(false);
        }
        
        ssize_t bytesRead = read(fd, response + totalRead, sizeof(response) - totalRead);
        if (bytesRead > 0) {
            totalRead += bytesRead;
        } else if (bytesRead < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            return Result<bool, GatewayError>::err(
                GatewayError::protocolError("RS485", formatError("read", errno)));
        }
        
        usleep(1000);  // 1ms
    }
    
    // 简单验证响应格式
    if (totalRead >= 5 && response[0] == slaveId) {
        // 收到了来自正确从站的响应
        return Result<bool, GatewayError>::ok(true);
    }
    
    // 没有收到有效响应，但端口通信正常
    return Result<bool, GatewayError>::ok(false);
}

void Rs485PortTester::closePort(int fd)
{
    if (fd >= 0) {
        close(fd);
    }
}

uint16_t Rs485PortTester::calculateCRC16(const uint8_t* data, size_t length)
{
    uint16_t crc = 0xFFFF;
    
    for (size_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 0x0001) {
                crc = (crc >> 1) ^ 0xA001;
            } else {
                crc >>= 1;
            }
        }
    }
    
    return crc;
}

std::string Rs485PortTester::formatError(const std::string& operation, int errorCode)
{
    return operation + " failed: " + std::strerror(errorCode) + " (" + std::to_string(errorCode) + ")";
}

} // namespace gateway
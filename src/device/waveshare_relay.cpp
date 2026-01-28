#include "gateway/device/waveshare_relay.hpp"
#include <cstring>
#include <sstream>
#include <iomanip>
#include <thread>

// Linux 串口头文件
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/ioctl.h>
#include <errno.h>

namespace gateway {

// ==================== CRC16 查表法 ====================

static const uint16_t CRC16_TABLE[256] = {
    0x0000, 0xC0C1, 0xC181, 0x0140, 0xC301, 0x03C0, 0x0280, 0xC241,
    0xC601, 0x06C0, 0x0780, 0xC741, 0x0500, 0xC5C1, 0xC481, 0x0440,
    0xCC01, 0x0CC0, 0x0D80, 0xCD41, 0x0F00, 0xCFC1, 0xCE81, 0x0E40,
    0x0A00, 0xCAC1, 0xCB81, 0x0B40, 0xC901, 0x09C0, 0x0880, 0xC841,
    0xD801, 0x18C0, 0x1980, 0xD941, 0x1B00, 0xDBC1, 0xDA81, 0x1A40,
    0x1E00, 0xDEC1, 0xDF81, 0x1F40, 0xDD01, 0x1DC0, 0x1C80, 0xDC41,
    0x1400, 0xD4C1, 0xD581, 0x1540, 0xD701, 0x17C0, 0x1680, 0xD641,
    0xD201, 0x12C0, 0x1380, 0xD341, 0x1100, 0xD1C1, 0xD081, 0x1040,
    0xF001, 0x30C0, 0x3180, 0xF141, 0x3300, 0xF3C1, 0xF281, 0x3240,
    0x3600, 0xF6C1, 0xF781, 0x3740, 0xF501, 0x35C0, 0x3480, 0xF441,
    0x3C00, 0xFCC1, 0xFD81, 0x3D40, 0xFF01, 0x3FC0, 0x3E80, 0xFE41,
    0xFA01, 0x3AC0, 0x3B80, 0xFB41, 0x3900, 0xF9C1, 0xF881, 0x3840,
    0x2800, 0xE8C1, 0xE981, 0x2940, 0xEB01, 0x2BC0, 0x2A80, 0xEA41,
    0xEE01, 0x2EC0, 0x2F80, 0xEF41, 0x2D00, 0xEDC1, 0xEC81, 0x2C40,
    0xE401, 0x24C0, 0x2580, 0xE541, 0x2700, 0xE7C1, 0xE681, 0x2640,
    0x2200, 0xE2C1, 0xE381, 0x2340, 0xE101, 0x21C0, 0x2080, 0xE041,
    0xA001, 0x60C0, 0x6180, 0xA141, 0x6300, 0xA3C1, 0xA281, 0x6240,
    0x6600, 0xA6C1, 0xA781, 0x6740, 0xA501, 0x65C0, 0x6480, 0xA441,
    0x6C00, 0xACC1, 0xAD81, 0x6D40, 0xAF01, 0x6FC0, 0x6E80, 0xAE41,
    0xAA01, 0x6AC0, 0x6B80, 0xAB41, 0x6900, 0xA9C1, 0xA881, 0x6840,
    0x7800, 0xB8C1, 0xB981, 0x7940, 0xBB01, 0x7BC0, 0x7A80, 0xBA41,
    0xBE01, 0x7EC0, 0x7F80, 0xBF41, 0x7D00, 0xBDC1, 0xBC81, 0x7C40,
    0xB401, 0x74C0, 0x7580, 0xB541, 0x7700, 0xB7C1, 0xB681, 0x7640,
    0x7200, 0xB2C1, 0xB381, 0x7340, 0xB101, 0x71C0, 0x7080, 0xB041,
    0x5000, 0x90C1, 0x9181, 0x5140, 0x9301, 0x53C0, 0x5280, 0x9241,
    0x9601, 0x56C0, 0x5780, 0x9741, 0x5500, 0x95C1, 0x9481, 0x5440,
    0x9C01, 0x5CC0, 0x5D80, 0x9D41, 0x5F00, 0x9FC1, 0x9E81, 0x5E40,
    0x5A00, 0x9AC1, 0x9B81, 0x5B40, 0x9901, 0x59C0, 0x5880, 0x9841,
    0x8801, 0x48C0, 0x4980, 0x8941, 0x4B00, 0x8BC1, 0x8A81, 0x4A40,
    0x4E00, 0x8EC1, 0x8F81, 0x4F40, 0x8D01, 0x4DC0, 0x4C80, 0x8C41,
    0x4400, 0x84C1, 0x8581, 0x4540, 0x8701, 0x47C0, 0x4680, 0x8641,
    0x8201, 0x42C0, 0x4380, 0x8341, 0x4100, 0x81C1, 0x8081, 0x4040
};

// ==================== 波特率转换辅助 ====================

static speed_t baudRateToSpeed(uint32_t baudRate) {
    switch (baudRate) {
        case 4800:   return B4800;
        case 9600:   return B9600;
        case 19200:  return B19200;
        case 38400:  return B38400;
        case 57600:  return B57600;
        case 115200: return B115200;
        default:     return B9600;
    }
}

// ==================== WaveshareRelayDriver ====================

WaveshareRelayDriver::WaveshareRelayDriver() 
    : serialFd_(-1), connected_(false) {
}

WaveshareRelayDriver::~WaveshareRelayDriver() {
    disconnect();
}

Result<void, GatewayError> WaveshareRelayDriver::initialize(const WaveshareRelayConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    config_ = config;
    
    // 初始化状态缓存
    relayStates_.resize(config_.channelCount);
    diStates_.resize(config_.channelCount);
    
    for (uint8_t i = 0; i < config_.channelCount; ++i) {
        relayStates_[i].channel = i;
        relayStates_[i].isOn = false;
        diStates_[i].channel = i;
        diStates_[i].isActive = false;
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> WaveshareRelayDriver::connect() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (connected_) {
        return Result<void, GatewayError>::ok();
    }
    
    // 打开串口
    serialFd_ = ::open(config_.portName.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (serialFd_ < 0) {
        return Result<void, GatewayError>::err(
            GatewayError::ioError("Failed to open serial port: " + config_.portName + 
                                 " (" + std::string(strerror(errno)) + ")"));
    }
    
    // 配置串口
    if (!configureSerialPort()) {
        ::close(serialFd_);
        serialFd_ = -1;
        return Result<void, GatewayError>::err(
            GatewayError::ioError("Failed to configure serial port"));
    }
    
    connected_ = true;
    return Result<void, GatewayError>::ok();
}

void WaveshareRelayDriver::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (serialFd_ >= 0) {
        ::close(serialFd_);
        serialFd_ = -1;
    }
    connected_ = false;
}

bool WaveshareRelayDriver::isConnected() const {
    return connected_;
}

bool WaveshareRelayDriver::configureSerialPort() {
    struct termios tty;
    memset(&tty, 0, sizeof(tty));
    
    if (tcgetattr(serialFd_, &tty) != 0) {
        return false;
    }
    
    // 设置波特率
    speed_t speed = baudRateToSpeed(config_.baudRate);
    cfsetispeed(&tty, speed);
    cfsetospeed(&tty, speed);
    
    // 8N1: 8数据位, 无校验, 1停止位
    tty.c_cflag &= ~PARENB;        // 无校验
    tty.c_cflag &= ~CSTOPB;        // 1停止位
    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8;            // 8数据位
    
    // 禁用硬件流控
    tty.c_cflag &= ~CRTSCTS;
    
    // 启用接收
    tty.c_cflag |= CREAD | CLOCAL;
    
    // 原始模式
    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);
    tty.c_oflag &= ~OPOST;
    tty.c_oflag &= ~ONLCR;
    
    // 读取超时设置
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 10;  // 1秒超时
    
    if (tcsetattr(serialFd_, TCSANOW, &tty) != 0) {
        return false;
    }
    
    // 清空缓冲区
    tcflush(serialFd_, TCIOFLUSH);
    
    return true;
}

bool WaveshareRelayDriver::writeData(const std::vector<uint8_t>& data) {
    if (serialFd_ < 0) return false;
    
    ssize_t written = ::write(serialFd_, data.data(), data.size());
    if (written < 0 || static_cast<size_t>(written) != data.size()) {
        return false;
    }
    
    // 等待数据发送完成
    tcdrain(serialFd_);
    return true;
}

Result<std::vector<uint8_t>, GatewayError> WaveshareRelayDriver::readData(size_t maxBytes) {
    if (serialFd_ < 0) {
        return Result<std::vector<uint8_t>, GatewayError>::err(
            GatewayError::ioError("Serial port not open"));
    }
    
    std::vector<uint8_t> buffer(maxBytes);
    size_t totalRead = 0;
    
    // 使用 select 进行超时读取
    fd_set readSet;
    struct timeval timeout;
    
    while (totalRead < maxBytes) {
        FD_ZERO(&readSet);
        FD_SET(serialFd_, &readSet);
        
        timeout.tv_sec = config_.responseTimeoutMs / 1000;
        timeout.tv_usec = (config_.responseTimeoutMs % 1000) * 1000;
        
        int ret = select(serialFd_ + 1, &readSet, nullptr, nullptr, &timeout);
        
        if (ret < 0) {
            return Result<std::vector<uint8_t>, GatewayError>::err(
                GatewayError::ioError("Select error"));
        } else if (ret == 0) {
            // 超时
            break;
        }
        
        ssize_t bytesRead = ::read(serialFd_, buffer.data() + totalRead, maxBytes - totalRead);
        if (bytesRead < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            return Result<std::vector<uint8_t>, GatewayError>::err(
                GatewayError::ioError("Read error"));
        } else if (bytesRead == 0) {
            break;
        }
        
        totalRead += bytesRead;
        
        // 如果读取到足够的数据（至少5字节），可以提前退出
        if (totalRead >= 5) {
            // 短暂等待看是否还有更多数据
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            
            // 检查是否有更多数据可读
            int bytesAvailable = 0;
            ioctl(serialFd_, FIONREAD, &bytesAvailable);
            if (bytesAvailable == 0) {
                break;
            }
        }
    }
    
    buffer.resize(totalRead);
    return Result<std::vector<uint8_t>, GatewayError>::ok(buffer);
}

void WaveshareRelayDriver::flushBuffers() {
    if (serialFd_ >= 0) {
        tcflush(serialFd_, TCIOFLUSH);
    }
}

// ==================== 继电器控制 ====================

Result<void, GatewayError> WaveshareRelayDriver::setSingleRelay(uint8_t channel, bool on) {
    if (channel >= config_.channelCount) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    // 功能码 0x05: 写单个线圈
    // 格式: [地址][05][线圈地址高][线圈地址低][数据高][数据低][CRC低][CRC高]
    // 线圈地址: 0x0000 + channel
    // 数据: 0xFF00=ON, 0x0000=OFF
    
    std::vector<uint8_t> data = {
        0x00, channel,              // 线圈地址 (高位, 低位)
        on ? static_cast<uint8_t>(0xFF) : static_cast<uint8_t>(0x00), 
        static_cast<uint8_t>(0x00)  // 数据
    };
    
    auto result = sendCommand(0x05, data);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    // 更新缓存
    if (channel < relayStates_.size()) {
        relayStates_[channel].isOn = on;
        relayStates_[channel].lastChangeTime = std::chrono::steady_clock::now();
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> WaveshareRelayDriver::setAllRelays(uint8_t states) {
    // 功能码 0x0F: 写多个线圈
    // 格式: [地址][0F][起始地址高][起始地址低][线圈数量高][线圈数量低][字节数][数据...][CRC]
    
    std::vector<uint8_t> data = {
        0x00, 0x00,                 // 起始地址
        0x00, config_.channelCount, // 线圈数量
        0x01,                       // 字节数
        states                      // 状态掩码
    };
    
    auto result = sendCommand(0x0F, data);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    // 更新缓存
    for (uint8_t i = 0; i < config_.channelCount && i < relayStates_.size(); ++i) {
        relayStates_[i].isOn = (states >> i) & 0x01;
        relayStates_[i].lastChangeTime = std::chrono::steady_clock::now();
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> WaveshareRelayDriver::openAll() {
    return setAllRelays(0xFF);
}

Result<void, GatewayError> WaveshareRelayDriver::closeAll() {
    return setAllRelays(0x00);
}

// ==================== ⭐ 闪开闪闭 (门禁核心) ====================

Result<void, GatewayError> WaveshareRelayDriver::flashOpen(uint8_t channel, uint16_t delayMs) {
    if (channel >= config_.channelCount) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    // 时间范围: 100ms - 25500ms (255 * 100ms)
    if (delayMs < 100) delayMs = 100;
    if (delayMs > 25500) delayMs = 25500;
    
    // 转换为 100ms 单位
    uint8_t delayUnits = static_cast<uint8_t>(delayMs / 100);
    
    // 功能码 0x10: 写多个保持寄存器 (闪开闪闭)
    // 寄存器地址: 0x0100 + channel (闪开)
    // 参考文档: https://www.waveshare.net/wiki/Modbus_RTU_Relay_(D)
    //
    // 格式: [地址][10][寄存器地址高][寄存器地址低][寄存器数量高][寄存器数量低][字节数][数据...][CRC]
    
    uint16_t regAddr = 0x0100 + channel;  // 闪开寄存器地址
    
    std::vector<uint8_t> data = {
        static_cast<uint8_t>(regAddr >> 8),   // 寄存器地址高
        static_cast<uint8_t>(regAddr & 0xFF), // 寄存器地址低
        0x00, 0x01,                           // 寄存器数量 (1个)
        0x02,                                 // 字节数 (2字节)
        0x00, delayUnits                      // 延时值 (高位, 低位)
    };
    
    auto result = sendCommand(0x10, data);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    // 更新缓存 (继电器会在延时后自动关闭)
    if (channel < relayStates_.size()) {
        relayStates_[channel].isOn = true;
        relayStates_[channel].lastChangeTime = std::chrono::steady_clock::now();
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> WaveshareRelayDriver::flashClose(uint8_t channel, uint16_t delayMs) {
    if (channel >= config_.channelCount) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    if (delayMs < 100) delayMs = 100;
    if (delayMs > 25500) delayMs = 25500;
    
    uint8_t delayUnits = static_cast<uint8_t>(delayMs / 100);
    
    // 闪闭寄存器地址: 0x0200 + channel
    uint16_t regAddr = 0x0200 + channel;
    
    std::vector<uint8_t> data = {
        static_cast<uint8_t>(regAddr >> 8),
        static_cast<uint8_t>(regAddr & 0xFF),
        0x00, 0x01,
        0x02,
        0x00, delayUnits
    };
    
    auto result = sendCommand(0x10, data);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    return Result<void, GatewayError>::ok();
}

// ==================== 状态读取 ====================

Result<std::vector<bool>, GatewayError> WaveshareRelayDriver::readRelayStates() {
    // 功能码 0x01: 读线圈状态
    // 格式: [地址][01][起始地址高][起始地址低][数量高][数量低][CRC]
    
    std::vector<uint8_t> data = {
        0x00, 0x00,                 // 起始地址
        0x00, config_.channelCount  // 数量
    };
    
    auto result = sendCommand(0x01, data);
    if (!result.is_ok()) {
        return Result<std::vector<bool>, GatewayError>::err(result.error());
    }
    
    auto& response = result.value();
    
    // 响应格式: [字节数][数据...]
    if (response.size() < 2) {
        return Result<std::vector<bool>, GatewayError>::err(
            GatewayError::protocolError("Modbus", "Invalid response length"));
    }
    
    uint8_t states = response[1];  // 跳过字节数
    std::vector<bool> relayStates(config_.channelCount);
    
    for (uint8_t i = 0; i < config_.channelCount; ++i) {
        relayStates[i] = (states >> i) & 0x01;
    }
    
    // 更新缓存
    for (uint8_t i = 0; i < config_.channelCount && i < relayStates_.size(); ++i) {
        relayStates_[i].isOn = relayStates[i];
    }
    
    return Result<std::vector<bool>, GatewayError>::ok(relayStates);
}

Result<bool, GatewayError> WaveshareRelayDriver::readSingleRelayState(uint8_t channel) {
    auto result = readRelayStates();
    if (!result.is_ok()) {
        return Result<bool, GatewayError>::err(result.error());
    }
    
    auto& states = result.value();
    if (channel >= states.size()) {
        return Result<bool, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    return Result<bool, GatewayError>::ok(states[channel]);
}

Result<std::vector<bool>, GatewayError> WaveshareRelayDriver::readDigitalInputs() {
    // 功能码 0x02: 读离散输入
    std::vector<uint8_t> data = {
        0x00, 0x00,                 // 起始地址
        0x00, config_.channelCount  // 数量
    };
    
    auto result = sendCommand(0x02, data);
    if (!result.is_ok()) {
        return Result<std::vector<bool>, GatewayError>::err(result.error());
    }
    
    auto& response = result.value();
    if (response.size() < 2) {
        return Result<std::vector<bool>, GatewayError>::err(
            GatewayError::protocolError("Modbus", "Invalid response length"));
    }
    
    uint8_t states = response[1];
    std::vector<bool> diStates(config_.channelCount);
    
    for (uint8_t i = 0; i < config_.channelCount; ++i) {
        diStates[i] = (states >> i) & 0x01;
    }
    
    return Result<std::vector<bool>, GatewayError>::ok(diStates);
}

// ==================== 设备配置 ====================

Result<void, GatewayError> WaveshareRelayDriver::setControlMode(uint8_t channel, RelayControlMode mode) {
    // 设置单继电器控制模式
    // 寄存器地址: 0x1000 + channel
    
    uint16_t regAddr = 0x1000 + channel;
    
    std::vector<uint8_t> data = {
        static_cast<uint8_t>(regAddr >> 8),
        static_cast<uint8_t>(regAddr & 0xFF),
        0x00, 0x01,
        0x02,
        0x00, static_cast<uint8_t>(mode)
    };
    
    auto result = sendCommand(0x10, data);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    return Result<void, GatewayError>::ok();
}

Result<std::string, GatewayError> WaveshareRelayDriver::readSoftwareVersion() {
    std::vector<uint8_t> data = {
        0x80, 0x00,     // 寄存器地址 (0x8000)
        0x00, 0x01
    };
    
    auto result = sendCommand(0x03, data);
    if (!result.is_ok()) {
        return Result<std::string, GatewayError>::err(result.error());
    }
    
    auto& response = result.value();
    if (response.size() < 3) {
        return Result<std::string, GatewayError>::err(
            GatewayError::protocolError("Modbus", "Invalid response"));
    }
    
    // 版本号: 0x00C8 = 200 = V2.00
    uint16_t version = (response[1] << 8) | response[2];
    
    std::ostringstream oss;
    oss << "V" << (version / 100) << "." << std::setfill('0') << std::setw(2) << (version % 100);
    
    return Result<std::string, GatewayError>::ok(oss.str());
}

// ==================== 私有方法 ====================

Result<std::vector<uint8_t>, GatewayError> WaveshareRelayDriver::sendCommand(
    uint8_t functionCode, 
    const std::vector<uint8_t>& data) {
    
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!connected_ || serialFd_ < 0) {
        return Result<std::vector<uint8_t>, GatewayError>::err(
            GatewayError::ioError("Not connected"));
    }
    
    // 构建请求帧
    std::vector<uint8_t> frame;
    frame.push_back(config_.deviceAddress);
    frame.push_back(functionCode);
    frame.insert(frame.end(), data.begin(), data.end());
    
    // 计算并添加 CRC
    uint16_t crc = calculateCRC16(frame.data(), frame.size());
    frame.push_back(crc & 0xFF);        // CRC 低字节
    frame.push_back((crc >> 8) & 0xFF); // CRC 高字节
    
    // 重试机制
    for (uint32_t retry = 0; retry <= config_.retryCount; ++retry) {
        // 清空接收缓冲区
        flushBuffers();
        
        // 发送请求
        if (!writeData(frame)) {
            if (retry < config_.retryCount) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }
            return Result<std::vector<uint8_t>, GatewayError>::err(
                GatewayError::ioError("Failed to send command"));
        }
        
        // 等待响应
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        
        // 读取响应
        auto readResult = readData(256);
        if (!readResult.is_ok()) {
            if (retry < config_.retryCount) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }
            return Result<std::vector<uint8_t>, GatewayError>::err(readResult.error());
        }
        
        auto response = readResult.value();
        size_t bytesRead = response.size();
        
        if (bytesRead < 5) {  // 最小响应: 地址 + 功能码 + 数据 + CRC(2)
            if (retry < config_.retryCount) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }
            return Result<std::vector<uint8_t>, GatewayError>::err(
                GatewayError::protocolError("Modbus", "Response too short"));
        }
        
        // 验证 CRC
        uint16_t receivedCrc = response[bytesRead - 2] | (response[bytesRead - 1] << 8);
        uint16_t calculatedCrc = calculateCRC16(response.data(), bytesRead - 2);
        
        if (receivedCrc != calculatedCrc) {
            if (retry < config_.retryCount) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }
            return Result<std::vector<uint8_t>, GatewayError>::err(
                GatewayError::protocolError("Modbus", "CRC error"));
        }
        
        // 检查异常响应
        if (response[1] & 0x80) {
            uint8_t exceptionCode = response[2];
            std::string errorMsg = "Modbus exception: ";
            switch (exceptionCode) {
                case 0x01: errorMsg += "Illegal function"; break;
                case 0x02: errorMsg += "Illegal data address"; break;
                case 0x03: errorMsg += "Illegal data value"; break;
                case 0x04: errorMsg += "Server device failure"; break;
                case 0x05: errorMsg += "Acknowledge"; break;
                case 0x06: errorMsg += "Server device busy"; break;
                default: errorMsg += "Unknown error " + std::to_string(exceptionCode); break;
            }
            return Result<std::vector<uint8_t>, GatewayError>::err(
                GatewayError::protocolError("Modbus", errorMsg));
        }
        
        // 提取数据部分 (去掉地址、功能码和CRC)
        std::vector<uint8_t> responseData(response.begin() + 2, response.end() - 2);
        
        return Result<std::vector<uint8_t>, GatewayError>::ok(responseData);
    }
    
    return Result<std::vector<uint8_t>, GatewayError>::err(
        GatewayError::timeoutError("Max retries exceeded"));
}

uint16_t WaveshareRelayDriver::calculateCRC16(const uint8_t* data, size_t length) {
    uint16_t crc = 0xFFFF;
    
    for (size_t i = 0; i < length; ++i) {
        crc = (crc >> 8) ^ CRC16_TABLE[(crc ^ data[i]) & 0xFF];
    }
    
    return crc;
}

uint8_t WaveshareRelayDriver::baudRateToCode(uint32_t baudRate) {
    switch (baudRate) {
        case 4800:   return 0x00;
        case 9600:   return 0x01;
        case 19200:  return 0x02;
        case 38400:  return 0x03;
        case 57600:  return 0x04;
        case 115200: return 0x05;
        default:     return 0xFF;
    }
}

// ==================== WaveshareDoorController ====================

WaveshareDoorController::WaveshareDoorController() 
    : running_(false) {
}

WaveshareDoorController::~WaveshareDoorController() {
    stop();
}

Result<void, GatewayError> WaveshareDoorController::initialize(const Config& config) {
    config_ = config;
    
    driver_ = std::make_unique<WaveshareRelayDriver>();
    auto result = driver_->initialize(config.relay);
    if (!result.is_ok()) {
        return result;
    }
    
    lastUnlockTimes_.resize(config.relay.channelCount);
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> WaveshareDoorController::start() {
    if (running_) {
        return Result<void, GatewayError>::ok();
    }
    
    auto result = driver_->connect();
    if (!result.is_ok()) {
        return result;
    }
    
    // 确保所有继电器处于普通控制模式
    for (uint8_t i = 0; i < config_.relay.channelCount; ++i) {
        driver_->setControlMode(i, RelayControlMode::Normal);
    }
    
    running_ = true;
    return Result<void, GatewayError>::ok();
}

void WaveshareDoorController::stop() {
    if (!running_) return;
    
    running_ = false;
    
    if (driver_) {
        driver_->disconnect();
    }
}

Result<void, GatewayError> WaveshareDoorController::unlock(uint8_t channel, uint16_t durationMs) {
    if (!running_) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Controller not running"));
    }
    
    if (!canUnlock(channel)) {
        std::string msg = "Channel " + std::to_string(channel) + " in cooldown";
        if (unlockCallback_) {
            unlockCallback_(channel, false, msg);
        }
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("DoorAccess", msg));
    }
    
    uint16_t duration = (durationMs > 0) ? durationMs : config_.unlockDurationMs;
    
    Result<void, GatewayError> result = Result<void, GatewayError>::ok();
    
    if (config_.useHardwareTimer) {
        // ⭐ 使用硬件闪开功能 - 推荐！
        // 硬件自动定时关闭，即使软件崩溃也能恢复
        result = driver_->flashOpen(channel, duration);
    } else {
        // 软件控制 (不推荐)
        result = driver_->setSingleRelay(channel, true);
    }
    
    if (result.is_ok()) {
        updateLastUnlockTime(channel);
        if (unlockCallback_) {
            unlockCallback_(channel, true, "Unlock success");
        }
    } else {
        if (unlockCallback_) {
            unlockCallback_(channel, false, result.error().message());
        }
    }
    
    return result;
}

Result<void, GatewayError> WaveshareDoorController::emergencyUnlockAll() {
    // 消防紧急开锁 - 直接打开所有继电器
    return driver_->openAll();
}

Result<void, GatewayError> WaveshareDoorController::emergencyLockAll() {
    return driver_->closeAll();
}

Result<bool, GatewayError> WaveshareDoorController::isDoorOpen(uint8_t channel) {
    // 通过 DI 输入读取门磁状态
    auto result = driver_->readDigitalInputs();
    if (!result.is_ok()) {
        return Result<bool, GatewayError>::err(result.error());
    }
    
    auto& states = result.value();
    if (channel >= states.size()) {
        return Result<bool, GatewayError>::err(
            GatewayError::configError("Invalid channel"));
    }
    
    return Result<bool, GatewayError>::ok(states[channel]);
}

void WaveshareDoorController::setUnlockCallback(UnlockCallback callback) {
    unlockCallback_ = std::move(callback);
}

void WaveshareDoorController::setDoorInputCallback(DoorInputCallback callback) {
    doorInputCallback_ = std::move(callback);
}

bool WaveshareDoorController::canUnlock(uint8_t channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (channel >= lastUnlockTimes_.size()) {
        return false;
    }
    
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        now - lastUnlockTimes_[channel]).count();
    
    return elapsed >= config_.cooldownMs;
}

void WaveshareDoorController::updateLastUnlockTime(uint8_t channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (channel < lastUnlockTimes_.size()) {
        lastUnlockTimes_[channel] = std::chrono::steady_clock::now();
    }
}

} // namespace gateway

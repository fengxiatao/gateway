#include "gateway/serial/serial_port.hpp"

#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <errno.h>
#include <cstring>
#include <algorithm>

namespace gateway {

LinuxSerialPort::LinuxSerialPort() = default;

LinuxSerialPort::~LinuxSerialPort() {
    close();
}

LinuxSerialPort::LinuxSerialPort(LinuxSerialPort&& other) noexcept
    : fd_(other.fd_)
    , config_(std::move(other.config_))
    , status_(other.status_)
    , lastError_(std::move(other.lastError_))
{
    other.fd_ = -1;
    other.status_ = SerialPortStatus::Closed;
}

LinuxSerialPort& LinuxSerialPort::operator=(LinuxSerialPort&& other) noexcept {
    if (this != &other) {
        close();
        fd_ = other.fd_;
        config_ = std::move(other.config_);
        status_ = other.status_;
        lastError_ = std::move(other.lastError_);
        other.fd_ = -1;
        other.status_ = SerialPortStatus::Closed;
    }
    return *this;
}

Result<void, GatewayError> LinuxSerialPort::open(const SerialConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (fd_ >= 0) {
        return Result<void, GatewayError>::err(
            GatewayError::ioError("Serial port already open"));
    }
    
    // 打开串口
    fd_ = ::open(config.port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd_ < 0) {
        lastError_ = std::string("Failed to open ") + config.port + ": " + strerror(errno);
        status_ = SerialPortStatus::Error;
        return Result<void, GatewayError>::err(
            GatewayError::ioError(lastError_));
    }
    
    // 获取当前配置
    struct termios tty;
    if (tcgetattr(fd_, &tty) != 0) {
        lastError_ = std::string("tcgetattr failed: ") + strerror(errno);
        ::close(fd_);
        fd_ = -1;
        status_ = SerialPortStatus::Error;
        return Result<void, GatewayError>::err(
            GatewayError::ioError(lastError_));
    }
    
    // 设置为原始模式
    cfmakeraw(&tty);
    
    // 设置波特率
    if (!setBaudRate(fd_, config.baudRate)) {
        ::close(fd_);
        fd_ = -1;
        status_ = SerialPortStatus::Error;
        return Result<void, GatewayError>::err(
            GatewayError::ioError(lastError_));
    }
    
    // 设置数据格式
    if (!setDataFormat(fd_, config.dataBits, config.stopBits, config.parity)) {
        ::close(fd_);
        fd_ = -1;
        status_ = SerialPortStatus::Error;
        return Result<void, GatewayError>::err(
            GatewayError::ioError(lastError_));
    }
    
    // 重新获取配置并设置其他参数
    tcgetattr(fd_, &tty);
    
    // 控制模式标志
    tty.c_cflag |= (CLOCAL | CREAD);  // 启用接收器，忽略调制解调器状态
    
    // 流控制
    if (config.flowControl) {
        tty.c_cflag |= CRTSCTS;       // 启用硬件流控
    } else {
        tty.c_cflag &= ~CRTSCTS;      // 禁用硬件流控
    }
    
    // 输入模式标志
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);  // 禁用软件流控
    tty.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);
    
    // 输出模式标志
    tty.c_oflag &= ~OPOST;            // 禁用输出处理
    
    // 本地模式标志
    tty.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    
    // 设置读取超时
    tty.c_cc[VMIN] = 0;               // 非阻塞读取
    tty.c_cc[VTIME] = 1;              // 100ms 超时单位
    
    // 应用配置
    if (tcsetattr(fd_, TCSANOW, &tty) != 0) {
        lastError_ = std::string("tcsetattr failed: ") + strerror(errno);
        ::close(fd_);
        fd_ = -1;
        status_ = SerialPortStatus::Error;
        return Result<void, GatewayError>::err(
            GatewayError::ioError(lastError_));
    }
    
    // 清空缓冲区
    tcflush(fd_, TCIOFLUSH);
    
    config_ = config;
    status_ = SerialPortStatus::Open;
    lastError_.clear();
    
    return Result<void, GatewayError>::ok();
}

void LinuxSerialPort::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (fd_ >= 0) {
        tcflush(fd_, TCIOFLUSH);
        ::close(fd_);
        fd_ = -1;
    }
    status_ = SerialPortStatus::Closed;
}

bool LinuxSerialPort::isOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return fd_ >= 0 && status_ == SerialPortStatus::Open;
}

SerialPortStatus LinuxSerialPort::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

Result<size_t, GatewayError> LinuxSerialPort::write(const std::vector<uint8_t>& data) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (fd_ < 0) {
        return Result<size_t, GatewayError>::err(
            GatewayError::ioError("Serial port not open"));
    }
    
    if (data.empty()) {
        return Result<size_t, GatewayError>::ok(0);
    }
    
    ssize_t bytesWritten = ::write(fd_, data.data(), data.size());
    if (bytesWritten < 0) {
        lastError_ = std::string("Write failed: ") + strerror(errno);
        return Result<size_t, GatewayError>::err(
            GatewayError::ioError(lastError_));
    }
    
    // 等待数据发送完成
    tcdrain(fd_);
    
    return Result<size_t, GatewayError>::ok(static_cast<size_t>(bytesWritten));
}

Result<std::vector<uint8_t>, GatewayError> LinuxSerialPort::read(size_t maxBytes, uint32_t timeoutMs) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (fd_ < 0) {
        return Result<std::vector<uint8_t>, GatewayError>::err(
            GatewayError::ioError("Serial port not open"));
    }
    
    std::vector<uint8_t> buffer(maxBytes);
    size_t totalRead = 0;
    
    auto startTime = std::chrono::steady_clock::now();
    auto timeout = std::chrono::milliseconds(timeoutMs);
    
    while (totalRead < maxBytes) {
        // 检查超时
        auto elapsed = std::chrono::steady_clock::now() - startTime;
        if (elapsed >= timeout) {
            break;
        }
        
        // 使用 select 等待数据
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(fd_, &readSet);
        
        auto remaining = std::chrono::duration_cast<std::chrono::microseconds>(timeout - elapsed);
        struct timeval tv;
        tv.tv_sec = remaining.count() / 1000000;
        tv.tv_usec = remaining.count() % 1000000;
        
        int selectResult = select(fd_ + 1, &readSet, nullptr, nullptr, &tv);
        if (selectResult < 0) {
            if (errno == EINTR) continue;
            lastError_ = std::string("Select failed: ") + strerror(errno);
            return Result<std::vector<uint8_t>, GatewayError>::err(
                GatewayError::ioError(lastError_));
        }
        
        if (selectResult == 0) {
            // 超时
            break;
        }
        
        // 读取数据
        ssize_t bytesRead = ::read(fd_, buffer.data() + totalRead, maxBytes - totalRead);
        if (bytesRead < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            lastError_ = std::string("Read failed: ") + strerror(errno);
            return Result<std::vector<uint8_t>, GatewayError>::err(
                GatewayError::ioError(lastError_));
        }
        
        if (bytesRead == 0) {
            break;
        }
        
        totalRead += static_cast<size_t>(bytesRead);
    }
    
    buffer.resize(totalRead);
    return Result<std::vector<uint8_t>, GatewayError>::ok(std::move(buffer));
}

Result<std::vector<uint8_t>, GatewayError> LinuxSerialPort::transaction(
    const std::vector<uint8_t>& request,
    size_t expectedBytes,
    uint32_t timeoutMs) {
    
    // 清空接收缓冲区
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (fd_ >= 0) {
            tcflush(fd_, TCIFLUSH);
        }
    }
    
    // 发送请求
    auto writeResult = write(request);
    if (!writeResult.is_ok()) {
        return Result<std::vector<uint8_t>, GatewayError>::err(writeResult.error());
    }
    
    // 读取响应
    return read(expectedBytes, timeoutMs);
}

void LinuxSerialPort::flushInput() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (fd_ >= 0) {
        tcflush(fd_, TCIFLUSH);
    }
}

void LinuxSerialPort::flushOutput() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (fd_ >= 0) {
        tcflush(fd_, TCOFLUSH);
    }
}

std::string LinuxSerialPort::lastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

bool LinuxSerialPort::setBaudRate(int fd, uint32_t baudRate) {
    struct termios tty;
    if (tcgetattr(fd, &tty) != 0) {
        lastError_ = std::string("tcgetattr failed: ") + strerror(errno);
        return false;
    }
    
    speed_t speed;
    switch (baudRate) {
        case 300:    speed = B300;    break;
        case 600:    speed = B600;    break;
        case 1200:   speed = B1200;   break;
        case 2400:   speed = B2400;   break;
        case 4800:   speed = B4800;   break;
        case 9600:   speed = B9600;   break;
        case 19200:  speed = B19200;  break;
        case 38400:  speed = B38400;  break;
        case 57600:  speed = B57600;  break;
        case 115200: speed = B115200; break;
        case 230400: speed = B230400; break;
        case 460800: speed = B460800; break;
        case 500000: speed = B500000; break;
        case 576000: speed = B576000; break;
        case 921600: speed = B921600; break;
        default:
            lastError_ = "Unsupported baud rate: " + std::to_string(baudRate);
            return false;
    }
    
    cfsetispeed(&tty, speed);
    cfsetospeed(&tty, speed);
    
    if (tcsetattr(fd, TCSANOW, &tty) != 0) {
        lastError_ = std::string("tcsetattr failed: ") + strerror(errno);
        return false;
    }
    
    return true;
}

bool LinuxSerialPort::setDataFormat(int fd, uint8_t dataBits, uint8_t stopBits, Parity parity) {
    struct termios tty;
    if (tcgetattr(fd, &tty) != 0) {
        lastError_ = std::string("tcgetattr failed: ") + strerror(errno);
        return false;
    }
    
    // 清除数据位设置
    tty.c_cflag &= ~CSIZE;
    
    // 设置数据位
    switch (dataBits) {
        case 5: tty.c_cflag |= CS5; break;
        case 6: tty.c_cflag |= CS6; break;
        case 7: tty.c_cflag |= CS7; break;
        case 8: tty.c_cflag |= CS8; break;
        default:
            lastError_ = "Unsupported data bits: " + std::to_string(dataBits);
            return false;
    }
    
    // 设置停止位
    if (stopBits == 2) {
        tty.c_cflag |= CSTOPB;
    } else {
        tty.c_cflag &= ~CSTOPB;
    }
    
    // 设置校验位
    switch (parity) {
        case Parity::None:
            tty.c_cflag &= ~PARENB;
            tty.c_cflag &= ~PARODD;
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
    
    if (tcsetattr(fd, TCSANOW, &tty) != 0) {
        lastError_ = std::string("tcsetattr failed: ") + strerror(errno);
        return false;
    }
    
    return true;
}

std::unique_ptr<ISerialPort> createSerialPort() {
    return std::make_unique<LinuxSerialPort>();
}

} // namespace gateway

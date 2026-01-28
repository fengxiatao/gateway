#include "gateway/model/protocol_config.hpp"
#include <iostream>
#include <iomanip>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <cstring>
#include <chrono>
#include <thread>
#include <vector>
#include <string>
#include <getopt.h>

using namespace gateway;

// 默认RS485端口
static const std::vector<std::string> DEFAULT_PORTS = {
    "/dev/ttyS7",  // 485-1
    "/dev/ttyS8",  // 485-2
    "/dev/ttyS9",  // 485-3
    "/dev/ttyS5"   // 485-4
};

// 配置串口
bool configurePort(int fd, uint32_t baudRate) {
    struct termios tty;
    if (tcgetattr(fd, &tty) != 0) {
        return false;
    }
    
    speed_t speed;
    switch (baudRate) {
        case 9600:   speed = B9600; break;
        case 19200:  speed = B19200; break;
        case 38400:  speed = B38400; break;
        case 115200: speed = B115200; break;
        default:     speed = B9600; break;
    }
    
    cfsetispeed(&tty, speed);
    cfsetospeed(&tty, speed);
    
    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8;           // 8位数据
    tty.c_cflag &= ~PARENB;       // 无校验
    tty.c_cflag &= ~CSTOPB;       // 1位停止位
    tty.c_cflag |= CREAD | CLOCAL;
    
    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_oflag &= ~OPOST;
    
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 1;  // 100ms超时
    
    if (tcsetattr(fd, TCSANOW, &tty) != 0) {
        return false;
    }
    
    tcflush(fd, TCIOFLUSH);
    return true;
}

// 打印十六进制数据
void printHex(const char* prefix, const uint8_t* data, size_t len) {
    std::cout << prefix;
    for (size_t i = 0; i < len; i++) {
        std::cout << std::hex << std::setw(2) << std::setfill('0') 
                  << static_cast<int>(data[i]) << " ";
    }
    std::cout << std::dec << std::endl;
}

// 发送数据并监听响应
void sendAndListen(const std::string& port, const std::vector<uint8_t>& sendData, 
                   uint32_t baudRate, uint32_t timeoutMs) {
    std::cout << "\n=== 端口: " << port << " ===" << std::endl;
    
    int fd = open(port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        std::cerr << "  打开端口失败: " << strerror(errno) << std::endl;
        return;
    }
    
    if (!configurePort(fd, baudRate)) {
        std::cerr << "  配置端口失败" << std::endl;
        close(fd);
        return;
    }
    
    std::cout << "  波特率: " << baudRate << std::endl;
    
    // 发送数据
    printHex("  发送数据: ", sendData.data(), sendData.size());
    
    ssize_t written = write(fd, sendData.data(), sendData.size());
    if (written != static_cast<ssize_t>(sendData.size())) {
        std::cerr << "  发送失败: " << strerror(errno) << std::endl;
        close(fd);
        return;
    }
    tcdrain(fd);  // 等待发送完成
    
    std::cout << "  已发送 " << written << " 字节，等待响应..." << std::endl;
    
    // 监听响应
    uint8_t buffer[256];
    size_t totalRead = 0;
    auto startTime = std::chrono::steady_clock::now();
    
    while (true) {
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime);
        
        if (elapsed.count() > timeoutMs) {
            break;
        }
        
        ssize_t bytesRead = read(fd, buffer + totalRead, sizeof(buffer) - totalRead);
        if (bytesRead > 0) {
            totalRead += bytesRead;
            std::cout << "  收到 " << bytesRead << " 字节" << std::endl;
        }
        
        usleep(10000);  // 10ms
    }
    
    if (totalRead > 0) {
        printHex("  接收数据: ", buffer, totalRead);
        std::cout << "  总共收到 " << totalRead << " 字节" << std::endl;
    } else {
        std::cout << "  超时，未收到响应" << std::endl;
    }
    
    close(fd);
}

void printUsage(const char* prog) {
    std::cout << "用法: " << prog << " [选项]" << std::endl;
    std::cout << "选项:" << std::endl;
    std::cout << "  -p, --port <端口>     指定端口 (如 /dev/ttyS7)" << std::endl;
    std::cout << "  -b, --baud <波特率>   波特率 (默认 9600)" << std::endl;
    std::cout << "  -d, --data <hex>      发送的十六进制数据 (如 01030000000185DB)" << std::endl;
    std::cout << "  -t, --timeout <ms>    超时时间 (默认 3000ms)" << std::endl;
    std::cout << "  -a, --all             测试所有默认端口" << std::endl;
    std::cout << "  -m, --modbus <id>     发送Modbus读寄存器请求到指定从站" << std::endl;
    std::cout << "  -h, --help            显示帮助" << std::endl;
    std::cout << std::endl;
    std::cout << "示例:" << std::endl;
    std::cout << "  " << prog << " -p /dev/ttyS7 -d 01030000000185DB" << std::endl;
    std::cout << "  " << prog << " -p /dev/ttyS7 -m 1" << std::endl;
    std::cout << "  " << prog << " -a -m 1" << std::endl;
}

// 解析十六进制字符串
std::vector<uint8_t> parseHex(const std::string& hex) {
    std::vector<uint8_t> data;
    for (size_t i = 0; i + 1 < hex.length(); i += 2) {
        uint8_t byte = std::stoi(hex.substr(i, 2), nullptr, 16);
        data.push_back(byte);
    }
    return data;
}

// 计算Modbus CRC16
uint16_t calcCRC16(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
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

// 构造Modbus读保持寄存器请求
std::vector<uint8_t> buildModbusRequest(uint8_t slaveId) {
    std::vector<uint8_t> request = {
        slaveId,    // 从站地址
        0x03,       // 功能码：读保持寄存器
        0x00, 0x00, // 起始地址
        0x00, 0x01  // 寄存器数量
    };
    
    uint16_t crc = calcCRC16(request.data(), request.size());
    request.push_back(crc & 0xFF);
    request.push_back((crc >> 8) & 0xFF);
    
    return request;
}

int main(int argc, char* argv[]) {
    std::string port;
    uint32_t baudRate = 9600;
    uint32_t timeoutMs = 3000;
    std::vector<uint8_t> sendData;
    bool testAll = false;
    int modbusSlaveId = -1;
    
    static struct option longOpts[] = {
        {"port",    required_argument, 0, 'p'},
        {"baud",    required_argument, 0, 'b'},
        {"data",    required_argument, 0, 'd'},
        {"timeout", required_argument, 0, 't'},
        {"all",     no_argument,       0, 'a'},
        {"modbus",  required_argument, 0, 'm'},
        {"help",    no_argument,       0, 'h'},
        {0, 0, 0, 0}
    };
    
    int opt;
    while ((opt = getopt_long(argc, argv, "p:b:d:t:am:h", longOpts, nullptr)) != -1) {
        switch (opt) {
            case 'p': port = optarg; break;
            case 'b': baudRate = std::stoul(optarg); break;
            case 'd': sendData = parseHex(optarg); break;
            case 't': timeoutMs = std::stoul(optarg); break;
            case 'a': testAll = true; break;
            case 'm': modbusSlaveId = std::stoi(optarg); break;
            case 'h':
            default:
                printUsage(argv[0]);
                return 0;
        }
    }
    
    // 如果指定了Modbus从站ID，构造Modbus请求
    if (modbusSlaveId >= 0) {
        sendData = buildModbusRequest(static_cast<uint8_t>(modbusSlaveId));
    }
    
    // 如果没有指定数据，使用默认测试数据
    if (sendData.empty()) {
        sendData = {0x01, 0x02, 0x03, 0x04, 0x05};
    }
    
    std::cout << "=== RS485 端口发送/接收测试 ===" << std::endl;
    
    if (testAll) {
        // 测试所有默认端口
        for (const auto& p : DEFAULT_PORTS) {
            sendAndListen(p, sendData, baudRate, timeoutMs);
        }
    } else if (!port.empty()) {
        // 测试指定端口
        sendAndListen(port, sendData, baudRate, timeoutMs);
    } else {
        std::cout << "请指定端口 (-p) 或使用 -a 测试所有端口" << std::endl;
        printUsage(argv[0]);
        return 1;
    }
    
    return 0;
}
/**
 * RS485 双端口对接测试
 * 将两个485端口的A-A、B-B对接，一个发送一个接收
 */
#include <iostream>
#include <iomanip>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <cstring>
#include <thread>
#include <chrono>
#include <atomic>

std::atomic<bool> running{true};

bool configurePort(int fd, uint32_t baudRate) {
    struct termios tty;
    if (tcgetattr(fd, &tty) != 0) return false;
    
    speed_t speed = B9600;
    if (baudRate == 115200) speed = B115200;
    else if (baudRate == 38400) speed = B38400;
    else if (baudRate == 19200) speed = B19200;
    
    cfsetispeed(&tty, speed);
    cfsetospeed(&tty, speed);
    
    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8 | CREAD | CLOCAL;
    tty.c_cflag &= ~(PARENB | CSTOPB);
    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_oflag &= ~OPOST;
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 1;
    
    tcsetattr(fd, TCSANOW, &tty);
    tcflush(fd, TCIOFLUSH);
    return true;
}

void printHex(const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        std::cout << std::hex << std::setw(2) << std::setfill('0') 
                  << static_cast<int>(data[i]) << " ";
    }
    std::cout << std::dec;
}

// 接收线程
void receiveThread(int fd, const std::string& portName) {
    uint8_t buffer[256];
    while (running) {
        ssize_t n = read(fd, buffer, sizeof(buffer));
        if (n > 0) {
            std::cout << "[" << portName << " 收到] ";
            printHex(buffer, n);
            std::cout << std::endl;
        }
        usleep(10000);
    }
}

int main(int argc, char* argv[]) {
    std::string sendPort = "/dev/ttyS7";
    std::string recvPort = "/dev/ttyS8";
    uint32_t baudRate = 9600;
    
    if (argc >= 3) {
        sendPort = argv[1];
        recvPort = argv[2];
    }
    if (argc >= 4) {
        baudRate = std::stoul(argv[3]);
    }
    
    std::cout << "=== RS485 双端口对接测试 ===" << std::endl;
    std::cout << "发送端口: " << sendPort << std::endl;
    std::cout << "接收端口: " << recvPort << std::endl;
    std::cout << "波特率: " << baudRate << std::endl;
    std::cout << "请确保两个端口的 A-A, B-B 已对接" << std::endl;
    std::cout << std::endl;
    
    int fdSend = open(sendPort.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    int fdRecv = open(recvPort.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    
    if (fdSend < 0) {
        std::cerr << "打开发送端口失败: " << strerror(errno) << std::endl;
        return 1;
    }
    if (fdRecv < 0) {
        std::cerr << "打开接收端口失败: " << strerror(errno) << std::endl;
        close(fdSend);
        return 1;
    }
    
    configurePort(fdSend, baudRate);
    configurePort(fdRecv, baudRate);
    
    // 启动接收线程
    std::thread recvThread(receiveThread, fdRecv, recvPort);
    
    // 发送测试数据
    uint8_t testData[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0xAA, 0xBB, 0xCC};
    
    for (int i = 0; i < 3; i++) {
        std::cout << "[" << sendPort << " 发送] ";
        printHex(testData, sizeof(testData));
        std::cout << std::endl;
        
        write(fdSend, testData, sizeof(testData));
        tcdrain(fdSend);
        
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        testData[0]++;  // 改变数据
    }
    
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    running = false;
    recvThread.join();
    
    close(fdSend);
    close(fdRecv);
    
    std::cout << "\n测试完成" << std::endl;
    return 0;
}

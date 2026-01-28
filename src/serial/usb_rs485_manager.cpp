#include "gateway/serial/usb_rs485_manager.hpp"

#include <dirent.h>
#include <unistd.h>
#include <sys/inotify.h>
#include <poll.h>

#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstring>
#include <regex>

namespace gateway {

UsbRs485Manager::UsbRs485Manager(bool enableHotplug)
    : enableHotplug_(enableHotplug)
{
    // 初始扫描
    discoverPorts();
}

UsbRs485Manager::~UsbRs485Manager() {
    stopHotplugMonitor();
    closeAllPorts();
}

std::vector<UsbRs485PortInfo> UsbRs485Manager::discoverPorts() {
    std::lock_guard<std::mutex> lock(portMutex_);
    
    // 获取所有 ttyUSB 设备
    auto devices = listTtyUsbDevices();
    
    // 记录之前的端口列表
    auto previousPorts = knownPorts_;
    knownPorts_.clear();
    
    for (const auto& device : devices) {
        auto info = readUsbDeviceInfo(device);
        if (info) {
            knownPorts_[device] = *info;
            
            // 检查是否是新添加的端口
            if (previousPorts.find(device) == previousPorts.end()) {
                notifyPortEvent(PortEventType::Added, *info);
            }
        }
    }
    
    // 检查移除的端口
    for (const auto& [path, info] : previousPorts) {
        if (knownPorts_.find(path) == knownPorts_.end()) {
            notifyPortEvent(PortEventType::Removed, info);
        }
    }
    
    // 转换为向量返回
    std::vector<UsbRs485PortInfo> result;
    result.reserve(knownPorts_.size());
    for (const auto& [_, info] : knownPorts_) {
        result.push_back(info);
    }
    
    // 按端口路径排序
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return a.devicePath < b.devicePath;
    });
    
    return result;
}

std::vector<UsbRs485PortInfo> UsbRs485Manager::getAllPorts() const {
    std::lock_guard<std::mutex> lock(portMutex_);
    
    std::vector<UsbRs485PortInfo> result;
    result.reserve(knownPorts_.size());
    for (const auto& [_, info] : knownPorts_) {
        result.push_back(info);
    }
    
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return a.devicePath < b.devicePath;
    });
    
    return result;
}

std::optional<UsbRs485PortInfo> UsbRs485Manager::getPortInfo(const std::string& devicePath) const {
    std::lock_guard<std::mutex> lock(portMutex_);
    
    auto it = knownPorts_.find(devicePath);
    if (it != knownPorts_.end()) {
        return it->second;
    }
    return std::nullopt;
}

size_t UsbRs485Manager::portCount() const {
    std::lock_guard<std::mutex> lock(portMutex_);
    return knownPorts_.size();
}

Result<std::shared_ptr<ISerialPort>, GatewayError> UsbRs485Manager::openPort(
    const std::string& devicePath,
    const SerialConfig& config) {
    
    std::lock_guard<std::mutex> lock(portMutex_);
    
    // 检查端口是否已打开
    auto it = openPorts_.find(devicePath);
    if (it != openPorts_.end() && it->second->isOpen()) {
        return Result<std::shared_ptr<ISerialPort>, GatewayError>::ok(it->second);
    }
    
    // 创建新的串口实例
    auto port = createSerialPort();
    
    // 设置完整配置
    SerialConfig fullConfig = config;
    fullConfig.port = devicePath;
    
    // 打开串口
    auto result = port->open(fullConfig);
    if (!result.is_ok()) {
        return Result<std::shared_ptr<ISerialPort>, GatewayError>::err(result.error());
    }
    
    // 存储并返回
    auto sharedPort = std::shared_ptr<ISerialPort>(std::move(port));
    openPorts_[devicePath] = sharedPort;
    
    // 更新端口状态
    auto portIt = knownPorts_.find(devicePath);
    if (portIt != knownPorts_.end()) {
        portIt->second.isConnected = true;
    }
    
    return Result<std::shared_ptr<ISerialPort>, GatewayError>::ok(sharedPort);
}

void UsbRs485Manager::closePort(const std::string& devicePath) {
    std::lock_guard<std::mutex> lock(portMutex_);
    
    auto it = openPorts_.find(devicePath);
    if (it != openPorts_.end()) {
        it->second->close();
        openPorts_.erase(it);
        
        // 更新端口状态
        auto portIt = knownPorts_.find(devicePath);
        if (portIt != knownPorts_.end()) {
            portIt->second.isConnected = false;
        }
    }
}

void UsbRs485Manager::closeAllPorts() {
    std::lock_guard<std::mutex> lock(portMutex_);
    
    for (auto& [path, port] : openPorts_) {
        port->close();
        
        auto portIt = knownPorts_.find(path);
        if (portIt != knownPorts_.end()) {
            portIt->second.isConnected = false;
        }
    }
    openPorts_.clear();
}

std::shared_ptr<ISerialPort> UsbRs485Manager::getPort(const std::string& devicePath) {
    std::lock_guard<std::mutex> lock(portMutex_);
    
    auto it = openPorts_.find(devicePath);
    if (it != openPorts_.end()) {
        return it->second;
    }
    return nullptr;
}

bool UsbRs485Manager::isPortOpen(const std::string& devicePath) const {
    std::lock_guard<std::mutex> lock(portMutex_);
    
    auto it = openPorts_.find(devicePath);
    return it != openPorts_.end() && it->second->isOpen();
}

size_t UsbRs485Manager::openPortCount() const {
    std::lock_guard<std::mutex> lock(portMutex_);
    return openPorts_.size();
}

void UsbRs485Manager::mapDeviceToPort(const std::string& deviceId, const std::string& devicePath) {
    std::lock_guard<std::mutex> lock(mappingMutex_);
    devicePortMapping_[deviceId] = devicePath;
}

void UsbRs485Manager::unmapDevice(const std::string& deviceId) {
    std::lock_guard<std::mutex> lock(mappingMutex_);
    devicePortMapping_.erase(deviceId);
}

std::optional<std::string> UsbRs485Manager::getDevicePort(const std::string& deviceId) const {
    std::lock_guard<std::mutex> lock(mappingMutex_);
    
    auto it = devicePortMapping_.find(deviceId);
    if (it != devicePortMapping_.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::shared_ptr<ISerialPort> UsbRs485Manager::getDeviceSerialPort(const std::string& deviceId) {
    auto portPath = getDevicePort(deviceId);
    if (!portPath) {
        return nullptr;
    }
    return getPort(*portPath);
}

Result<void, GatewayError> UsbRs485Manager::startHotplugMonitor() {
    if (hotplugRunning_) {
        return Result<void, GatewayError>::ok();
    }
    
    // 创建 inotify 实例
    inotifyFd_ = inotify_init1(IN_NONBLOCK);
    if (inotifyFd_ < 0) {
        return Result<void, GatewayError>::err(
            GatewayError::ioError(std::string("Failed to create inotify: ") + strerror(errno)));
    }
    
    // 监控 /dev 目录
    int wd = inotify_add_watch(inotifyFd_, "/dev", IN_CREATE | IN_DELETE);
    if (wd < 0) {
        close(inotifyFd_);
        inotifyFd_ = -1;
        return Result<void, GatewayError>::err(
            GatewayError::ioError(std::string("Failed to add inotify watch: ") + strerror(errno)));
    }
    
    hotplugRunning_ = true;
    hotplugThread_ = std::thread(&UsbRs485Manager::hotplugMonitorThread, this);
    
    return Result<void, GatewayError>::ok();
}

void UsbRs485Manager::stopHotplugMonitor() {
    if (!hotplugRunning_) {
        return;
    }
    
    hotplugRunning_ = false;
    
    if (inotifyFd_ >= 0) {
        close(inotifyFd_);
        inotifyFd_ = -1;
    }
    
    if (hotplugThread_.joinable()) {
        hotplugThread_.join();
    }
}

bool UsbRs485Manager::isHotplugMonitorRunning() const {
    return hotplugRunning_;
}

uint64_t UsbRs485Manager::subscribePortEvent(PortEventCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    uint64_t id = nextCallbackId_++;
    eventCallbacks_[id] = std::move(callback);
    return id;
}

void UsbRs485Manager::unsubscribePortEvent(uint64_t subscriptionId) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    eventCallbacks_.erase(subscriptionId);
}

std::vector<std::string> UsbRs485Manager::listTtyUsbDevices() {
    std::vector<std::string> devices;
    
    DIR* dir = opendir("/dev");
    if (dir == nullptr) {
        return devices;
    }
    
    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        std::string name = entry->d_name;
        // 匹配 ttyUSB* 或 ttyACM* 设备
        if (name.find("ttyUSB") == 0 || name.find("ttyACM") == 0) {
            devices.push_back("/dev/" + name);
        }
    }
    
    closedir(dir);
    
    // 排序以获得一致的顺序
    std::sort(devices.begin(), devices.end());
    
    return devices;
}

std::optional<UsbRs485PortInfo> UsbRs485Manager::readUsbDeviceInfo(const std::string& devicePath) {
    UsbRs485PortInfo info;
    info.devicePath = devicePath;
    
    // 提取设备名 (如 ttyUSB0)
    size_t lastSlash = devicePath.rfind('/');
    std::string deviceName = (lastSlash != std::string::npos) ? 
                             devicePath.substr(lastSlash + 1) : devicePath;
    
    // 尝试读取 /sys/class/tty/ttyUSB0/device 的符号链接
    std::string sysPath = "/sys/class/tty/" + deviceName + "/device";
    
    char linkBuf[512];
    ssize_t linkLen = readlink(sysPath.c_str(), linkBuf, sizeof(linkBuf) - 1);
    if (linkLen > 0) {
        linkBuf[linkLen] = '\0';
        info.usbPath = linkBuf;
        
        // 从路径中提取端口索引
        // 例如: ../../devices/pci0000:00/0000:00:14.0/usb1/1-1/1-1.3/1-1.3:1.0/ttyUSB0
        std::regex portRegex(R"((\d+-\d+(?:\.\d+)*):(\d+)\.(\d+))");
        std::smatch match;
        std::string pathStr(linkBuf);
        if (std::regex_search(pathStr, match, portRegex)) {
            info.portIndex = std::stoi(match[3].str());
        }
    }
    
    // 尝试读取 USB 设备信息
    // 往上查找 USB 设备目录
    std::string usbDeviceDir = "/sys/class/tty/" + deviceName + "/device/../..";
    
    // 读取 VID/PID
    std::ifstream vidFile(usbDeviceDir + "/idVendor");
    if (vidFile.is_open()) {
        std::string vidStr;
        vidFile >> vidStr;
        if (!vidStr.empty()) {
            info.vendorId = static_cast<uint16_t>(std::stoul(vidStr, nullptr, 16));
        }
    }
    
    std::ifstream pidFile(usbDeviceDir + "/idProduct");
    if (pidFile.is_open()) {
        std::string pidStr;
        pidFile >> pidStr;
        if (!pidStr.empty()) {
            info.productId = static_cast<uint16_t>(std::stoul(pidStr, nullptr, 16));
        }
    }
    
    // 读取制造商
    std::ifstream mfrFile(usbDeviceDir + "/manufacturer");
    if (mfrFile.is_open()) {
        std::getline(mfrFile, info.manufacturer);
    }
    
    // 读取产品名称
    std::ifstream prodFile(usbDeviceDir + "/product");
    if (prodFile.is_open()) {
        std::getline(prodFile, info.product);
    }
    
    // 读取序列号
    std::ifstream snFile(usbDeviceDir + "/serial");
    if (snFile.is_open()) {
        std::getline(snFile, info.serialNumber);
    }
    
    return info;
}

std::string UsbRs485Manager::detectChipType(uint16_t vendorId, uint16_t productId) {
    // 常见 USB-RS485 转换器芯片
    if (vendorId == 0x0403) {
        // FTDI
        switch (productId) {
            case 0x6001: return "FTDI FT232R";
            case 0x6010: return "FTDI FT2232";
            case 0x6011: return "FTDI FT4232";
            case 0x6014: return "FTDI FT232H";
            case 0x6015: return "FTDI FT-X";
            default: return "FTDI Unknown";
        }
    } else if (vendorId == 0x067B) {
        // Prolific
        if (productId == 0x2303) return "Prolific PL2303";
        if (productId == 0x23A3) return "Prolific PL2303HXD";
        return "Prolific Unknown";
    } else if (vendorId == 0x10C4) {
        // Silicon Labs
        if (productId == 0xEA60) return "Silicon Labs CP210x";
        if (productId == 0xEA70) return "Silicon Labs CP2105";
        if (productId == 0xEA71) return "Silicon Labs CP2108";
        return "Silicon Labs Unknown";
    } else if (vendorId == 0x1A86) {
        // WCH (常见于国产芯片)
        if (productId == 0x7523) return "WCH CH340";
        if (productId == 0x5523) return "WCH CH341";
        if (productId == 0x55D4) return "WCH CH9344";  // 4口芯片
        return "WCH Unknown";
    } else if (vendorId == 0x2C7C) {
        // Quectel
        return "Quectel Module";
    }
    
    return "Unknown (" + std::to_string(vendorId) + ":" + std::to_string(productId) + ")";
}

void UsbRs485Manager::hotplugMonitorThread() {
    constexpr size_t EVENT_BUF_SIZE = 1024;
    char buffer[EVENT_BUF_SIZE] __attribute__((aligned(__alignof__(struct inotify_event))));
    
    while (hotplugRunning_) {
        struct pollfd pfd = { inotifyFd_, POLLIN, 0 };
        int ret = poll(&pfd, 1, 500);  // 500ms 超时
        
        if (ret < 0) {
            if (errno == EINTR) continue;
            break;
        }
        
        if (ret == 0) {
            continue;  // 超时，继续循环
        }
        
        ssize_t len = read(inotifyFd_, buffer, EVENT_BUF_SIZE);
        if (len < 0) {
            if (errno == EAGAIN) continue;
            break;
        }
        
        bool needRescan = false;
        
        // 处理事件
        for (char* ptr = buffer; ptr < buffer + len; ) {
            auto* event = reinterpret_cast<struct inotify_event*>(ptr);
            
            if (event->len > 0) {
                std::string name = event->name;
                // 检查是否是 ttyUSB 设备
                if (name.find("ttyUSB") == 0 || name.find("ttyACM") == 0) {
                    needRescan = true;
                }
            }
            
            ptr += sizeof(struct inotify_event) + event->len;
        }
        
        if (needRescan) {
            // 等待一小段时间让系统完成设备初始化
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            discoverPorts();
        }
    }
}

void UsbRs485Manager::notifyPortEvent(PortEventType event, const UsbRs485PortInfo& port) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    
    for (const auto& [_, callback] : eventCallbacks_) {
        if (callback) {
            try {
                callback(event, port);
            } catch (...) {
                // 忽略回调异常
            }
        }
    }
}

void UsbRs485Manager::updatePortList() {
    discoverPorts();
}

} // namespace gateway

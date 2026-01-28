#pragma once

#include "gateway/serial/serial_port.hpp"
#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"

#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <functional>
#include <atomic>
#include <thread>

namespace gateway {

/**
 * @brief USB-RS485 端口信息
 */
struct UsbRs485PortInfo {
    std::string devicePath;              // 设备路径 (如 /dev/ttyUSB0)
    std::string usbPath;                 // USB 路径 (如 1-1.2)
    std::string serialNumber;            // 序列号 (如果设备提供)
    std::string manufacturer;            // 制造商
    std::string product;                 // 产品名称
    uint16_t vendorId = 0;               // USB VID
    uint16_t productId = 0;              // USB PID
    int portIndex = -1;                  // 端口索引 (0-3 for 4-port adapter)
    bool isConnected = false;            // 是否已连接
    
    bool operator==(const UsbRs485PortInfo& other) const {
        return devicePath == other.devicePath;
    }
};

/**
 * @brief 端口事件类型
 */
enum class PortEventType {
    Added,          // 端口添加
    Removed,        // 端口移除
    Error           // 端口错误
};

/**
 * @brief 端口事件回调
 */
using PortEventCallback = std::function<void(PortEventType event, const UsbRs485PortInfo& port)>;

/**
 * @brief USB-RS485 端口分配策略
 */
enum class PortAllocationStrategy {
    Manual,         // 手动指定端口
    ByUsbPath,      // 按 USB 路径自动分配
    BySerialNumber, // 按序列号自动分配
    ByIndex         // 按索引顺序分配
};

/**
 * @brief USB-RS485 多端口管理器
 * 
 * 功能：
 * - 自动发现 USB-RS485 转换器的所有端口
 * - 管理多个串口的生命周期
 * - 支持端口热插拔检测
 * - 端口到设备的映射管理
 */
class UsbRs485Manager {
public:
    /**
     * @brief 构造函数
     * @param enableHotplug 是否启用热插拔检测
     */
    explicit UsbRs485Manager(bool enableHotplug = true);
    ~UsbRs485Manager();
    
    // 禁止拷贝
    UsbRs485Manager(const UsbRs485Manager&) = delete;
    UsbRs485Manager& operator=(const UsbRs485Manager&) = delete;
    
    // ========================================================================
    // 端口发现与枚举
    // ========================================================================
    
    /**
     * @brief 扫描并发现所有 USB-RS485 端口
     * @return 发现的端口列表
     */
    std::vector<UsbRs485PortInfo> discoverPorts();
    
    /**
     * @brief 获取当前已知的所有端口
     */
    std::vector<UsbRs485PortInfo> getAllPorts() const;
    
    /**
     * @brief 获取指定路径的端口信息
     * @param devicePath 设备路径
     */
    std::optional<UsbRs485PortInfo> getPortInfo(const std::string& devicePath) const;
    
    /**
     * @brief 获取端口数量
     */
    size_t portCount() const;
    
    // ========================================================================
    // 端口打开与管理
    // ========================================================================
    
    /**
     * @brief 打开指定端口
     * @param devicePath 设备路径
     * @param config 串口配置
     * @return 串口实例或错误
     */
    Result<std::shared_ptr<ISerialPort>, GatewayError> openPort(
        const std::string& devicePath,
        const SerialConfig& config);
    
    /**
     * @brief 关闭指定端口
     * @param devicePath 设备路径
     */
    void closePort(const std::string& devicePath);
    
    /**
     * @brief 关闭所有端口
     */
    void closeAllPorts();
    
    /**
     * @brief 获取已打开的端口
     * @param devicePath 设备路径
     */
    std::shared_ptr<ISerialPort> getPort(const std::string& devicePath);
    
    /**
     * @brief 检查端口是否已打开
     */
    bool isPortOpen(const std::string& devicePath) const;
    
    /**
     * @brief 获取已打开的端口数量
     */
    size_t openPortCount() const;
    
    // ========================================================================
    // 设备到端口的映射
    // ========================================================================
    
    /**
     * @brief 将设备 ID 映射到指定端口
     * @param deviceId 设备 ID
     * @param devicePath 设备路径
     */
    void mapDeviceToPort(const std::string& deviceId, const std::string& devicePath);
    
    /**
     * @brief 取消设备到端口的映射
     * @param deviceId 设备 ID
     */
    void unmapDevice(const std::string& deviceId);
    
    /**
     * @brief 获取设备映射的端口路径
     * @param deviceId 设备 ID
     */
    std::optional<std::string> getDevicePort(const std::string& deviceId) const;
    
    /**
     * @brief 获取设备的串口实例
     * @param deviceId 设备 ID
     */
    std::shared_ptr<ISerialPort> getDeviceSerialPort(const std::string& deviceId);
    
    // ========================================================================
    // 热插拔与事件
    // ========================================================================
    
    /**
     * @brief 启动热插拔监控
     */
    Result<void, GatewayError> startHotplugMonitor();
    
    /**
     * @brief 停止热插拔监控
     */
    void stopHotplugMonitor();
    
    /**
     * @brief 检查热插拔监控是否运行
     */
    bool isHotplugMonitorRunning() const;
    
    /**
     * @brief 订阅端口事件
     * @param callback 回调函数
     * @return 订阅 ID
     */
    uint64_t subscribePortEvent(PortEventCallback callback);
    
    /**
     * @brief 取消订阅端口事件
     * @param subscriptionId 订阅 ID
     */
    void unsubscribePortEvent(uint64_t subscriptionId);
    
    // ========================================================================
    // 工具方法
    // ========================================================================
    
    /**
     * @brief 获取系统中所有 ttyUSB 设备
     */
    static std::vector<std::string> listTtyUsbDevices();
    
    /**
     * @brief 读取 USB 设备信息
     * @param devicePath 设备路径
     */
    static std::optional<UsbRs485PortInfo> readUsbDeviceInfo(const std::string& devicePath);
    
    /**
     * @brief 检测 USB-RS485 转换器的芯片类型
     * @param vendorId USB VID
     * @param productId USB PID
     * @return 芯片类型描述
     */
    static std::string detectChipType(uint16_t vendorId, uint16_t productId);

private:
    // 热插拔监控线程函数
    void hotplugMonitorThread();
    
    // 通知端口事件
    void notifyPortEvent(PortEventType event, const UsbRs485PortInfo& port);
    
    // 更新端口列表
    void updatePortList();
    
    // 端口存储
    mutable std::mutex portMutex_;
    std::unordered_map<std::string, UsbRs485PortInfo> knownPorts_;           // 所有已知端口
    std::unordered_map<std::string, std::shared_ptr<ISerialPort>> openPorts_; // 已打开的端口
    
    // 设备映射
    mutable std::mutex mappingMutex_;
    std::unordered_map<std::string, std::string> devicePortMapping_;  // deviceId -> devicePath
    
    // 事件订阅
    mutable std::mutex callbackMutex_;
    std::unordered_map<uint64_t, PortEventCallback> eventCallbacks_;
    uint64_t nextCallbackId_ = 1;
    
    // 热插拔监控
    bool enableHotplug_;
    std::atomic<bool> hotplugRunning_{false};
    std::thread hotplugThread_;
    int inotifyFd_ = -1;
};

} // namespace gateway

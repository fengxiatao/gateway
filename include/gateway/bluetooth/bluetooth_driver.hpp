#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"

#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <atomic>
#include <thread>
#include <functional>
#include <unordered_map>
#include <chrono>

namespace gateway {

/**
 * @brief 蓝牙设备类型
 */
enum class BluetoothDeviceType {
    Unknown,
    Classic,        // 经典蓝牙
    BLE             // 低功耗蓝牙
};

/**
 * @brief 蓝牙设备信息
 */
struct BluetoothDeviceInfo {
    std::string address;                    // MAC 地址
    std::string name;                       // 设备名称
    BluetoothDeviceType type = BluetoothDeviceType::Unknown;
    int16_t rssi = 0;                       // 信号强度
    bool paired = false;                    // 是否已配对
    bool connected = false;                 // 是否已连接
    std::chrono::system_clock::time_point lastSeen;
    
    // BLE 特定信息
    std::vector<std::string> serviceUuids; // 服务 UUID 列表
    std::string manufacturerData;          // 制造商数据
};

/**
 * @brief BLE GATT 特征
 */
struct GattCharacteristic {
    std::string uuid;
    std::string serviceUuid;
    uint16_t handle = 0;
    bool readable = false;
    bool writable = false;
    bool notifiable = false;
};

/**
 * @brief BLE GATT 服务
 */
struct GattService {
    std::string uuid;
    std::vector<GattCharacteristic> characteristics;
};

/**
 * @brief 蓝牙扫描回调
 */
using BluetoothScanCallback = std::function<void(const BluetoothDeviceInfo&)>;

/**
 * @brief BLE 通知回调
 */
using BleNotifyCallback = std::function<void(const std::string& charUuid, const std::vector<uint8_t>& data)>;

/**
 * @brief 蓝牙驱动接口
 * 基于 BlueZ D-Bus API 实现
 */
class IBluetoothDriver {
public:
    virtual ~IBluetoothDriver() = default;
    
    /**
     * @brief 初始化蓝牙适配器
     * @param adapterId 适配器 ID (如 "hci0")
     */
    virtual Result<void, GatewayError> initialize(const std::string& adapterId = "hci0") = 0;
    
    /**
     * @brief 关闭蓝牙驱动
     */
    virtual void shutdown() = 0;
    
    /**
     * @brief 检查适配器是否可用
     */
    virtual bool isAvailable() const = 0;
    
    /**
     * @brief 获取适配器地址
     */
    virtual std::string getAdapterAddress() const = 0;
    
    // ========================================================================
    // 设备扫描
    // ========================================================================
    
    /**
     * @brief 开始扫描
     * @param timeout 扫描超时 (秒), 0 表示持续扫描
     */
    virtual Result<void, GatewayError> startScan(uint32_t timeoutSeconds = 10) = 0;
    
    /**
     * @brief 停止扫描
     */
    virtual void stopScan() = 0;
    
    /**
     * @brief 检查是否正在扫描
     */
    virtual bool isScanning() const = 0;
    
    /**
     * @brief 订阅扫描结果
     */
    virtual uint64_t subscribeScanResult(BluetoothScanCallback callback) = 0;
    
    /**
     * @brief 取消订阅
     */
    virtual void unsubscribeScanResult(uint64_t subscriptionId) = 0;
    
    /**
     * @brief 获取已发现的设备列表
     */
    virtual std::vector<BluetoothDeviceInfo> getDiscoveredDevices() const = 0;
    
    // ========================================================================
    // 设备连接
    // ========================================================================
    
    /**
     * @brief 连接设备
     * @param address 设备 MAC 地址
     */
    virtual Result<void, GatewayError> connect(const std::string& address) = 0;
    
    /**
     * @brief 断开设备连接
     * @param address 设备 MAC 地址
     */
    virtual Result<void, GatewayError> disconnect(const std::string& address) = 0;
    
    /**
     * @brief 检查设备是否已连接
     */
    virtual bool isConnected(const std::string& address) const = 0;
    
    /**
     * @brief 配对设备
     * @param address 设备 MAC 地址
     */
    virtual Result<void, GatewayError> pair(const std::string& address) = 0;
    
    /**
     * @brief 取消配对
     * @param address 设备 MAC 地址
     */
    virtual Result<void, GatewayError> unpair(const std::string& address) = 0;
    
    // ========================================================================
    // BLE GATT 操作
    // ========================================================================
    
    /**
     * @brief 发现 GATT 服务
     * @param address 设备 MAC 地址
     */
    virtual Result<std::vector<GattService>, GatewayError> discoverServices(const std::string& address) = 0;
    
    /**
     * @brief 读取特征值
     * @param address 设备 MAC 地址
     * @param charUuid 特征 UUID
     */
    virtual Result<std::vector<uint8_t>, GatewayError> readCharacteristic(
        const std::string& address,
        const std::string& charUuid) = 0;
    
    /**
     * @brief 写入特征值
     * @param address 设备 MAC 地址
     * @param charUuid 特征 UUID
     * @param data 要写入的数据
     * @param withResponse 是否需要响应
     */
    virtual Result<void, GatewayError> writeCharacteristic(
        const std::string& address,
        const std::string& charUuid,
        const std::vector<uint8_t>& data,
        bool withResponse = true) = 0;
    
    /**
     * @brief 订阅特征通知
     * @param address 设备 MAC 地址
     * @param charUuid 特征 UUID
     * @param callback 通知回调
     */
    virtual Result<void, GatewayError> subscribeNotification(
        const std::string& address,
        const std::string& charUuid,
        BleNotifyCallback callback) = 0;
    
    /**
     * @brief 取消订阅特征通知
     */
    virtual Result<void, GatewayError> unsubscribeNotification(
        const std::string& address,
        const std::string& charUuid) = 0;
};

/**
 * @brief BlueZ 蓝牙驱动实现
 * 基于 BlueZ D-Bus API
 */
class BlueZDriver : public IBluetoothDriver {
public:
    BlueZDriver();
    ~BlueZDriver() override;
    
    // IBluetoothDriver 接口实现
    Result<void, GatewayError> initialize(const std::string& adapterId = "hci0") override;
    void shutdown() override;
    bool isAvailable() const override;
    std::string getAdapterAddress() const override;
    
    Result<void, GatewayError> startScan(uint32_t timeoutSeconds = 10) override;
    void stopScan() override;
    bool isScanning() const override;
    uint64_t subscribeScanResult(BluetoothScanCallback callback) override;
    void unsubscribeScanResult(uint64_t subscriptionId) override;
    std::vector<BluetoothDeviceInfo> getDiscoveredDevices() const override;
    
    Result<void, GatewayError> connect(const std::string& address) override;
    Result<void, GatewayError> disconnect(const std::string& address) override;
    bool isConnected(const std::string& address) const override;
    Result<void, GatewayError> pair(const std::string& address) override;
    Result<void, GatewayError> unpair(const std::string& address) override;
    
    Result<std::vector<GattService>, GatewayError> discoverServices(const std::string& address) override;
    Result<std::vector<uint8_t>, GatewayError> readCharacteristic(
        const std::string& address,
        const std::string& charUuid) override;
    Result<void, GatewayError> writeCharacteristic(
        const std::string& address,
        const std::string& charUuid,
        const std::vector<uint8_t>& data,
        bool withResponse = true) override;
    Result<void, GatewayError> subscribeNotification(
        const std::string& address,
        const std::string& charUuid,
        BleNotifyCallback callback) override;
    Result<void, GatewayError> unsubscribeNotification(
        const std::string& address,
        const std::string& charUuid) override;

private:
    // D-Bus 连接 (实际实现需要 sdbus-c++ 或 dbus-cxx 库)
    // void* dbusConnection_ = nullptr;
    
    std::string adapterId_;
    std::string adapterAddress_;
    std::atomic<bool> initialized_{false};
    std::atomic<bool> scanning_{false};
    
    // 已发现设备
    mutable std::mutex deviceMutex_;
    std::unordered_map<std::string, BluetoothDeviceInfo> discoveredDevices_;
    
    // 已连接设备
    mutable std::mutex connectionMutex_;
    std::unordered_map<std::string, bool> connectedDevices_;
    
    // 扫描回调
    mutable std::mutex callbackMutex_;
    std::unordered_map<uint64_t, BluetoothScanCallback> scanCallbacks_;
    uint64_t nextCallbackId_ = 1;
    
    // 通知回调
    mutable std::mutex notifyMutex_;
    std::unordered_map<std::string, BleNotifyCallback> notifyCallbacks_;  // address:uuid -> callback
    
    // 扫描线程
    std::thread scanThread_;
    std::atomic<bool> scanStop_{false};
};

/**
 * @brief 创建蓝牙驱动实例
 */
std::unique_ptr<IBluetoothDriver> createBluetoothDriver();

} // namespace gateway

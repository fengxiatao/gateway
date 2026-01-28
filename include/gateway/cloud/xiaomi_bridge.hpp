#pragma once

#include "gateway/cloud/cloud_bridge.hpp"
#include <string>
#include <memory>
#include <mutex>
#include <atomic>
#include <thread>
#include <chrono>
#include <random>

namespace gateway {

/**
 * @brief 小米 IoT API 区域端点
 */
struct XiaomiRegionEndpoint {
    static std::string getEndpoint(const std::string& region) {
        if (region == "cn") return "https://api.io.mi.com/app";
        if (region == "de") return "https://de.api.io.mi.com/app";
        if (region == "us") return "https://us.api.io.mi.com/app";
        if (region == "ru") return "https://ru.api.io.mi.com/app";
        if (region == "tw") return "https://tw.api.io.mi.com/app";
        if (region == "sg") return "https://sg.api.io.mi.com/app";
        if (region == "in") return "https://i2.api.io.mi.com/app";
        return "https://api.io.mi.com/app"; // 默认中国区
    }
};

/**
 * @brief 小米 API 响应结构
 */
struct XiaomiApiResponse {
    int code = 0;
    std::string message;
    std::string result;  // JSON 字符串
};

/**
 * @brief 小米设备属性信息
 */
struct XiaomiDeviceProperty {
    int siid;           // Service ID
    int piid;           // Property ID
    Value value;
    std::chrono::system_clock::time_point updateTime;
};

/**
 * @brief 小米云平台桥接实现
 * 
 * 实现小米 IoT 开放平台 API
 * 参考文档: https://iot.mi.com/new/doc/
 */
class XiaomiBridge : public ICloudBridge {
public:
    XiaomiBridge();
    ~XiaomiBridge() override;

    // ICloudBridge 接口实现
    CloudPlatformType platformType() const override { return CloudPlatformType::Xiaomi; }
    
    Result<void, GatewayError> initialize(const CloudCredentials& credentials) override;
    Result<void, GatewayError> shutdown() override;
    bool isInitialized() const override;
    
    Result<std::vector<CloudDevice>, GatewayError> listDevices() override;
    Result<DeviceState, GatewayError> getDeviceState(const std::string& deviceId) override;
    Result<void, GatewayError> controlDevice(
        const std::string& deviceId, const DeviceCommand& command) override;
    Result<void, GatewayError> controlDeviceBatch(
        const std::string& deviceId, const std::vector<DeviceCommand>& commands) override;
    
    Result<void, GatewayError> subscribeStateChanges(StateChangeCallback callback) override;
    Result<void, GatewayError> unsubscribeStateChanges() override;
    
    Result<void, GatewayError> refreshToken() override;
    std::string lastError() const override;

private:
    // HTTP 请求方法
    Result<XiaomiApiResponse, GatewayError> httpPost(const std::string& path, const std::string& body);
    
    // 签名生成
    std::string generateNonce() const;
    std::string generateSignedNonce(const std::string& nonce) const;
    std::string generateSignature(const std::string& path, const std::string& signedNonce,
                                  const std::string& nonce, const std::string& data) const;
    std::string hmacSha256(const std::string& key, const std::string& data) const;
    std::string sha256(const std::string& data) const;
    std::string base64Encode(const std::vector<uint8_t>& data) const;
    std::string base64Encode(const std::string& data) const;
    std::vector<uint8_t> base64Decode(const std::string& encoded) const;
    
    // 登录认证
    Result<void, GatewayError> login();
    bool isSessionExpired() const;
    
    // 解析响应
    Result<std::vector<CloudDevice>, GatewayError> parseDeviceList(const std::string& json);
    Result<DeviceState, GatewayError> parseDeviceState(const std::string& deviceId, const std::string& json);
    
    // 模拟 HTTP 请求
    Result<std::string, GatewayError> doHttpRequest(
        const std::string& method,
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body);

private:
    CloudCredentials credentials_;
    std::string endpoint_;
    
    // 会话信息
    std::string userId_;
    std::string serviceToken_;
    std::string ssecurity_;
    std::chrono::system_clock::time_point sessionExpireTime_;
    
    std::atomic<bool> initialized_{false};
    mutable std::mutex mutex_;
    std::string lastError_;
    
    StateChangeCallback stateChangeCallback_;
    std::atomic<bool> subscribed_{false};
    std::unique_ptr<std::thread> pollThread_;
    std::atomic<bool> stopPolling_{false};
    
    mutable std::mt19937 rng_;
};

/**
 * @brief 注册小米桥接器到工厂
 */
void registerXiaomiBridge();

} // namespace gateway

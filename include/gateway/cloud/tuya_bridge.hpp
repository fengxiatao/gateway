#pragma once

#include "gateway/cloud/cloud_bridge.hpp"
#include <string>
#include <memory>
#include <mutex>
#include <atomic>
#include <thread>
#include <chrono>

namespace gateway {

/**
 * @brief 涂鸦 API 区域端点
 */
struct TuyaRegionEndpoint {
    static std::string getEndpoint(const std::string& region) {
        if (region == "cn") return "https://openapi.tuyacn.com";
        if (region == "us" || region == "az") return "https://openapi.tuyaus.com";
        if (region == "eu") return "https://openapi.tuyaeu.com";
        if (region == "in") return "https://openapi.tuyain.com";
        return "https://openapi.tuyacn.com"; // 默认中国区
    }
};

/**
 * @brief 涂鸦 API 响应结构
 */
struct TuyaApiResponse {
    bool success = false;
    int code = 0;
    std::string msg;
    std::string result;  // JSON 字符串
    int64_t t = 0;       // 时间戳
};

/**
 * @brief 涂鸦设备 DP (Data Point) 信息
 */
struct TuyaDeviceDp {
    std::string dpId;
    std::string code;
    Value value;
    std::chrono::system_clock::time_point updateTime;
};

/**
 * @brief 涂鸦云平台桥接实现
 * 
 * 实现涂鸦 OpenAPI v2.0 接口
 * 参考文档: https://developer.tuya.com/cn/docs/cloud/
 */
class TuyaBridge : public ICloudBridge {
public:
    TuyaBridge();
    ~TuyaBridge() override;

    // ICloudBridge 接口实现
    CloudPlatformType platformType() const override { return CloudPlatformType::Tuya; }
    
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
    Result<TuyaApiResponse, GatewayError> httpGet(const std::string& path);
    Result<TuyaApiResponse, GatewayError> httpPost(const std::string& path, const std::string& body);
    
    // 签名生成
    std::string generateSign(const std::string& method, const std::string& path,
                            const std::string& body, int64_t timestamp) const;
    std::string hmacSha256(const std::string& key, const std::string& data) const;
    std::string sha256(const std::string& data) const;
    std::string toHexString(const unsigned char* data, size_t len) const;
    
    // Token 管理
    Result<void, GatewayError> getAccessToken();
    bool isTokenExpired() const;
    
    // 解析响应
    Result<std::vector<CloudDevice>, GatewayError> parseDeviceList(const std::string& json);
    Result<DeviceState, GatewayError> parseDeviceState(const std::string& deviceId, const std::string& json);
    
    // 模拟 HTTP 请求（实际项目中应使用 libcurl）
    Result<std::string, GatewayError> doHttpRequest(
        const std::string& method,
        const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body);

private:
    CloudCredentials credentials_;
    std::string endpoint_;
    std::string accessToken_;
    std::chrono::system_clock::time_point tokenExpireTime_;
    
    std::atomic<bool> initialized_{false};
    mutable std::mutex mutex_;
    std::string lastError_;
    
    StateChangeCallback stateChangeCallback_;
    std::atomic<bool> subscribed_{false};
    std::unique_ptr<std::thread> pollThread_;
    std::atomic<bool> stopPolling_{false};
};

/**
 * @brief 注册涂鸦桥接器到工厂
 */
void registerTuyaBridge();

} // namespace gateway

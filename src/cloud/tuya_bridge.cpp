#include "gateway/cloud/tuya_bridge.hpp"
#include <nlohmann/json.hpp>
#include <sstream>
#include <iomanip>
#include <cstring>
#include <algorithm>
#include <ctime>

// 简单的 SHA256 和 HMAC-SHA256 实现
// 注意：生产环境应使用 OpenSSL 或其他加密库
namespace {

// SHA256 常量
const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

inline uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }
inline uint32_t ch(uint32_t x, uint32_t y, uint32_t z) { return (x & y) ^ (~x & z); }
inline uint32_t maj(uint32_t x, uint32_t y, uint32_t z) { return (x & y) ^ (x & z) ^ (y & z); }
inline uint32_t sig0(uint32_t x) { return rotr(x, 2) ^ rotr(x, 13) ^ rotr(x, 22); }
inline uint32_t sig1(uint32_t x) { return rotr(x, 6) ^ rotr(x, 11) ^ rotr(x, 25); }
inline uint32_t ep0(uint32_t x) { return rotr(x, 7) ^ rotr(x, 18) ^ (x >> 3); }
inline uint32_t ep1(uint32_t x) { return rotr(x, 17) ^ rotr(x, 19) ^ (x >> 10); }

std::vector<uint8_t> sha256_impl(const std::vector<uint8_t>& data) {
    uint32_t h[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };

    // 预处理：填充消息
    std::vector<uint8_t> msg = data;
    uint64_t bitLen = data.size() * 8;
    msg.push_back(0x80);
    while ((msg.size() % 64) != 56) {
        msg.push_back(0x00);
    }
    for (int i = 7; i >= 0; --i) {
        msg.push_back((bitLen >> (i * 8)) & 0xff);
    }

    // 处理每个 512 位块
    for (size_t i = 0; i < msg.size(); i += 64) {
        uint32_t w[64];
        for (int j = 0; j < 16; ++j) {
            w[j] = (msg[i + j * 4] << 24) | (msg[i + j * 4 + 1] << 16) |
                   (msg[i + j * 4 + 2] << 8) | msg[i + j * 4 + 3];
        }
        for (int j = 16; j < 64; ++j) {
            w[j] = ep1(w[j - 2]) + w[j - 7] + ep0(w[j - 15]) + w[j - 16];
        }

        uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];

        for (int j = 0; j < 64; ++j) {
            uint32_t t1 = hh + sig1(e) + ch(e, f, g) + K[j] + w[j];
            uint32_t t2 = sig0(a) + maj(a, b, c);
            hh = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }

        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    std::vector<uint8_t> result(32);
    for (int i = 0; i < 8; ++i) {
        result[i * 4] = (h[i] >> 24) & 0xff;
        result[i * 4 + 1] = (h[i] >> 16) & 0xff;
        result[i * 4 + 2] = (h[i] >> 8) & 0xff;
        result[i * 4 + 3] = h[i] & 0xff;
    }
    return result;
}

std::vector<uint8_t> hmac_sha256_impl(const std::vector<uint8_t>& key, const std::vector<uint8_t>& data) {
    const size_t blockSize = 64;
    std::vector<uint8_t> k = key;
    
    if (k.size() > blockSize) {
        k = sha256_impl(k);
    }
    k.resize(blockSize, 0);

    std::vector<uint8_t> ipad(blockSize), opad(blockSize);
    for (size_t i = 0; i < blockSize; ++i) {
        ipad[i] = k[i] ^ 0x36;
        opad[i] = k[i] ^ 0x5c;
    }

    std::vector<uint8_t> inner = ipad;
    inner.insert(inner.end(), data.begin(), data.end());
    auto innerHash = sha256_impl(inner);

    std::vector<uint8_t> outer = opad;
    outer.insert(outer.end(), innerHash.begin(), innerHash.end());
    return sha256_impl(outer);
}

} // anonymous namespace

namespace gateway {

using json = nlohmann::json;


TuyaBridge::TuyaBridge() = default;

TuyaBridge::~TuyaBridge() {
    shutdown();
}

Result<void, GatewayError> TuyaBridge::initialize(const CloudCredentials& credentials) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (credentials.platform != CloudPlatformType::Tuya) {
        lastError_ = "Invalid platform type, expected Tuya";
        return Result<void, GatewayError>::err(
            GatewayError::configError(lastError_));
    }
    
    if (credentials.accessId.empty() || credentials.accessSecret.empty()) {
        lastError_ = "Access ID and Access Secret are required";
        return Result<void, GatewayError>::err(
            GatewayError::configError(lastError_));
    }
    
    credentials_ = credentials;
    endpoint_ = TuyaRegionEndpoint::getEndpoint(credentials.region);
    
    // 获取访问令牌
    auto tokenResult = getAccessToken();
    if (!tokenResult) {
        return tokenResult;
    }
    
    initialized_ = true;
    lastError_.clear();
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> TuyaBridge::shutdown() {
    stopPolling_ = true;
    
    if (pollThread_ && pollThread_->joinable()) {
        pollThread_->join();
    }
    pollThread_.reset();
    
    std::lock_guard<std::mutex> lock(mutex_);
    initialized_ = false;
    accessToken_.clear();
    subscribed_ = false;
    stateChangeCallback_ = nullptr;
    
    return Result<void, GatewayError>::ok();
}

bool TuyaBridge::isInitialized() const {
    return initialized_;
}

Result<void, GatewayError> TuyaBridge::getAccessToken() {
    // 涂鸦 API: GET /v1.0/token?grant_type=1
    auto response = httpGet("/v1.0/token?grant_type=1");
    if (!response) {
        return Result<void, GatewayError>::err(response.error());
    }
    
    if (!response.value().success) {
        lastError_ = "Failed to get access token: " + response.value().msg;
        return Result<void, GatewayError>::err(
            GatewayError::authenticationError(lastError_));
    }
    
    try {
        auto result = json::parse(response.value().result);
        accessToken_ = result.value("access_token", "");
        int expireIn = result.value("expire_time", 7200);
        tokenExpireTime_ = std::chrono::system_clock::now() + std::chrono::seconds(expireIn - 60);
        
        if (accessToken_.empty()) {
            lastError_ = "Empty access token received";
            return Result<void, GatewayError>::err(
                GatewayError::authenticationError(lastError_));
        }
    } catch (const json::exception& e) {
        lastError_ = std::string("Failed to parse token response: ") + e.what();
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", lastError_));
    }
    
    return Result<void, GatewayError>::ok();
}

bool TuyaBridge::isTokenExpired() const {
    return std::chrono::system_clock::now() >= tokenExpireTime_;
}

Result<void, GatewayError> TuyaBridge::refreshToken() {
    std::lock_guard<std::mutex> lock(mutex_);
    return getAccessToken();
}

Result<std::vector<CloudDevice>, GatewayError> TuyaBridge::listDevices() {
    if (!initialized_) {
        return Result<std::vector<CloudDevice>, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", "Not initialized"));
    }
    
    if (isTokenExpired()) {
        auto refreshResult = refreshToken();
        if (!refreshResult) {
            return Result<std::vector<CloudDevice>, GatewayError>::err(refreshResult.error());
        }
    }
    
    // 涂鸦 API: GET /v1.0/users/{uid}/devices 或 GET /v1.0/devices
    auto response = httpGet("/v1.0/devices");
    if (!response) {
        return Result<std::vector<CloudDevice>, GatewayError>::err(response.error());
    }
    
    if (!response.value().success) {
        lastError_ = "Failed to list devices: " + response.value().msg;
        return Result<std::vector<CloudDevice>, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", lastError_));
    }
    
    return parseDeviceList(response.value().result);
}

Result<std::vector<CloudDevice>, GatewayError> TuyaBridge::parseDeviceList(const std::string& jsonStr) {
    std::vector<CloudDevice> devices;
    
    try {
        auto result = json::parse(jsonStr);
        
        // 处理数组或对象格式
        json deviceArray;
        if (result.is_array()) {
            deviceArray = result;
        } else if (result.contains("devices")) {
            deviceArray = result["devices"];
        } else if (result.contains("list")) {
            deviceArray = result["list"];
        } else {
            deviceArray = json::array();
        }
        
        for (const auto& item : deviceArray) {
            CloudDevice device;
            device.deviceId = item.value("id", "");
            device.name = item.value("name", "");
            device.productId = item.value("product_id", "");
            device.model = item.value("model", "");
            device.online = item.value("online", false);
            
            // 解析最后活跃时间
            if (item.contains("active_time")) {
                int64_t activeTime = item["active_time"].get<int64_t>();
                device.lastActiveTime = std::chrono::system_clock::from_time_t(activeTime);
            }
            
            devices.push_back(device);
        }
    } catch (const json::exception& e) {
        lastError_ = std::string("Failed to parse device list: ") + e.what();
        return Result<std::vector<CloudDevice>, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", lastError_));
    }
    
    return Result<std::vector<CloudDevice>, GatewayError>::ok(devices);
}


Result<DeviceState, GatewayError> TuyaBridge::getDeviceState(const std::string& deviceId) {
    if (!initialized_) {
        return Result<DeviceState, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", "Not initialized"));
    }
    
    if (isTokenExpired()) {
        auto refreshResult = refreshToken();
        if (!refreshResult) {
            return Result<DeviceState, GatewayError>::err(refreshResult.error());
        }
    }
    
    // 涂鸦 API: GET /v1.0/devices/{device_id}/status
    auto response = httpGet("/v1.0/devices/" + deviceId + "/status");
    if (!response) {
        return Result<DeviceState, GatewayError>::err(response.error());
    }
    
    if (!response.value().success) {
        lastError_ = "Failed to get device state: " + response.value().msg;
        return Result<DeviceState, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", lastError_));
    }
    
    return parseDeviceState(deviceId, response.value().result);
}

Result<DeviceState, GatewayError> TuyaBridge::parseDeviceState(
    const std::string& deviceId, const std::string& jsonStr) {
    DeviceState state;
    state.deviceId = deviceId;
    state.timestamp = std::chrono::system_clock::now();
    
    try {
        auto result = json::parse(jsonStr);
        
        // 涂鸦返回的是 DP 数组
        json dpArray;
        if (result.is_array()) {
            dpArray = result;
        } else if (result.contains("status")) {
            dpArray = result["status"];
        } else {
            dpArray = json::array();
        }
        
        for (const auto& dp : dpArray) {
            std::string code = dp.value("code", "");
            if (code.empty()) continue;
            
            auto& val = dp["value"];
            if (val.is_boolean()) {
                state.properties[code] = val.get<bool>();
            } else if (val.is_number_integer()) {
                state.properties[code] = val.get<int64_t>();
            } else if (val.is_number_float()) {
                state.properties[code] = val.get<double>();
            } else if (val.is_string()) {
                state.properties[code] = val.get<std::string>();
            }
        }
    } catch (const json::exception& e) {
        lastError_ = std::string("Failed to parse device state: ") + e.what();
        return Result<DeviceState, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", lastError_));
    }
    
    return Result<DeviceState, GatewayError>::ok(state);
}

Result<void, GatewayError> TuyaBridge::controlDevice(
    const std::string& deviceId, const DeviceCommand& command) {
    return controlDeviceBatch(deviceId, {command});
}

Result<void, GatewayError> TuyaBridge::controlDeviceBatch(
    const std::string& deviceId, const std::vector<DeviceCommand>& commands) {
    if (!initialized_) {
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", "Not initialized"));
    }
    
    if (isTokenExpired()) {
        auto refreshResult = refreshToken();
        if (!refreshResult) {
            return refreshResult;
        }
    }
    
    // 构建命令 JSON
    json commandsJson = json::array();
    for (const auto& cmd : commands) {
        json cmdObj;
        cmdObj["code"] = cmd.commandId;
        
        std::visit([&cmdObj](auto&& arg) {
            using T = std::decay_t<decltype(arg)>;
            if constexpr (std::is_same_v<T, bool>) {
                cmdObj["value"] = arg;
            } else if constexpr (std::is_same_v<T, int64_t>) {
                cmdObj["value"] = arg;
            } else if constexpr (std::is_same_v<T, double>) {
                cmdObj["value"] = arg;
            } else if constexpr (std::is_same_v<T, std::string>) {
                cmdObj["value"] = arg;
            }
        }, cmd.value);
        
        commandsJson.push_back(cmdObj);
    }
    
    json body;
    body["commands"] = commandsJson;
    
    // 涂鸦 API: POST /v1.0/devices/{device_id}/commands
    auto response = httpPost("/v1.0/devices/" + deviceId + "/commands", body.dump());
    if (!response) {
        return Result<void, GatewayError>::err(response.error());
    }
    
    if (!response.value().success) {
        lastError_ = "Failed to control device: " + response.value().msg;
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", lastError_));
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> TuyaBridge::subscribeStateChanges(StateChangeCallback callback) {
    if (!initialized_) {
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", "Not initialized"));
    }
    
    stateChangeCallback_ = std::move(callback);
    subscribed_ = true;
    stopPolling_ = false;
    
    // 启动轮询线程（实际项目中应使用 WebSocket 或消息队列）
    pollThread_ = std::make_unique<std::thread>([this]() {
        while (!stopPolling_) {
            // 每 5 秒轮询一次设备状态
            std::this_thread::sleep_for(std::chrono::seconds(5));
            
            if (stopPolling_ || !subscribed_) break;
            
            auto devicesResult = listDevices();
            if (!devicesResult) continue;
            
            for (const auto& device : devicesResult.value()) {
                if (stopPolling_) break;
                
                auto stateResult = getDeviceState(device.deviceId);
                if (stateResult && stateChangeCallback_) {
                    stateChangeCallback_(device.deviceId, stateResult.value());
                }
            }
        }
    });
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> TuyaBridge::unsubscribeStateChanges() {
    subscribed_ = false;
    stopPolling_ = true;
    
    if (pollThread_ && pollThread_->joinable()) {
        pollThread_->join();
    }
    pollThread_.reset();
    stateChangeCallback_ = nullptr;
    
    return Result<void, GatewayError>::ok();
}

std::string TuyaBridge::lastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}


// HTTP 请求实现
Result<TuyaApiResponse, GatewayError> TuyaBridge::httpGet(const std::string& path) {
    int64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    std::string sign = generateSign("GET", path, "", timestamp);
    
    std::map<std::string, std::string> headers;
    headers["client_id"] = credentials_.accessId;
    headers["sign"] = sign;
    headers["t"] = std::to_string(timestamp);
    headers["sign_method"] = "HMAC-SHA256";
    
    if (!accessToken_.empty()) {
        headers["access_token"] = accessToken_;
    }
    
    auto result = doHttpRequest("GET", endpoint_ + path, headers, "");
    if (!result) {
        return Result<TuyaApiResponse, GatewayError>::err(result.error());
    }
    
    // 解析响应
    TuyaApiResponse response;
    try {
        auto j = json::parse(result.value());
        response.success = j.value("success", false);
        response.code = j.value("code", 0);
        response.msg = j.value("msg", "");
        response.t = j.value("t", 0LL);
        
        if (j.contains("result")) {
            if (j["result"].is_string()) {
                response.result = j["result"].get<std::string>();
            } else {
                response.result = j["result"].dump();
            }
        }
    } catch (const json::exception& e) {
        return Result<TuyaApiResponse, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", std::string("JSON parse error: ") + e.what()));
    }
    
    return Result<TuyaApiResponse, GatewayError>::ok(response);
}

Result<TuyaApiResponse, GatewayError> TuyaBridge::httpPost(const std::string& path, const std::string& body) {
    int64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    std::string sign = generateSign("POST", path, body, timestamp);
    
    std::map<std::string, std::string> headers;
    headers["client_id"] = credentials_.accessId;
    headers["sign"] = sign;
    headers["t"] = std::to_string(timestamp);
    headers["sign_method"] = "HMAC-SHA256";
    headers["Content-Type"] = "application/json";
    
    if (!accessToken_.empty()) {
        headers["access_token"] = accessToken_;
    }
    
    auto result = doHttpRequest("POST", endpoint_ + path, headers, body);
    if (!result) {
        return Result<TuyaApiResponse, GatewayError>::err(result.error());
    }
    
    // 解析响应
    TuyaApiResponse response;
    try {
        auto j = json::parse(result.value());
        response.success = j.value("success", false);
        response.code = j.value("code", 0);
        response.msg = j.value("msg", "");
        response.t = j.value("t", 0LL);
        
        if (j.contains("result")) {
            if (j["result"].is_string()) {
                response.result = j["result"].get<std::string>();
            } else {
                response.result = j["result"].dump();
            }
        }
    } catch (const json::exception& e) {
        return Result<TuyaApiResponse, GatewayError>::err(
            GatewayError::cloudPlatformError("Tuya", std::string("JSON parse error: ") + e.what()));
    }
    
    return Result<TuyaApiResponse, GatewayError>::ok(response);
}

std::string TuyaBridge::generateSign(const std::string& method, const std::string& path,
                                     const std::string& body, int64_t timestamp) const {
    // 涂鸦签名算法:
    // sign = HMAC-SHA256(clientSecret, clientId + accessToken + t + stringToSign).toUpperCase()
    // stringToSign = method + "\n" + contentSha256 + "\n" + headers + "\n" + url
    
    std::string contentHash = sha256(body);
    std::string stringToSign = method + "\n" + contentHash + "\n" + "\n" + path;
    
    std::string signStr = credentials_.accessId;
    if (!accessToken_.empty()) {
        signStr += accessToken_;
    }
    signStr += std::to_string(timestamp) + stringToSign;
    
    return hmacSha256(credentials_.accessSecret, signStr);
}

std::string TuyaBridge::sha256(const std::string& data) const {
    std::vector<uint8_t> input(data.begin(), data.end());
    auto hash = sha256_impl(input);
    return toHexString(hash.data(), hash.size());
}

std::string TuyaBridge::hmacSha256(const std::string& key, const std::string& data) const {
    std::vector<uint8_t> keyBytes(key.begin(), key.end());
    std::vector<uint8_t> dataBytes(data.begin(), data.end());
    auto hash = hmac_sha256_impl(keyBytes, dataBytes);
    
    // 转换为大写十六进制
    std::string result = toHexString(hash.data(), hash.size());
    std::transform(result.begin(), result.end(), result.begin(), ::toupper);
    return result;
}

std::string TuyaBridge::toHexString(const unsigned char* data, size_t len) const {
    std::ostringstream oss;
    for (size_t i = 0; i < len; ++i) {
        oss << std::hex << std::setfill('0') << std::setw(2) << static_cast<int>(data[i]);
    }
    return oss.str();
}

Result<std::string, GatewayError> TuyaBridge::doHttpRequest(
    const std::string& method,
    const std::string& url,
    const std::map<std::string, std::string>& headers,
    const std::string& body) {
    
    // 模拟 HTTP 请求实现
    // 实际项目中应使用 libcurl 或其他 HTTP 库
    // 这里返回模拟响应用于测试
    
    (void)method;
    (void)url;
    (void)headers;
    (void)body;
    
    // 模拟成功响应
    json response;
    response["success"] = true;
    response["code"] = 0;
    response["msg"] = "success";
    response["t"] = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    // 根据 URL 返回不同的模拟数据
    if (url.find("/token") != std::string::npos) {
        json result;
        result["access_token"] = "mock_access_token_" + std::to_string(std::time(nullptr));
        result["expire_time"] = 7200;
        result["refresh_token"] = "mock_refresh_token";
        result["uid"] = "mock_uid";
        response["result"] = result;
    } else if (url.find("/devices") != std::string::npos && url.find("/status") == std::string::npos && url.find("/commands") == std::string::npos) {
        json result = json::array();
        // 模拟设备列表
        json device1;
        device1["id"] = "device_001";
        device1["name"] = "智能插座";
        device1["product_id"] = "prod_001";
        device1["model"] = "SP-01";
        device1["online"] = true;
        device1["active_time"] = std::time(nullptr);
        result.push_back(device1);
        
        json device2;
        device2["id"] = "device_002";
        device2["name"] = "智能灯泡";
        device2["product_id"] = "prod_002";
        device2["model"] = "LB-01";
        device2["online"] = true;
        device2["active_time"] = std::time(nullptr);
        result.push_back(device2);
        
        response["result"] = result;
    } else if (url.find("/status") != std::string::npos) {
        json result = json::array();
        // 模拟设备状态
        json dp1;
        dp1["code"] = "switch";
        dp1["value"] = true;
        result.push_back(dp1);
        
        json dp2;
        dp2["code"] = "power";
        dp2["value"] = 120;
        result.push_back(dp2);
        
        response["result"] = result;
    } else if (url.find("/commands") != std::string::npos) {
        response["result"] = true;
    }
    
    return Result<std::string, GatewayError>::ok(response.dump());
}

void registerTuyaBridge() {
    CloudBridgeFactory::instance().registerBridge(
        CloudPlatformType::Tuya,
        []() { return std::make_unique<TuyaBridge>(); }
    );
}

} // namespace gateway

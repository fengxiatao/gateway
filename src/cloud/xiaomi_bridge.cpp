#include "gateway/cloud/xiaomi_bridge.hpp"
#include <nlohmann/json.hpp>
#include <sstream>
#include <iomanip>
#include <cstring>
#include <algorithm>
#include <ctime>

// 复用 SHA256 和 HMAC-SHA256 实现
namespace {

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

    std::vector<uint8_t> msg = data;
    uint64_t bitLen = data.size() * 8;
    msg.push_back(0x80);
    while ((msg.size() % 64) != 56) {
        msg.push_back(0x00);
    }
    for (int i = 7; i >= 0; --i) {
        msg.push_back((bitLen >> (i * 8)) & 0xff);
    }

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

const char base64_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

} // anonymous namespace

namespace gateway {

using json = nlohmann::json;


XiaomiBridge::XiaomiBridge() 
    : rng_(std::random_device{}()) 
{}

XiaomiBridge::~XiaomiBridge() {
    shutdown();
}

Result<void, GatewayError> XiaomiBridge::initialize(const CloudCredentials& credentials) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (credentials.platform != CloudPlatformType::Xiaomi) {
        lastError_ = "Invalid platform type, expected Xiaomi";
        return Result<void, GatewayError>::err(
            GatewayError::configError(lastError_));
    }
    
    if (credentials.accessId.empty() || credentials.accessSecret.empty()) {
        lastError_ = "App ID and App Secret are required";
        return Result<void, GatewayError>::err(
            GatewayError::configError(lastError_));
    }
    
    credentials_ = credentials;
    endpoint_ = XiaomiRegionEndpoint::getEndpoint(credentials.region);
    
    // 登录获取会话
    auto loginResult = login();
    if (!loginResult) {
        return loginResult;
    }
    
    initialized_ = true;
    lastError_.clear();
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> XiaomiBridge::shutdown() {
    stopPolling_ = true;
    
    if (pollThread_ && pollThread_->joinable()) {
        pollThread_->join();
    }
    pollThread_.reset();
    
    std::lock_guard<std::mutex> lock(mutex_);
    initialized_ = false;
    serviceToken_.clear();
    ssecurity_.clear();
    subscribed_ = false;
    stateChangeCallback_ = nullptr;
    
    return Result<void, GatewayError>::ok();
}

bool XiaomiBridge::isInitialized() const {
    return initialized_;
}

Result<void, GatewayError> XiaomiBridge::login() {
    // 小米 IoT API 登录流程
    // 实际项目中需要实现完整的 OAuth 流程
    
    // 模拟登录成功
    userId_ = "mock_user_" + std::to_string(std::time(nullptr));
    serviceToken_ = "mock_service_token_" + std::to_string(std::time(nullptr));
    ssecurity_ = base64Encode("mock_ssecurity_key");
    sessionExpireTime_ = std::chrono::system_clock::now() + std::chrono::hours(24);
    
    return Result<void, GatewayError>::ok();
}

bool XiaomiBridge::isSessionExpired() const {
    return std::chrono::system_clock::now() >= sessionExpireTime_;
}

Result<void, GatewayError> XiaomiBridge::refreshToken() {
    std::lock_guard<std::mutex> lock(mutex_);
    return login();
}

std::string XiaomiBridge::generateNonce() const {
    // 生成随机 nonce: 时间戳 + 随机数
    std::uniform_int_distribution<int> dist(0, 99999);
    int64_t timestamp = std::chrono::duration_cast<std::chrono::minutes>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    std::ostringstream oss;
    oss << dist(rng_) << "_" << timestamp;
    return base64Encode(oss.str());
}

std::string XiaomiBridge::generateSignedNonce(const std::string& nonce) const {
    // signedNonce = base64(sha256(base64decode(ssecurity) + base64decode(nonce)))
    auto ssecurityBytes = base64Decode(ssecurity_);
    auto nonceBytes = base64Decode(nonce);
    
    std::vector<uint8_t> combined;
    combined.insert(combined.end(), ssecurityBytes.begin(), ssecurityBytes.end());
    combined.insert(combined.end(), nonceBytes.begin(), nonceBytes.end());
    
    auto hash = sha256_impl(combined);
    return base64Encode(hash);
}

std::string XiaomiBridge::generateSignature(const std::string& path, const std::string& signedNonce,
                                            const std::string& nonce, const std::string& data) const {
    // signature = base64(hmac_sha256(signedNonce, path + signedNonce + nonce + data))
    std::string message = path + "&" + signedNonce + "&" + nonce + "&data=" + data;
    
    auto signedNonceBytes = base64Decode(signedNonce);
    std::vector<uint8_t> messageBytes(message.begin(), message.end());
    
    auto signature = hmac_sha256_impl(signedNonceBytes, messageBytes);
    return base64Encode(signature);
}

std::string XiaomiBridge::hmacSha256(const std::string& key, const std::string& data) const {
    std::vector<uint8_t> keyBytes(key.begin(), key.end());
    std::vector<uint8_t> dataBytes(data.begin(), data.end());
    auto hash = hmac_sha256_impl(keyBytes, dataBytes);
    return base64Encode(hash);
}

std::string XiaomiBridge::sha256(const std::string& data) const {
    std::vector<uint8_t> input(data.begin(), data.end());
    auto hash = sha256_impl(input);
    return base64Encode(hash);
}

std::string XiaomiBridge::base64Encode(const std::vector<uint8_t>& data) const {
    std::string result;
    int val = 0, valb = -6;
    for (uint8_t c : data) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            result.push_back(base64_chars[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) result.push_back(base64_chars[((val << 8) >> (valb + 8)) & 0x3F]);
    while (result.size() % 4) result.push_back('=');
    return result;
}

std::string XiaomiBridge::base64Encode(const std::string& data) const {
    return base64Encode(std::vector<uint8_t>(data.begin(), data.end()));
}

std::vector<uint8_t> XiaomiBridge::base64Decode(const std::string& encoded) const {
    std::vector<uint8_t> result;
    std::vector<int> T(256, -1);
    for (int i = 0; i < 64; i++) T[base64_chars[i]] = i;
    
    int val = 0, valb = -8;
    for (char c : encoded) {
        if (T[c] == -1) break;
        val = (val << 6) + T[c];
        valb += 6;
        if (valb >= 0) {
            result.push_back(char((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return result;
}


Result<std::vector<CloudDevice>, GatewayError> XiaomiBridge::listDevices() {
    if (!initialized_) {
        return Result<std::vector<CloudDevice>, GatewayError>::err(
            GatewayError::cloudPlatformError("Xiaomi", "Not initialized"));
    }
    
    if (isSessionExpired()) {
        auto refreshResult = refreshToken();
        if (!refreshResult) {
            return Result<std::vector<CloudDevice>, GatewayError>::err(refreshResult.error());
        }
    }
    
    // 小米 IoT API: POST /home/device_list
    json requestData;
    requestData["getVirtualModel"] = false;
    requestData["getHuamiDevices"] = 0;
    
    auto response = httpPost("/home/device_list", requestData.dump());
    if (!response) {
        return Result<std::vector<CloudDevice>, GatewayError>::err(response.error());
    }
    
    if (response.value().code != 0) {
        lastError_ = "Failed to list devices: " + response.value().message;
        return Result<std::vector<CloudDevice>, GatewayError>::err(
            GatewayError::cloudPlatformError("Xiaomi", lastError_));
    }
    
    return parseDeviceList(response.value().result);
}

Result<std::vector<CloudDevice>, GatewayError> XiaomiBridge::parseDeviceList(const std::string& jsonStr) {
    std::vector<CloudDevice> devices;
    
    try {
        auto result = json::parse(jsonStr);
        
        json deviceArray;
        if (result.contains("list")) {
            deviceArray = result["list"];
        } else if (result.is_array()) {
            deviceArray = result;
        } else {
            deviceArray = json::array();
        }
        
        for (const auto& item : deviceArray) {
            CloudDevice device;
            device.deviceId = item.value("did", "");
            device.name = item.value("name", "");
            device.productId = item.value("pid", "");
            device.model = item.value("model", "");
            device.online = item.value("isOnline", false);
            
            // 解析最后活跃时间
            if (item.contains("lastUpdateTs")) {
                int64_t ts = item["lastUpdateTs"].get<int64_t>();
                device.lastActiveTime = std::chrono::system_clock::from_time_t(ts / 1000);
            }
            
            devices.push_back(device);
        }
    } catch (const json::exception& e) {
        lastError_ = std::string("Failed to parse device list: ") + e.what();
        return Result<std::vector<CloudDevice>, GatewayError>::err(
            GatewayError::cloudPlatformError("Xiaomi", lastError_));
    }
    
    return Result<std::vector<CloudDevice>, GatewayError>::ok(devices);
}

Result<DeviceState, GatewayError> XiaomiBridge::getDeviceState(const std::string& deviceId) {
    if (!initialized_) {
        return Result<DeviceState, GatewayError>::err(
            GatewayError::cloudPlatformError("Xiaomi", "Not initialized"));
    }
    
    if (isSessionExpired()) {
        auto refreshResult = refreshToken();
        if (!refreshResult) {
            return Result<DeviceState, GatewayError>::err(refreshResult.error());
        }
    }
    
    // 小米 IoT API: POST /miotspec/prop/get
    json requestData;
    requestData["params"] = json::array();
    
    // 请求常见属性 (siid=2 通常是主服务)
    for (int piid = 1; piid <= 10; ++piid) {
        json prop;
        prop["did"] = deviceId;
        prop["siid"] = 2;
        prop["piid"] = piid;
        requestData["params"].push_back(prop);
    }
    
    auto response = httpPost("/miotspec/prop/get", requestData.dump());
    if (!response) {
        return Result<DeviceState, GatewayError>::err(response.error());
    }
    
    if (response.value().code != 0) {
        lastError_ = "Failed to get device state: " + response.value().message;
        return Result<DeviceState, GatewayError>::err(
            GatewayError::cloudPlatformError("Xiaomi", lastError_));
    }
    
    return parseDeviceState(deviceId, response.value().result);
}

Result<DeviceState, GatewayError> XiaomiBridge::parseDeviceState(
    const std::string& deviceId, const std::string& jsonStr) {
    DeviceState state;
    state.deviceId = deviceId;
    state.timestamp = std::chrono::system_clock::now();
    
    try {
        auto result = json::parse(jsonStr);
        
        json propArray;
        if (result.is_array()) {
            propArray = result;
        } else if (result.contains("result")) {
            propArray = result["result"];
        } else {
            propArray = json::array();
        }
        
        for (const auto& prop : propArray) {
            if (prop.value("code", -1) != 0) continue;
            
            int siid = prop.value("siid", 0);
            int piid = prop.value("piid", 0);
            std::string key = std::to_string(siid) + "." + std::to_string(piid);
            
            if (prop.contains("value")) {
                auto& val = prop["value"];
                if (val.is_boolean()) {
                    state.properties[key] = val.get<bool>();
                } else if (val.is_number_integer()) {
                    state.properties[key] = val.get<int64_t>();
                } else if (val.is_number_float()) {
                    state.properties[key] = val.get<double>();
                } else if (val.is_string()) {
                    state.properties[key] = val.get<std::string>();
                }
            }
        }
    } catch (const json::exception& e) {
        lastError_ = std::string("Failed to parse device state: ") + e.what();
        return Result<DeviceState, GatewayError>::err(
            GatewayError::cloudPlatformError("Xiaomi", lastError_));
    }
    
    return Result<DeviceState, GatewayError>::ok(state);
}

Result<void, GatewayError> XiaomiBridge::controlDevice(
    const std::string& deviceId, const DeviceCommand& command) {
    return controlDeviceBatch(deviceId, {command});
}

Result<void, GatewayError> XiaomiBridge::controlDeviceBatch(
    const std::string& deviceId, const std::vector<DeviceCommand>& commands) {
    if (!initialized_) {
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("Xiaomi", "Not initialized"));
    }
    
    if (isSessionExpired()) {
        auto refreshResult = refreshToken();
        if (!refreshResult) {
            return refreshResult;
        }
    }
    
    // 小米 IoT API: POST /miotspec/prop/set
    json requestData;
    requestData["params"] = json::array();
    
    for (const auto& cmd : commands) {
        json prop;
        prop["did"] = deviceId;
        
        // 解析 commandId 格式: "siid.piid" 或直接使用 siid=2
        size_t dotPos = cmd.commandId.find('.');
        if (dotPos != std::string::npos) {
            prop["siid"] = std::stoi(cmd.commandId.substr(0, dotPos));
            prop["piid"] = std::stoi(cmd.commandId.substr(dotPos + 1));
        } else {
            prop["siid"] = 2;
            prop["piid"] = std::stoi(cmd.commandId);
        }
        
        std::visit([&prop](auto&& arg) {
            prop["value"] = arg;
        }, cmd.value);
        
        requestData["params"].push_back(prop);
    }
    
    auto response = httpPost("/miotspec/prop/set", requestData.dump());
    if (!response) {
        return Result<void, GatewayError>::err(response.error());
    }
    
    if (response.value().code != 0) {
        lastError_ = "Failed to control device: " + response.value().message;
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("Xiaomi", lastError_));
    }
    
    return Result<void, GatewayError>::ok();
}


Result<void, GatewayError> XiaomiBridge::subscribeStateChanges(StateChangeCallback callback) {
    if (!initialized_) {
        return Result<void, GatewayError>::err(
            GatewayError::cloudPlatformError("Xiaomi", "Not initialized"));
    }
    
    stateChangeCallback_ = std::move(callback);
    subscribed_ = true;
    stopPolling_ = false;
    
    // 启动轮询线程
    pollThread_ = std::make_unique<std::thread>([this]() {
        while (!stopPolling_) {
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

Result<void, GatewayError> XiaomiBridge::unsubscribeStateChanges() {
    subscribed_ = false;
    stopPolling_ = true;
    
    if (pollThread_ && pollThread_->joinable()) {
        pollThread_->join();
    }
    pollThread_.reset();
    stateChangeCallback_ = nullptr;
    
    return Result<void, GatewayError>::ok();
}

std::string XiaomiBridge::lastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

Result<XiaomiApiResponse, GatewayError> XiaomiBridge::httpPost(const std::string& path, const std::string& body) {
    std::string nonce = generateNonce();
    std::string signedNonce = generateSignedNonce(nonce);
    std::string signature = generateSignature(path, signedNonce, nonce, body);
    
    std::map<std::string, std::string> headers;
    headers["Content-Type"] = "application/x-www-form-urlencoded";
    headers["x-xiaomi-protocal-flag-cli"] = "PROTOCAL-HTTP2";
    headers["Cookie"] = "userId=" + userId_ + ";serviceToken=" + serviceToken_;
    
    // 构建表单数据
    std::ostringstream formData;
    formData << "_nonce=" << nonce
             << "&data=" << body
             << "&signature=" << signature;
    
    auto result = doHttpRequest("POST", endpoint_ + path, headers, formData.str());
    if (!result) {
        return Result<XiaomiApiResponse, GatewayError>::err(result.error());
    }
    
    XiaomiApiResponse response;
    try {
        auto j = json::parse(result.value());
        response.code = j.value("code", -1);
        response.message = j.value("message", "");
        
        if (j.contains("result")) {
            if (j["result"].is_string()) {
                response.result = j["result"].get<std::string>();
            } else {
                response.result = j["result"].dump();
            }
        }
    } catch (const json::exception& e) {
        return Result<XiaomiApiResponse, GatewayError>::err(
            GatewayError::cloudPlatformError("Xiaomi", std::string("JSON parse error: ") + e.what()));
    }
    
    return Result<XiaomiApiResponse, GatewayError>::ok(response);
}

Result<std::string, GatewayError> XiaomiBridge::doHttpRequest(
    const std::string& method,
    const std::string& url,
    const std::map<std::string, std::string>& headers,
    const std::string& body) {
    
    (void)method;
    (void)url;
    (void)headers;
    (void)body;
    
    // 模拟成功响应
    json response;
    response["code"] = 0;
    response["message"] = "ok";
    
    // 根据 URL 返回不同的模拟数据
    if (url.find("/device_list") != std::string::npos) {
        json result;
        result["list"] = json::array();
        
        json device1;
        device1["did"] = "xiaomi_device_001";
        device1["name"] = "小米智能插座";
        device1["pid"] = "chuangmi.plug.m1";
        device1["model"] = "chuangmi.plug.m1";
        device1["isOnline"] = true;
        device1["lastUpdateTs"] = std::time(nullptr) * 1000;
        result["list"].push_back(device1);
        
        json device2;
        device2["did"] = "xiaomi_device_002";
        device2["name"] = "米家台灯";
        device2["pid"] = "yeelink.light.lamp1";
        device2["model"] = "yeelink.light.lamp1";
        device2["isOnline"] = true;
        device2["lastUpdateTs"] = std::time(nullptr) * 1000;
        result["list"].push_back(device2);
        
        response["result"] = result;
    } else if (url.find("/prop/get") != std::string::npos) {
        json result = json::array();
        
        json prop1;
        prop1["did"] = "xiaomi_device_001";
        prop1["siid"] = 2;
        prop1["piid"] = 1;
        prop1["code"] = 0;
        prop1["value"] = true;
        result.push_back(prop1);
        
        json prop2;
        prop2["did"] = "xiaomi_device_001";
        prop2["siid"] = 2;
        prop2["piid"] = 2;
        prop2["code"] = 0;
        prop2["value"] = 220;
        result.push_back(prop2);
        
        response["result"] = result;
    } else if (url.find("/prop/set") != std::string::npos) {
        json result = json::array();
        json setResult;
        setResult["code"] = 0;
        result.push_back(setResult);
        response["result"] = result;
    }
    
    return Result<std::string, GatewayError>::ok(response.dump());
}

void registerXiaomiBridge() {
    CloudBridgeFactory::instance().registerBridge(
        CloudPlatformType::Xiaomi,
        []() { return std::make_unique<XiaomiBridge>(); }
    );
}

} // namespace gateway

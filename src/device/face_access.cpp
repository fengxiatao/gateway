#include "gateway/device/face_access.hpp"

// Note: 实际实现需要 libcurl 进行 HTTP 请求
// 这里提供框架实现，实际使用时需要集成 HTTP 客户端库

namespace gateway {

FaceAccessController::FaceAccessController(const std::string& deviceId)
    : deviceId_(deviceId)
{
}

FaceAccessController::~FaceAccessController() {
    stop();
}

Result<void, GatewayError> FaceAccessController::initialize(const nlohmann::json& config) {
    try {
        if (config.contains("host")) {
            host_ = config["host"].get<std::string>();
        }
        if (config.contains("port")) {
            port_ = config["port"].get<uint16_t>();
        }
        if (config.contains("username")) {
            username_ = config["username"].get<std::string>();
        }
        if (config.contains("password")) {
            password_ = config["password"].get<std::string>();
        }
        if (config.contains("api_type")) {
            apiType_ = config["api_type"].get<std::string>();
        }
        
        return Result<void, GatewayError>::ok();
    } catch (const std::exception& e) {
        return Result<void, GatewayError>::err(
            GatewayError::configError(std::string("Failed to parse config: ") + e.what()));
    }
}

Result<void, GatewayError> FaceAccessController::start() {
    if (running_) {
        return Result<void, GatewayError>::ok();
    }
    
    // 测试连接
    auto result = poll();
    if (result.is_ok()) {
        updateCommunicationSuccess();
    } else {
        updateCommunicationError(result.error().message());
    }
    
    running_ = true;
    return Result<void, GatewayError>::ok();
}

void FaceAccessController::stop() {
    running_ = false;
}

DeviceDriverStatus FaceAccessController::status() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return status_;
}

Result<void, GatewayError> FaceAccessController::poll() {
    if (!running_ && state_.isOnline) {
        // 首次轮询时允许
    }
    
    // 获取设备状态
    auto statusResult = httpGet("/api/v1/device/status");
    if (!statusResult.is_ok()) {
        updateCommunicationError(statusResult.error().message());
        return Result<void, GatewayError>::err(statusResult.error());
    }
    
    // 轮询事件
    auto eventResult = pollEvents();
    if (!eventResult.is_ok()) {
        // 事件轮询失败不影响设备状态
    }
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

nlohmann::json FaceAccessController::getState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    
    nlohmann::json state;
    state["device_id"] = deviceId_;
    state["device_type"] = "face_access";
    state["host"] = host_;
    state["port"] = port_;
    state["api_type"] = apiType_;
    state["is_online"] = status_.isOnline;
    
    state["door_open"] = state_.doorOpen;
    state["today_pass_count"] = state_.todayPassCount;
    state["registered_face_count"] = state_.registeredFaceCount;
    state["last_user_id"] = state_.lastUserId;
    state["last_user_name"] = state_.lastUserName;
    
    return state;
}

Result<void, GatewayError> FaceAccessController::openDoor() {
    nlohmann::json body;
    body["command"] = "open";
    
    auto result = httpPost("/api/v1/door/control", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.doorOpen = true;
    }
    
    // 发送事件
    AccessEvent event;
    event.type = AccessEventType::DoorOpened;
    event.timestamp = std::chrono::system_clock::now();
    notifyEvent(event);
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> FaceAccessController::closeDoor() {
    nlohmann::json body;
    body["command"] = "close";
    
    auto result = httpPost("/api/v1/door/control", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.doorOpen = false;
    }
    
    // 发送事件
    AccessEvent event;
    event.type = AccessEventType::DoorClosed;
    event.timestamp = std::chrono::system_clock::now();
    notifyEvent(event);
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> FaceAccessController::setAlwaysOpen(bool enable) {
    nlohmann::json body;
    body["always_open"] = enable;
    
    auto result = httpPut("/api/v1/door/config", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> FaceAccessController::triggerAlarm() {
    nlohmann::json body;
    body["command"] = "alarm";
    
    auto result = httpPost("/api/v1/alarm/trigger", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    AccessEvent event;
    event.type = AccessEventType::Alarm;
    event.timestamp = std::chrono::system_clock::now();
    notifyEvent(event);
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> FaceAccessController::clearAlarm() {
    nlohmann::json body;
    body["command"] = "clear";
    
    auto result = httpPost("/api/v1/alarm/clear", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> FaceAccessController::addFace(
    const std::string& userId,
    const std::string& userName,
    const std::string& faceImageBase64) {
    
    nlohmann::json body;
    body["user_id"] = userId;
    body["user_name"] = userName;
    body["face_image"] = faceImageBase64;
    
    auto result = httpPost("/api/v1/face/add", body);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.registeredFaceCount++;
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> FaceAccessController::deleteFace(const std::string& userId) {
    auto result = httpDelete("/api/v1/face/" + userId);
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (state_.registeredFaceCount > 0) {
            state_.registeredFaceCount--;
        }
    }
    
    return Result<void, GatewayError>::ok();
}

Result<std::vector<std::pair<std::string, std::string>>, GatewayError> FaceAccessController::listFaces() {
    auto result = httpGet("/api/v1/face/list");
    if (!result.is_ok()) {
        return Result<std::vector<std::pair<std::string, std::string>>, GatewayError>::err(result.error());
    }
    
    std::vector<std::pair<std::string, std::string>> faces;
    
    try {
        auto& data = result.value();
        if (data.contains("faces") && data["faces"].is_array()) {
            for (auto& face : data["faces"]) {
                std::string userId = face.value("user_id", "");
                std::string userName = face.value("user_name", "");
                faces.emplace_back(userId, userName);
            }
        }
    } catch (...) {
        // 解析失败，返回空列表
    }
    
    return Result<std::vector<std::pair<std::string, std::string>>, GatewayError>::ok(std::move(faces));
}

Result<void, GatewayError> FaceAccessController::clearAllFaces() {
    auto result = httpDelete("/api/v1/face/all");
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.registeredFaceCount = 0;
    }
    
    return Result<void, GatewayError>::ok();
}

uint64_t FaceAccessController::subscribeEvent(AccessEventCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    uint64_t id = nextCallbackId_++;
    eventCallbacks_[id] = std::move(callback);
    return id;
}

void FaceAccessController::unsubscribeEvent(uint64_t subscriptionId) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    eventCallbacks_.erase(subscriptionId);
}

std::vector<AccessEvent> FaceAccessController::getRecentEvents(size_t count) const {
    std::lock_guard<std::mutex> lock(eventMutex_);
    
    std::vector<AccessEvent> events;
    size_t actualCount = std::min(count, eventHistory_.size());
    
    for (size_t i = 0; i < actualCount; ++i) {
        events.push_back(eventHistory_[eventHistory_.size() - 1 - i]);
    }
    
    return events;
}

FaceAccessState FaceAccessController::getAccessState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_;
}

bool FaceAccessController::isDoorOpen() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.doorOpen;
}

uint32_t FaceAccessController::getTodayPassCount() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.todayPassCount;
}

void FaceAccessController::setCredentials(const std::string& username, const std::string& password) {
    username_ = username;
    password_ = password;
}

Result<nlohmann::json, GatewayError> FaceAccessController::httpGet(const std::string& path) {
    // TODO: 实际实现需要使用 libcurl 或其他 HTTP 客户端库
    // 这里提供模拟实现
    
    (void)path;  // 避免未使用警告
    
    // 模拟返回
    nlohmann::json response;
    response["status"] = "ok";
    response["door_open"] = false;
    response["today_pass_count"] = 42;
    response["registered_face_count"] = 100;
    
    return Result<nlohmann::json, GatewayError>::ok(response);
}

Result<nlohmann::json, GatewayError> FaceAccessController::httpPost(const std::string& path, const nlohmann::json& body) {
    // TODO: 实际实现需要使用 libcurl
    (void)path;
    (void)body;
    
    nlohmann::json response;
    response["status"] = "ok";
    
    return Result<nlohmann::json, GatewayError>::ok(response);
}

Result<nlohmann::json, GatewayError> FaceAccessController::httpPut(const std::string& path, const nlohmann::json& body) {
    // TODO: 实际实现需要使用 libcurl
    (void)path;
    (void)body;
    
    nlohmann::json response;
    response["status"] = "ok";
    
    return Result<nlohmann::json, GatewayError>::ok(response);
}

Result<nlohmann::json, GatewayError> FaceAccessController::httpDelete(const std::string& path) {
    // TODO: 实际实现需要使用 libcurl
    (void)path;
    
    nlohmann::json response;
    response["status"] = "ok";
    
    return Result<nlohmann::json, GatewayError>::ok(response);
}

std::string FaceAccessController::buildUrl(const std::string& path) {
    return "http://" + host_ + ":" + std::to_string(port_) + path;
}

Result<void, GatewayError> FaceAccessController::pollEvents() {
    auto result = httpGet("/api/v1/events/poll");
    if (!result.is_ok()) {
        return Result<void, GatewayError>::err(result.error());
    }
    
    try {
        auto& data = result.value();
        if (data.contains("events") && data["events"].is_array()) {
            for (auto& eventData : data["events"]) {
                AccessEvent event;
                
                std::string typeStr = eventData.value("type", "");
                if (typeStr == "face_recognized") {
                    event.type = AccessEventType::FaceRecognized;
                    event.userId = eventData.value("user_id", "");
                    event.userName = eventData.value("user_name", "");
                    event.confidence = eventData.value("confidence", 0.0);
                    
                    // 更新状态
                    {
                        std::lock_guard<std::mutex> lock(stateMutex_);
                        state_.todayPassCount++;
                        state_.lastUserId = event.userId;
                        state_.lastUserName = event.userName;
                        state_.lastEvent = std::chrono::system_clock::now();
                    }
                } else if (typeStr == "face_unknown") {
                    event.type = AccessEventType::FaceUnknown;
                }
                
                event.timestamp = std::chrono::system_clock::now();
                event.imageUrl = eventData.value("image_url", "");
                
                notifyEvent(event);
            }
        }
    } catch (...) {
        // 解析失败
    }
    
    return Result<void, GatewayError>::ok();
}

void FaceAccessController::notifyEvent(const AccessEvent& event) {
    // 添加到历史
    {
        std::lock_guard<std::mutex> lock(eventMutex_);
        eventHistory_.push_back(event);
        while (eventHistory_.size() > MAX_EVENT_HISTORY) {
            eventHistory_.pop_front();
        }
    }
    
    // 通知订阅者
    std::lock_guard<std::mutex> lock(callbackMutex_);
    for (const auto& [_, callback] : eventCallbacks_) {
        if (callback) {
            try {
                callback(event);
            } catch (...) {
                // 忽略回调异常
            }
        }
    }
}

void FaceAccessController::updateCommunicationSuccess() {
    std::lock_guard<std::mutex> lock(stateMutex_);
    status_.isOnline = true;
    status_.lastCommunication = std::chrono::system_clock::now();
    status_.lastError.clear();
    state_.isOnline = true;
}

void FaceAccessController::updateCommunicationError(const std::string& error) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    status_.errorCount++;
    status_.lastError = error;
    
    if (status_.errorCount >= 3) {
        status_.isOnline = false;
        state_.isOnline = false;
    }
}

} // namespace gateway

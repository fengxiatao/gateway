#include "gateway/api/production_api.hpp"
#include <nlohmann/json.hpp>
#include <sstream>
#include <iomanip>

namespace gateway {

using json = nlohmann::json;

// ==================== WebSocketManager ====================

void WebSocketManager::addClient(const std::string& clientId) {
    std::lock_guard<std::mutex> lock(mutex_);
    clients_.insert(clientId);
}

void WebSocketManager::removeClient(const std::string& clientId) {
    std::lock_guard<std::mutex> lock(mutex_);
    clients_.erase(clientId);
}

void WebSocketManager::broadcast(const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (sendCallback_) {
        for (const auto& clientId : clients_) {
            sendCallback_(clientId, message);
        }
    }
}

void WebSocketManager::send(const std::string& clientId, const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (sendCallback_) {
        sendCallback_(clientId, message);
    }
}

// ==================== ProductionApiHandler ====================

ProductionApiHandler::ProductionApiHandler() {
    controller_ = std::make_unique<ProductionDoorController>();
}

ProductionApiHandler::~ProductionApiHandler() {
    stop();
}

Result<void, GatewayError> ProductionApiHandler::initialize(const ProductionDoorConfig& config) {
    auto result = controller_->initialize(config);
    if (!result.is_ok()) {
        return result;
    }
    
    // 设置回调
    controller_->setStateChangeCallback(
        [this](uint8_t ch, const DoorChannelState& state) { onStateChange(ch, state); });
    controller_->setAlarmCallback(
        [this](const AlarmRecord& alarm) { onAlarm(alarm); });
    controller_->setConnectionCallback(
        [this](bool conn, const std::string& msg) { onConnectionChange(conn, msg); });
    controller_->setLogCallback(
        [this](const OperationLog& log) { onLog(log); });
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> ProductionApiHandler::start() {
    return controller_->start();
}

void ProductionApiHandler::stop() {
    if (controller_) {
        controller_->stop();
    }
}

void ProductionApiHandler::registerRoutes(IHttpServer* server) {
    if (!server) return;
    
    // 认证
    server->addRoute(HttpMethod::POST, "/api/v1/auth/login",
        [this](const HttpRequest& req) { return handleLogin(req); });
    server->addRoute(HttpMethod::POST, "/api/v1/auth/logout",
        [this](const HttpRequest& req) { return handleLogout(req); });
    server->addRoute(HttpMethod::GET, "/api/v1/auth/validate",
        [this](const HttpRequest& req) { return handleValidateToken(req); });
    server->addRoute(HttpMethod::POST, "/api/v1/auth/password",
        [this](const HttpRequest& req) { return handleChangePassword(req); });
    server->addRoute(HttpMethod::GET, "/api/v1/users",
        [this](const HttpRequest& req) { return handleGetUsers(req); });
    server->addRoute(HttpMethod::POST, "/api/v1/users",
        [this](const HttpRequest& req) { return handleCreateUser(req); });
    
    // 门禁控制
    server->addRoute(HttpMethod::POST, "/api/v1/door/unlock",
        [this](const HttpRequest& req) { return handleUnlock(req); });
    server->addRoute(HttpMethod::POST, "/api/v1/door/lock",
        [this](const HttpRequest& req) { return handleForceLock(req); });
    server->addRoute(HttpMethod::POST, "/api/v1/door/fire-emergency",
        [this](const HttpRequest& req) { return handleFireEmergency(req); });
    server->addRoute(HttpMethod::POST, "/api/v1/door/lock-all",
        [this](const HttpRequest& req) { return handleLockAll(req); });
    
    // 状态查询
    server->addRoute(HttpMethod::GET, "/api/v1/door/status",
        [this](const HttpRequest& req) { return handleGetStatus(req); });
    server->addRoute(HttpMethod::GET, "/api/v1/door/channel",
        [this](const HttpRequest& req) { return handleGetChannelState(req); });
    server->addRoute(HttpMethod::GET, "/api/v1/door/channels",
        [this](const HttpRequest& req) { return handleGetAllStates(req); });
    server->addRoute(HttpMethod::GET, "/api/v1/system/status",
        [this](const HttpRequest& req) { return handleGetSystemStatus(req); });
    
    // 告警
    server->addRoute(HttpMethod::GET, "/api/v1/alarms/active",
        [this](const HttpRequest& req) { return handleGetActiveAlarms(req); });
    server->addRoute(HttpMethod::GET, "/api/v1/alarms/history",
        [this](const HttpRequest& req) { return handleGetAlarmHistory(req); });
    server->addRoute(HttpMethod::POST, "/api/v1/alarms/acknowledge",
        [this](const HttpRequest& req) { return handleAcknowledgeAlarm(req); });
    
    // 日志
    server->addRoute(HttpMethod::GET, "/api/v1/logs",
        [this](const HttpRequest& req) { return handleGetLogs(req); });
}

// ==================== 认证相关 API ====================

HttpResponse ProductionApiHandler::handleLogin(const HttpRequest& request) {
    try {
        json body = json::parse(request.body);
        std::string username = body.value("username", "");
        std::string password = body.value("password", "");
        
        auto result = controller_->login(username, password, getClientIp(request));
        
        if (result.is_ok()) {
            json response;
            response["success"] = true;
            response["token"] = result.value();
            response["message"] = "登录成功";
            return makeJsonResponse(200, response);
        } else {
            return makeErrorResponse(401, result.error().message());
        }
    } catch (const std::exception& e) {
        return makeErrorResponse(400, std::string("Invalid request: ") + e.what());
    }
}

HttpResponse ProductionApiHandler::handleLogout(const HttpRequest& request) {
    auto authResult = authenticateRequest(request);
    if (authResult.is_ok()) {
        std::string token = request.headers.count("Authorization") ? 
            request.headers.at("Authorization") : "";
        if (token.find("Bearer ") == 0) {
            token = token.substr(7);
        }
        controller_->logout(token);
    }
    
    json response;
    response["success"] = true;
    response["message"] = "已登出";
    return makeJsonResponse(200, response);
}

HttpResponse ProductionApiHandler::handleValidateToken(const HttpRequest& request) {
    auto result = authenticateRequest(request);
    
    if (result.is_ok()) {
        json response;
        response["success"] = true;
        response["user"]["id"] = result.value().id;
        response["user"]["username"] = result.value().username;
        response["user"]["role"] = result.value().role;
        return makeJsonResponse(200, response);
    } else {
        return makeErrorResponse(401, result.error().message());
    }
}

HttpResponse ProductionApiHandler::handleChangePassword(const HttpRequest& request) {
    auto authResult = authenticateRequest(request);
    if (!authResult.is_ok()) {
        return makeErrorResponse(401, authResult.error().message());
    }
    
    try {
        json body = json::parse(request.body);
        std::string oldPassword = body.value("oldPassword", "");
        std::string newPassword = body.value("newPassword", "");
        
        auto result = controller_->changePassword(authResult.value().id, oldPassword, newPassword);
        
        if (result.is_ok()) {
            json response;
            response["success"] = true;
            response["message"] = "密码修改成功";
            return makeJsonResponse(200, response);
        } else {
            return makeErrorResponse(400, result.error().message());
        }
    } catch (const std::exception& e) {
        return makeErrorResponse(400, std::string("Invalid request: ") + e.what());
    }
}

HttpResponse ProductionApiHandler::handleGetUsers(const HttpRequest& request) {
    auto authResult = authenticateRequest(request);
    if (!authResult.is_ok()) {
        return makeErrorResponse(401, authResult.error().message());
    }
    
    if (authResult.value().role != "admin") {
        return makeErrorResponse(403, "权限不足");
    }
    
    auto users = controller_->getUsers();
    
    json response;
    response["success"] = true;
    response["users"] = json::array();
    
    for (const auto& user : users) {
        json u;
        u["id"] = user.id;
        u["username"] = user.username;
        u["role"] = user.role;
        u["enabled"] = user.enabled;
        response["users"].push_back(u);
    }
    
    return makeJsonResponse(200, response);
}

HttpResponse ProductionApiHandler::handleCreateUser(const HttpRequest& request) {
    auto authResult = authenticateRequest(request);
    if (!authResult.is_ok()) {
        return makeErrorResponse(401, authResult.error().message());
    }
    
    if (authResult.value().role != "admin") {
        return makeErrorResponse(403, "权限不足");
    }
    
    try {
        json body = json::parse(request.body);
        std::string username = body.value("username", "");
        std::string password = body.value("password", "");
        std::string role = body.value("role", "operator");
        
        auto result = controller_->createUser(username, password, role, authResult.value().id);
        
        if (result.is_ok()) {
            json response;
            response["success"] = true;
            response["message"] = "用户创建成功";
            return makeJsonResponse(201, response);
        } else {
            return makeErrorResponse(400, result.error().message());
        }
    } catch (const std::exception& e) {
        return makeErrorResponse(400, std::string("Invalid request: ") + e.what());
    }
}

// ==================== 门禁控制 API ====================

HttpResponse ProductionApiHandler::handleUnlock(const HttpRequest& request) {
    auto authResult = authenticateRequest(request);
    if (!authResult.is_ok()) {
        return makeErrorResponse(401, authResult.error().message());
    }
    
    try {
        json body = json::parse(request.body);
        uint8_t channel = body.value("channel", 0);
        uint32_t durationMs = body.value("durationMs", 0);
        
        auto result = controller_->unlock(channel, authResult.value().id, 
                                          durationMs, getClientIp(request));
        
        if (result.is_ok()) {
            json response;
            response["success"] = true;
            response["channel"] = channel;
            response["message"] = "开锁成功";
            return makeJsonResponse(200, response);
        } else {
            return makeErrorResponse(400, result.error().message());
        }
    } catch (const std::exception& e) {
        return makeErrorResponse(400, std::string("Invalid request: ") + e.what());
    }
}

HttpResponse ProductionApiHandler::handleForceLock(const HttpRequest& request) {
    auto authResult = authenticateRequest(request);
    if (!authResult.is_ok()) {
        return makeErrorResponse(401, authResult.error().message());
    }
    
    try {
        json body = json::parse(request.body);
        uint8_t channel = body.value("channel", 0);
        
        auto result = controller_->forceLock(channel, authResult.value().id, getClientIp(request));
        
        if (result.is_ok()) {
            json response;
            response["success"] = true;
            response["channel"] = channel;
            response["message"] = "强制锁定成功";
            return makeJsonResponse(200, response);
        } else {
            return makeErrorResponse(400, result.error().message());
        }
    } catch (const std::exception& e) {
        return makeErrorResponse(400, std::string("Invalid request: ") + e.what());
    }
}

HttpResponse ProductionApiHandler::handleFireEmergency(const HttpRequest& request) {
    auto authResult = authenticateRequest(request);
    if (!authResult.is_ok()) {
        return makeErrorResponse(401, authResult.error().message());
    }
    
    // 消防联动需要管理员权限
    if (authResult.value().role != "admin") {
        return makeErrorResponse(403, "消防联动需要管理员权限");
    }
    
    auto result = controller_->fireEmergencyUnlock(authResult.value().id, getClientIp(request));
    
    if (result.is_ok()) {
        json response;
        response["success"] = true;
        response["message"] = "消防联动已执行，所有门禁已开启";
        return makeJsonResponse(200, response);
    } else {
        return makeErrorResponse(500, result.error().message());
    }
}

HttpResponse ProductionApiHandler::handleLockAll(const HttpRequest& request) {
    auto authResult = authenticateRequest(request);
    if (!authResult.is_ok()) {
        return makeErrorResponse(401, authResult.error().message());
    }
    
    auto result = controller_->lockAll(authResult.value().id, getClientIp(request));
    
    if (result.is_ok()) {
        json response;
        response["success"] = true;
        response["message"] = "全部门禁已锁定";
        return makeJsonResponse(200, response);
    } else {
        return makeErrorResponse(500, result.error().message());
    }
}

// ==================== 状态查询 API ====================

HttpResponse ProductionApiHandler::handleGetStatus(const HttpRequest& request) {
    // 状态查询不需要认证
    auto systemStatus = controller_->getSystemStatus();
    auto channelStates = controller_->getAllChannelStates();
    
    json response;
    response["success"] = true;
    response["connected"] = systemStatus.connected;
    response["relayVersion"] = systemStatus.relayVersion;
    response["totalUnlockCount"] = systemStatus.totalUnlockCount;
    response["failedUnlockCount"] = systemStatus.failedUnlockCount;
    
    response["channels"] = json::array();
    for (const auto& state : channelStates) {
        json ch;
        ch["channel"] = state.channel;
        ch["name"] = state.name;
        ch["relayOn"] = state.relayOn;
        ch["doorSensorOpen"] = state.doorSensorOpen;
        ch["inCooldown"] = state.inCooldown;
        ch["cooldownRemainingSec"] = state.cooldownRemainingSec;
        ch["todayUnlockCount"] = state.todayUnlockCount;
        response["channels"].push_back(ch);
    }
    
    return makeJsonResponse(200, response);
}

HttpResponse ProductionApiHandler::handleGetChannelState(const HttpRequest& request) {
    uint8_t channel = 0;
    std::string channelParam = request.getQuery("channel");
    if (!channelParam.empty()) {
        channel = std::stoi(channelParam);
    }
    
    auto state = controller_->getChannelState(channel);
    
    json response;
    response["success"] = true;
    response["channel"] = state.channel;
    response["name"] = state.name;
    response["relayOn"] = state.relayOn;
    response["doorSensorOpen"] = state.doorSensorOpen;
    response["inCooldown"] = state.inCooldown;
    response["cooldownRemainingSec"] = state.cooldownRemainingSec;
    response["todayUnlockCount"] = state.todayUnlockCount;
    response["errorCount"] = state.errorCount;
    
    return makeJsonResponse(200, response);
}

HttpResponse ProductionApiHandler::handleGetAllStates(const HttpRequest& request) {
    auto states = controller_->getAllChannelStates();
    
    json response;
    response["success"] = true;
    response["channels"] = json::array();
    
    for (const auto& state : states) {
        json ch;
        ch["channel"] = state.channel;
        ch["name"] = state.name;
        ch["relayOn"] = state.relayOn;
        ch["doorSensorOpen"] = state.doorSensorOpen;
        ch["inCooldown"] = state.inCooldown;
        ch["cooldownRemainingSec"] = state.cooldownRemainingSec;
        ch["todayUnlockCount"] = state.todayUnlockCount;
        ch["errorCount"] = state.errorCount;
        response["channels"].push_back(ch);
    }
    
    return makeJsonResponse(200, response);
}

HttpResponse ProductionApiHandler::handleGetSystemStatus(const HttpRequest& request) {
    auto status = controller_->getSystemStatus();
    
    json response;
    response["success"] = true;
    response["connected"] = status.connected;
    response["relayVersion"] = status.relayVersion;
    response["totalUnlockCount"] = status.totalUnlockCount;
    response["failedUnlockCount"] = status.failedUnlockCount;
    response["reconnectCount"] = status.reconnectCount;
    response["wsClients"] = wsManager_.clientCount();
    
    return makeJsonResponse(200, response);
}

// ==================== 告警管理 API ====================

HttpResponse ProductionApiHandler::handleGetActiveAlarms(const HttpRequest& request) {
    auto alarms = controller_->getActiveAlarms();
    
    json response;
    response["success"] = true;
    response["alarms"] = json::array();
    
    for (const auto& alarm : alarms) {
        json a;
        a["id"] = alarm.id;
        a["channel"] = alarm.channel;
        a["message"] = alarm.message;
        a["acknowledged"] = alarm.acknowledged;
        response["alarms"].push_back(a);
    }
    
    return makeJsonResponse(200, response);
}

HttpResponse ProductionApiHandler::handleGetAlarmHistory(const HttpRequest& request) {
    uint32_t limit = 100;
    std::string limitParam = request.getQuery("limit");
    if (!limitParam.empty()) {
        limit = std::stoi(limitParam);
    }
    
    auto alarms = controller_->getAlarmHistory(limit);
    
    json response;
    response["success"] = true;
    response["alarms"] = json::array();
    
    for (const auto& alarm : alarms) {
        json a;
        a["id"] = alarm.id;
        a["channel"] = alarm.channel;
        a["message"] = alarm.message;
        a["acknowledged"] = alarm.acknowledged;
        response["alarms"].push_back(a);
    }
    
    return makeJsonResponse(200, response);
}

HttpResponse ProductionApiHandler::handleAcknowledgeAlarm(const HttpRequest& request) {
    auto authResult = authenticateRequest(request);
    if (!authResult.is_ok()) {
        return makeErrorResponse(401, authResult.error().message());
    }
    
    try {
        json body = json::parse(request.body);
        uint64_t alarmId = body.value("alarmId", 0ULL);
        
        controller_->acknowledgeAlarm(alarmId, authResult.value().id);
        
        json response;
        response["success"] = true;
        response["message"] = "告警已确认";
        return makeJsonResponse(200, response);
    } catch (const std::exception& e) {
        return makeErrorResponse(400, std::string("Invalid request: ") + e.what());
    }
}

// ==================== 日志查询 API ====================

HttpResponse ProductionApiHandler::handleGetLogs(const HttpRequest& request) {
    auto authResult = authenticateRequest(request);
    if (!authResult.is_ok()) {
        return makeErrorResponse(401, authResult.error().message());
    }
    
    uint32_t limit = 100;
    std::string limitParam = request.getQuery("limit");
    if (!limitParam.empty()) {
        limit = std::stoi(limitParam);
    }
    
    auto logs = controller_->getOperationLogs(limit);
    
    json response;
    response["success"] = true;
    response["logs"] = json::array();
    
    for (const auto& log : logs) {
        json l;
        l["id"] = log.id;
        l["userId"] = log.userId;
        l["action"] = log.action;
        l["channel"] = log.channel;
        l["success"] = log.success;
        l["detail"] = log.detail;
        l["ipAddress"] = log.ipAddress;
        response["logs"].push_back(l);
    }
    
    return makeJsonResponse(200, response);
}

// ==================== 辅助方法 ====================

HttpResponse ProductionApiHandler::makeJsonResponse(int code, const nlohmann::json& data) {
    HttpResponse response;
    response.statusCode = code;
    response.body = data.dump();
    response.headers["Content-Type"] = "application/json";
    return response;
}

HttpResponse ProductionApiHandler::makeErrorResponse(int code, const std::string& error) {
    json data;
    data["success"] = false;
    data["error"] = error;
    return makeJsonResponse(code, data);
}

Result<User, GatewayError> ProductionApiHandler::authenticateRequest(const HttpRequest& request) {
    std::string token;
    
    if (request.headers.count("Authorization")) {
        token = request.headers.at("Authorization");
        if (token.find("Bearer ") == 0) {
            token = token.substr(7);
        }
    }
    
    if (token.empty()) {
        return Result<User, GatewayError>::err(
            GatewayError::authenticationError("未提供认证Token"));
    }
    
    return controller_->validateToken(token);
}

std::string ProductionApiHandler::getClientIp(const HttpRequest& request) {
    if (request.headers.count("X-Forwarded-For")) {
        return request.headers.at("X-Forwarded-For");
    }
    if (request.headers.count("X-Real-IP")) {
        return request.headers.at("X-Real-IP");
    }
    return request.clientIp;
}

// ==================== 回调处理 (WebSocket 推送) ====================

void ProductionApiHandler::onStateChange(uint8_t channel, const DoorChannelState& state) {
    json msg;
    msg["type"] = "state_change";
    msg["channel"] = channel;
    msg["name"] = state.name;
    msg["relayOn"] = state.relayOn;
    msg["doorSensorOpen"] = state.doorSensorOpen;
    msg["inCooldown"] = state.inCooldown;
    msg["cooldownRemainingSec"] = state.cooldownRemainingSec;
    
    wsManager_.broadcast(msg.dump());
}

void ProductionApiHandler::onAlarm(const AlarmRecord& alarm) {
    json msg;
    msg["type"] = "alarm";
    msg["id"] = alarm.id;
    msg["channel"] = alarm.channel;
    msg["message"] = alarm.message;
    msg["acknowledged"] = alarm.acknowledged;
    
    wsManager_.broadcast(msg.dump());
}

void ProductionApiHandler::onConnectionChange(bool connected, const std::string& message) {
    json msg;
    msg["type"] = "connection";
    msg["connected"] = connected;
    msg["message"] = message;
    
    wsManager_.broadcast(msg.dump());
}

void ProductionApiHandler::onLog(const OperationLog& log) {
    json msg;
    msg["type"] = "log";
    msg["id"] = log.id;
    msg["userId"] = log.userId;
    msg["action"] = log.action;
    msg["channel"] = log.channel;
    msg["success"] = log.success;
    msg["detail"] = log.detail;
    
    wsManager_.broadcast(msg.dump());
}

} // namespace gateway

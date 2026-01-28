#pragma once

/**
 * @file production_api.hpp
 * @brief 生产级门禁 REST API + WebSocket 推送
 */

#include "gateway/api/http_server.hpp"
#include "gateway/device/production_door_controller.hpp"
#include <memory>
#include <mutex>
#include <set>
#include <functional>

namespace gateway {

/**
 * @brief WebSocket 连接管理
 */
class WebSocketManager {
public:
    using SendCallback = std::function<void(const std::string& clientId, const std::string& message)>;
    
    void addClient(const std::string& clientId);
    void removeClient(const std::string& clientId);
    void broadcast(const std::string& message);
    void send(const std::string& clientId, const std::string& message);
    
    void setSendCallback(SendCallback callback) { sendCallback_ = callback; }
    size_t clientCount() const { return clients_.size(); }
    
private:
    std::set<std::string> clients_;
    std::mutex mutex_;
    SendCallback sendCallback_;
};

/**
 * @brief 生产级门禁 API 处理器
 */
class ProductionApiHandler {
public:
    ProductionApiHandler();
    ~ProductionApiHandler();
    
    /**
     * @brief 初始化
     */
    Result<void, GatewayError> initialize(const ProductionDoorConfig& config);
    
    /**
     * @brief 启动服务
     */
    Result<void, GatewayError> start();
    
    /**
     * @brief 停止服务
     */
    void stop();
    
    /**
     * @brief 注册 API 路由
     */
    void registerRoutes(IHttpServer* server);
    
    /**
     * @brief 获取 WebSocket 管理器
     */
    WebSocketManager& getWebSocketManager() { return wsManager_; }
    
    // ==================== 认证相关 API ====================
    
    HttpResponse handleLogin(const HttpRequest& request);
    HttpResponse handleLogout(const HttpRequest& request);
    HttpResponse handleValidateToken(const HttpRequest& request);
    HttpResponse handleChangePassword(const HttpRequest& request);
    HttpResponse handleGetUsers(const HttpRequest& request);
    HttpResponse handleCreateUser(const HttpRequest& request);
    
    // ==================== 门禁控制 API ====================
    
    HttpResponse handleUnlock(const HttpRequest& request);
    HttpResponse handleForceLock(const HttpRequest& request);
    HttpResponse handleFireEmergency(const HttpRequest& request);
    HttpResponse handleLockAll(const HttpRequest& request);
    
    // ==================== 状态查询 API ====================
    
    HttpResponse handleGetStatus(const HttpRequest& request);
    HttpResponse handleGetChannelState(const HttpRequest& request);
    HttpResponse handleGetAllStates(const HttpRequest& request);
    HttpResponse handleGetSystemStatus(const HttpRequest& request);
    
    // ==================== 告警管理 API ====================
    
    HttpResponse handleGetActiveAlarms(const HttpRequest& request);
    HttpResponse handleGetAlarmHistory(const HttpRequest& request);
    HttpResponse handleAcknowledgeAlarm(const HttpRequest& request);
    
    // ==================== 日志查询 API ====================
    
    HttpResponse handleGetLogs(const HttpRequest& request);

private:
    // 辅助方法
    HttpResponse makeJsonResponse(int code, const nlohmann::json& data);
    HttpResponse makeErrorResponse(int code, const std::string& error);
    Result<User, GatewayError> authenticateRequest(const HttpRequest& request);
    std::string getClientIp(const HttpRequest& request);
    
    // 回调处理
    void onStateChange(uint8_t channel, const DoorChannelState& state);
    void onAlarm(const AlarmRecord& alarm);
    void onConnectionChange(bool connected, const std::string& message);
    void onLog(const OperationLog& log);
    
    std::unique_ptr<ProductionDoorController> controller_;
    WebSocketManager wsManager_;
    std::mutex mutex_;
};

} // namespace gateway

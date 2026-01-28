#pragma once

/**
 * @file relay_api.hpp
 * @brief 继电器门禁 REST API 接口
 */

#include "gateway/api/http_server.hpp"
#include "gateway/device/waveshare_relay.hpp"
#include <memory>
#include <mutex>

namespace gateway {

/**
 * @brief 继电器 API 处理器
 */
class RelayApiHandler {
public:
    RelayApiHandler();
    ~RelayApiHandler();
    
    /**
     * @brief 注册 API 路由
     */
    void registerRoutes(IHttpServer* server);
    
    // ==================== API 处理函数 ====================
    
    /**
     * @brief POST /api/v1/relay/connect
     * 连接继电器设备
     */
    HttpResponse handleConnect(const HttpRequest& request);
    
    /**
     * @brief POST /api/v1/relay/disconnect
     * 断开继电器连接
     */
    HttpResponse handleDisconnect(const HttpRequest& request);
    
    /**
     * @brief GET /api/v1/relay/status
     * 获取继电器状态
     */
    HttpResponse handleGetStatus(const HttpRequest& request);
    
    /**
     * @brief POST /api/v1/relay/set
     * 设置单个继电器
     * Body: { "channel": 0, "state": true }
     */
    HttpResponse handleSetRelay(const HttpRequest& request);
    
    /**
     * @brief POST /api/v1/relay/flash
     * 闪开功能 (门禁开锁)
     * Body: { "channel": 0, "durationMs": 3000 }
     */
    HttpResponse handleFlashOpen(const HttpRequest& request);
    
    /**
     * @brief POST /api/v1/relay/all
     * 控制所有继电器
     * Body: { "state": true }
     */
    HttpResponse handleSetAll(const HttpRequest& request);
    
    /**
     * @brief GET /api/v1/relay/di
     * 读取数字量输入 (门磁状态)
     */
    HttpResponse handleGetDI(const HttpRequest& request);
    
    /**
     * @brief GET /api/v1/relay/version
     * 读取固件版本
     */
    HttpResponse handleGetVersion(const HttpRequest& request);

private:
    std::unique_ptr<WaveshareRelayDriver> driver_;
    std::mutex mutex_;
    bool connected_ = false;
};

} // namespace gateway

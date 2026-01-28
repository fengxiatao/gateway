#pragma once

#include "gateway/api/http_server.hpp"
#include <memory>

namespace gateway {

// 前向声明
class DeviceManager;
class SceneManager;
class EdgeServerClient;

// API 路由注册器
// 负责将所有 REST API 路由注册到 HTTP 服务器
class ApiRoutes {
public:
    ApiRoutes(std::shared_ptr<IHttpServer> httpServer,
              std::shared_ptr<DeviceManager> deviceManager,
              std::shared_ptr<SceneManager> sceneManager);
    
    // 注册所有路由
    void registerAll();

private:
    // 设备管理 API
    void registerDeviceRoutes();
    
    // 场景管理 API
    void registerSceneRoutes();
    
    // 系统管理 API
    void registerSystemRoutes();
    
    // 用户认证 API
    void registerAuthRoutes();
    
    std::shared_ptr<IHttpServer> httpServer_;
    std::shared_ptr<DeviceManager> deviceManager_;
    std::shared_ptr<SceneManager> sceneManager_;
};

// ========== REST API 规范 ==========
//
// 认证相关:
//   POST   /api/v1/auth/login          用户登录
//   POST   /api/v1/auth/logout         用户登出
//   GET    /api/v1/auth/profile        获取用户信息
//   PUT    /api/v1/auth/password       修改密码
//
// 设备管理:
//   GET    /api/v1/devices             获取设备列表
//   GET    /api/v1/devices/:id         获取设备详情
//   POST   /api/v1/devices             添加设备
//   PUT    /api/v1/devices/:id         更新设备配置
//   DELETE /api/v1/devices/:id         删除设备
//   GET    /api/v1/devices/:id/status  获取设备实时状态
//   POST   /api/v1/devices/:id/control 控制设备
//   GET    /api/v1/devices/:id/history 获取设备历史数据
//
// 场景管理:
//   GET    /api/v1/scenes              获取场景列表
//   GET    /api/v1/scenes/:id          获取场景详情
//   POST   /api/v1/scenes              创建场景
//   PUT    /api/v1/scenes/:id          更新场景
//   DELETE /api/v1/scenes/:id          删除场景
//   POST   /api/v1/scenes/:id/execute  执行场景
//   PUT    /api/v1/scenes/:id/enable   启用/禁用场景
//
// 告警管理:
//   GET    /api/v1/alarms              获取告警列表
//   GET    /api/v1/alarms/:id          获取告警详情
//   PUT    /api/v1/alarms/:id/ack      确认告警
//   DELETE /api/v1/alarms/:id          删除告警
//
// 系统管理:
//   GET    /api/v1/system/info         获取系统信息
//   GET    /api/v1/system/status       获取系统状态
//   GET    /api/v1/system/config       获取系统配置
//   PUT    /api/v1/system/config       更新系统配置
//   POST   /api/v1/system/restart      重启网关
//   GET    /api/v1/system/logs         获取系统日志
//   POST   /api/v1/system/upgrade      固件升级
//
// 串口管理:
//   GET    /api/v1/serial/ports        获取串口列表
//   GET    /api/v1/serial/ports/:name  获取串口状态
//
// 网络配置:
//   GET    /api/v1/network             获取网络配置
//   PUT    /api/v1/network             更新网络配置
//

} // namespace gateway

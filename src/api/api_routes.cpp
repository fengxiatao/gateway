#include "gateway/api/api_routes.hpp"
#include "gateway/edge/scene_manager.hpp"
#include <chrono>

namespace gateway {

// 简化的 DeviceManager 前向声明（实际项目中应该包含完整头文件）
class DeviceManager {
public:
    nlohmann::json getDeviceList() const { return nlohmann::json::array(); }
    nlohmann::json getDeviceInfo(const std::string&) const { return {}; }
    nlohmann::json getDeviceStatus(const std::string&) const { return {}; }
    bool controlDevice(const std::string&, const nlohmann::json&) { return true; }
    bool addDevice(const nlohmann::json&) { return true; }
    bool updateDevice(const std::string&, const nlohmann::json&) { return true; }
    bool deleteDevice(const std::string&) { return true; }
};

ApiRoutes::ApiRoutes(std::shared_ptr<IHttpServer> httpServer,
                     std::shared_ptr<DeviceManager> deviceManager,
                     std::shared_ptr<SceneManager> sceneManager)
    : httpServer_(std::move(httpServer))
    , deviceManager_(std::move(deviceManager))
    , sceneManager_(std::move(sceneManager)) {
}

void ApiRoutes::registerAll() {
    registerAuthRoutes();
    registerDeviceRoutes();
    registerSceneRoutes();
    registerSystemRoutes();
}

void ApiRoutes::registerAuthRoutes() {
    // POST /auth/login - 用户登录
    httpServer_->post("/auth/login", [](const HttpRequest& req) {
        auto body = req.jsonBody();
        
        std::string username = body.value("username", "");
        std::string password = body.value("password", "");
        
        // TODO: 实际的用户认证逻辑
        if (username == "admin" && password == "admin123") {
            nlohmann::json data;
            data["token"] = "jwt_token_here";  // TODO: 生成真实 JWT
            data["expires_in"] = 3600;
            data["user"] = {
                {"id", "1"},
                {"username", username},
                {"role", "admin"}
            };
            return HttpResponse::ok(data);
        }
        
        return HttpResponse::unauthorized("Invalid username or password");
    }, "用户登录");
    
    // POST /auth/logout - 用户登出
    httpServer_->post("/auth/logout", [](const HttpRequest&) {
        return HttpResponse::ok({{"message", "Logged out"}});
    }, "用户登出");
    
    // GET /auth/profile - 获取用户信息
    httpServer_->get("/auth/profile", [](const HttpRequest& req) {
        // TODO: 从 token 中解析用户信息
        std::string token = req.getHeader("Authorization");
        (void)token;
        
        nlohmann::json user;
        user["id"] = "1";
        user["username"] = "admin";
        user["role"] = "admin";
        
        return HttpResponse::ok(user);
    }, "获取用户信息");
}

void ApiRoutes::registerDeviceRoutes() {
    auto deviceManager = deviceManager_;
    
    // GET /devices - 获取设备列表
    httpServer_->get("/devices", [deviceManager](const HttpRequest& req) {
        std::string type = req.getQuery("type");
        std::string status = req.getQuery("status");
        (void)type;
        (void)status;
        
        auto devices = deviceManager->getDeviceList();
        return HttpResponse::ok(devices);
    }, "获取设备列表");
    
    // GET /devices/:id - 获取设备详情
    httpServer_->get("/devices/:id", [deviceManager](const HttpRequest& req) {
        std::string deviceId = req.getParam("id");
        auto device = deviceManager->getDeviceInfo(deviceId);
        
        if (device.is_null()) {
            return HttpResponse::notFound("Device not found: " + deviceId);
        }
        
        return HttpResponse::ok(device);
    }, "获取设备详情");
    
    // POST /devices - 添加设备
    httpServer_->post("/devices", [deviceManager](const HttpRequest& req) {
        auto body = req.jsonBody();
        
        if (!body.contains("name") || !body.contains("type")) {
            return HttpResponse::badRequest("Missing required fields: name, type");
        }
        
        if (deviceManager->addDevice(body)) {
            return HttpResponse::created(body);
        }
        
        return HttpResponse::internalError("Failed to add device");
    }, "添加设备");
    
    // PUT /devices/:id - 更新设备配置
    httpServer_->put("/devices/:id", [deviceManager](const HttpRequest& req) {
        std::string deviceId = req.getParam("id");
        auto body = req.jsonBody();
        
        if (deviceManager->updateDevice(deviceId, body)) {
            return HttpResponse::ok(body);
        }
        
        return HttpResponse::notFound("Device not found: " + deviceId);
    }, "更新设备配置");
    
    // DELETE /devices/:id - 删除设备
    httpServer_->del("/devices/:id", [deviceManager](const HttpRequest& req) {
        std::string deviceId = req.getParam("id");
        
        if (deviceManager->deleteDevice(deviceId)) {
            return HttpResponse::noContent();
        }
        
        return HttpResponse::notFound("Device not found: " + deviceId);
    }, "删除设备");
    
    // GET /devices/:id/status - 获取设备实时状态
    httpServer_->get("/devices/:id/status", [deviceManager](const HttpRequest& req) {
        std::string deviceId = req.getParam("id");
        auto status = deviceManager->getDeviceStatus(deviceId);
        
        if (status.is_null()) {
            return HttpResponse::notFound("Device not found: " + deviceId);
        }
        
        return HttpResponse::ok(status);
    }, "获取设备实时状态");
    
    // POST /devices/:id/control - 控制设备
    httpServer_->post("/devices/:id/control", [deviceManager](const HttpRequest& req) {
        std::string deviceId = req.getParam("id");
        auto body = req.jsonBody();
        
        if (!body.contains("action")) {
            return HttpResponse::badRequest("Missing required field: action");
        }
        
        if (deviceManager->controlDevice(deviceId, body)) {
            return HttpResponse::ok({{"message", "Command sent"}});
        }
        
        return HttpResponse::internalError("Failed to control device");
    }, "控制设备");
}

void ApiRoutes::registerSceneRoutes() {
    auto sceneManager = sceneManager_;
    
    // GET /scenes - 获取场景列表
    httpServer_->get("/scenes", [sceneManager](const HttpRequest&) {
        auto scenes = sceneManager->getAllScenes();
        nlohmann::json result = nlohmann::json::array();
        
        for (const auto& scene : scenes) {
            nlohmann::json item;
            item["id"] = scene.id;
            item["name"] = scene.name;
            item["enabled"] = scene.enabled;
            item["description"] = scene.description;
            result.push_back(item);
        }
        
        return HttpResponse::ok(result);
    }, "获取场景列表");
    
    // GET /scenes/:id - 获取场景详情
    httpServer_->get("/scenes/:id", [sceneManager](const HttpRequest& req) {
        std::string sceneId = req.getParam("id");
        auto sceneOpt = sceneManager->getScene(sceneId);
        
        if (!sceneOpt) {
            return HttpResponse::notFound("Scene not found: " + sceneId);
        }
        
        const auto& scene = *sceneOpt;
        nlohmann::json result;
        result["id"] = scene.id;
        result["name"] = scene.name;
        result["enabled"] = scene.enabled;
        result["description"] = scene.description;
        // TODO: 序列化 triggers 和 actions
        
        return HttpResponse::ok(result);
    }, "获取场景详情");
    
    // POST /scenes - 创建场景
    httpServer_->post("/scenes", [sceneManager](const HttpRequest& req) {
        auto body = req.jsonBody();
        
        if (!body.contains("name")) {
            return HttpResponse::badRequest("Missing required field: name");
        }
        
        Scene scene;
        scene.id = "scene_" + std::to_string(
            std::chrono::system_clock::now().time_since_epoch().count());
        scene.name = body["name"].get<std::string>();
        scene.enabled = body.value("enabled", true);
        scene.description = body.value("description", "");
        // TODO: 解析 triggers 和 actions
        
        auto result = sceneManager->addScene(scene);
        if (result.is_ok()) {
            nlohmann::json response;
            response["id"] = scene.id;
            return HttpResponse::created(response);
        }
        
        return HttpResponse::internalError("Failed to create scene");
    }, "创建场景");
    
    // PUT /scenes/:id - 更新场景
    httpServer_->put("/scenes/:id", [sceneManager](const HttpRequest& req) {
        std::string sceneId = req.getParam("id");
        auto body = req.jsonBody();
        
        auto sceneOpt = sceneManager->getScene(sceneId);
        if (!sceneOpt) {
            return HttpResponse::notFound("Scene not found: " + sceneId);
        }
        
        Scene scene = *sceneOpt;
        if (body.contains("name")) {
            scene.name = body["name"].get<std::string>();
        }
        if (body.contains("enabled")) {
            scene.enabled = body["enabled"].get<bool>();
        }
        // TODO: 更新 triggers 和 actions
        
        auto result = sceneManager->updateScene(scene);
        if (result.is_ok()) {
            nlohmann::json response;
            response["id"] = sceneId;
            return HttpResponse::ok(response);
        }
        
        return HttpResponse::internalError("Failed to update scene");
    }, "更新场景");
    
    // DELETE /scenes/:id - 删除场景
    httpServer_->del("/scenes/:id", [sceneManager](const HttpRequest& req) {
        std::string sceneId = req.getParam("id");
        
        auto result = sceneManager->removeScene(sceneId);
        if (result.is_ok()) {
            return HttpResponse::noContent();
        }
        
        return HttpResponse::notFound("Scene not found: " + sceneId);
    }, "删除场景");
    
    // POST /scenes/:id/execute - 执行场景
    httpServer_->post("/scenes/:id/execute", [sceneManager](const HttpRequest& req) {
        std::string sceneId = req.getParam("id");
        
        auto result = sceneManager->executeScene(sceneId);
        if (result.is_ok()) {
            nlohmann::json response;
            response["message"] = "Scene executed";
            response["result"]["success"] = result.value().success;
            response["result"]["scene_id"] = result.value().sceneId;
            return HttpResponse::ok(response);
        }
        
        return HttpResponse::notFound("Scene not found: " + sceneId);
    }, "执行场景");
    
    // PUT /scenes/:id/enable - 启用/禁用场景
    httpServer_->put("/scenes/:id/enable", [sceneManager](const HttpRequest& req) {
        std::string sceneId = req.getParam("id");
        auto body = req.jsonBody();
        
        bool enabled = body.value("enabled", true);
        
        sceneManager->setSceneEnabled(sceneId, enabled);
        nlohmann::json response;
        response["enabled"] = enabled;
        return HttpResponse::ok(response);
    }, "启用/禁用场景");
}

void ApiRoutes::registerSystemRoutes() {
    // GET /system/info - 获取系统信息
    httpServer_->get("/system/info", [](const HttpRequest&) {
        nlohmann::json info;
        info["gateway_id"] = "GW001";
        info["version"] = "1.0.0";
        info["model"] = "RK3568-IoT-Gateway";
        info["manufacturer"] = "Wildfire";
        
        // 系统信息
        info["system"] = {
            {"os", "Linux"},
            {"kernel", "5.10.x"},
            {"arch", "aarch64"}
        };
        
        return HttpResponse::ok(info);
    }, "获取系统信息");
    
    // GET /system/status - 获取系统状态
    httpServer_->get("/system/status", [](const HttpRequest&) {
        nlohmann::json status;
        
        // 运行时间
        status["uptime"] = 12345;  // TODO: 实际运行时间
        
        // CPU/内存使用
        status["cpu_usage"] = 25.5;
        status["memory_usage"] = 45.2;
        status["disk_usage"] = 30.0;
        
        // 网络状态
        status["network"] = {
            {"eth0", {{"status", "up"}, {"ip", "192.168.1.100"}}},
            {"wlan0", {{"status", "down"}}}
        };
        
        // 服务状态
        status["services"] = {
            {"http_server", "running"},
            {"websocket_server", "running"},
            {"mqtt_broker", "running"},
            {"device_manager", "running"}
        };
        
        return HttpResponse::ok(status);
    }, "获取系统状态");
    
    // GET /system/config - 获取系统配置
    httpServer_->get("/system/config", [](const HttpRequest&) {
        // TODO: 读取实际配置
        nlohmann::json config;
        config["gateway_id"] = "GW001";
        config["http_port"] = 8080;
        config["ws_port"] = 8081;
        config["mqtt_port"] = 1883;
        
        return HttpResponse::ok(config);
    }, "获取系统配置");
    
    // PUT /system/config - 更新系统配置
    httpServer_->put("/system/config", [](const HttpRequest& req) {
        auto body = req.jsonBody();
        
        // TODO: 保存配置到文件
        
        return HttpResponse::ok({{"message", "Configuration updated"}});
    }, "更新系统配置");
    
    // POST /system/restart - 重启网关
    httpServer_->post("/system/restart", [](const HttpRequest&) {
        // TODO: 安全重启网关
        // system("reboot");
        
        return HttpResponse::ok({{"message", "Gateway will restart in 5 seconds"}});
    }, "重启网关");
    
    // GET /serial/ports - 获取串口列表
    httpServer_->get("/serial/ports", [](const HttpRequest&) {
        // TODO: 从 UsbRs485Manager 获取
        nlohmann::json ports = nlohmann::json::array();
        ports.push_back({
            {"name", "/dev/ttyUSB0"},
            {"description", "USB-RS485 Converter"},
            {"in_use", true}
        });
        
        return HttpResponse::ok(ports);
    }, "获取串口列表");
}

} // namespace gateway

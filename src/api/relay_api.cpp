#include "gateway/api/relay_api.hpp"
#include <nlohmann/json.hpp>

namespace gateway {

using json = nlohmann::json;

RelayApiHandler::RelayApiHandler() {
    driver_ = std::make_unique<WaveshareRelayDriver>();
}

RelayApiHandler::~RelayApiHandler() {
    if (connected_ && driver_) {
        driver_->disconnect();
    }
}

void RelayApiHandler::registerRoutes(IHttpServer* server) {
    if (!server) return;
    
    server->addRoute(HttpMethod::POST, "/api/v1/relay/connect", 
        [this](const HttpRequest& req) { return handleConnect(req); });
    
    server->addRoute(HttpMethod::POST, "/api/v1/relay/disconnect",
        [this](const HttpRequest& req) { return handleDisconnect(req); });
    
    server->addRoute(HttpMethod::GET, "/api/v1/relay/status",
        [this](const HttpRequest& req) { return handleGetStatus(req); });
    
    server->addRoute(HttpMethod::POST, "/api/v1/relay/set",
        [this](const HttpRequest& req) { return handleSetRelay(req); });
    
    server->addRoute(HttpMethod::POST, "/api/v1/relay/flash",
        [this](const HttpRequest& req) { return handleFlashOpen(req); });
    
    server->addRoute(HttpMethod::POST, "/api/v1/relay/all",
        [this](const HttpRequest& req) { return handleSetAll(req); });
    
    server->addRoute(HttpMethod::GET, "/api/v1/relay/di",
        [this](const HttpRequest& req) { return handleGetDI(req); });
    
    server->addRoute(HttpMethod::GET, "/api/v1/relay/version",
        [this](const HttpRequest& req) { return handleGetVersion(req); });
}

// 辅助函数：创建成功响应
static HttpResponse makeOkResponse(const json& data) {
    HttpResponse response;
    response.statusCode = 200;
    response.body = data.dump();
    response.headers["Content-Type"] = "application/json";
    return response;
}

// 辅助函数：创建错误响应
static HttpResponse makeErrorResponse(int code, const std::string& error) {
    HttpResponse response;
    response.statusCode = code;
    json data;
    data["success"] = false;
    data["error"] = error;
    response.body = data.dump();
    response.headers["Content-Type"] = "application/json";
    return response;
}

HttpResponse RelayApiHandler::handleConnect(const HttpRequest& request) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    try {
        json body = json::parse(request.body);
        
        WaveshareRelayConfig config;
        config.portName = body.value("port", "/dev/ttyUSB0");
        config.baudRate = body.value("baudRate", 9600);
        config.deviceAddress = body.value("address", 1);
        config.responseTimeoutMs = body.value("timeout", 1000);
        config.retryCount = body.value("retryCount", 3);
        
        // 初始化
        auto initResult = driver_->initialize(config);
        if (!initResult.is_ok()) {
            return makeErrorResponse(500, initResult.error().message());
        }
        
        // 连接
        auto connectResult = driver_->connect();
        if (!connectResult.is_ok()) {
            return makeErrorResponse(500, connectResult.error().message());
        }
        
        connected_ = true;
        
        // 读取版本
        std::string version = "Unknown";
        auto versionResult = driver_->readSoftwareVersion();
        if (versionResult.is_ok()) {
            version = versionResult.value();
        }
        
        json response;
        response["success"] = true;
        response["message"] = "Connected to relay module";
        response["version"] = version;
        response["port"] = config.portName;
        
        return makeOkResponse(response);
        
    } catch (const std::exception& e) {
        return makeErrorResponse(400, std::string("Invalid request: ") + e.what());
    }
}

HttpResponse RelayApiHandler::handleDisconnect(const HttpRequest& /*request*/) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (driver_) {
        driver_->disconnect();
    }
    connected_ = false;
    
    json response;
    response["success"] = true;
    response["message"] = "Disconnected from relay module";
    
    return makeOkResponse(response);
}

HttpResponse RelayApiHandler::handleGetStatus(const HttpRequest& /*request*/) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!connected_) {
        return makeErrorResponse(400, "Not connected");
    }
    
    json response;
    response["success"] = true;
    
    // 读取继电器状态
    auto relayResult = driver_->readRelayStates();
    if (relayResult.is_ok()) {
        response["relayStates"] = relayResult.value();
    } else {
        response["relayStates"] = json::array();
        response["relayError"] = relayResult.error().message();
    }
    
    // 读取数字量输入
    auto diResult = driver_->readDigitalInputs();
    if (diResult.is_ok()) {
        response["diStates"] = diResult.value();
    } else {
        response["diStates"] = json::array();
        response["diError"] = diResult.error().message();
    }
    
    return makeOkResponse(response);
}

HttpResponse RelayApiHandler::handleSetRelay(const HttpRequest& request) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!connected_) {
        return makeErrorResponse(400, "Not connected");
    }
    
    try {
        json body = json::parse(request.body);
        uint8_t channel = body.value("channel", 0);
        bool state = body.value("state", false);
        
        auto result = driver_->setSingleRelay(channel, state);
        
        json response;
        if (result.is_ok()) {
            response["success"] = true;
            response["channel"] = channel;
            response["state"] = state;
        } else {
            response["success"] = false;
            response["error"] = result.error().message();
        }
        
        return makeOkResponse(response);
        
    } catch (const std::exception& e) {
        return makeErrorResponse(400, std::string("Invalid request: ") + e.what());
    }
}

HttpResponse RelayApiHandler::handleFlashOpen(const HttpRequest& request) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!connected_) {
        return makeErrorResponse(400, "Not connected");
    }
    
    try {
        json body = json::parse(request.body);
        uint8_t channel = body.value("channel", 0);
        uint16_t durationMs = body.value("durationMs", 3000);
        
        auto result = driver_->flashOpen(channel, durationMs);
        
        json response;
        if (result.is_ok()) {
            response["success"] = true;
            response["channel"] = channel;
            response["durationMs"] = durationMs;
            response["message"] = "Flash open command sent, relay will auto-close after " + 
                                 std::to_string(durationMs) + "ms";
        } else {
            response["success"] = false;
            response["error"] = result.error().message();
        }
        
        return makeOkResponse(response);
        
    } catch (const std::exception& e) {
        return makeErrorResponse(400, std::string("Invalid request: ") + e.what());
    }
}

HttpResponse RelayApiHandler::handleSetAll(const HttpRequest& request) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!connected_) {
        return makeErrorResponse(400, "Not connected");
    }
    
    try {
        json body = json::parse(request.body);
        bool state = body.value("state", false);
        
        Result<void, GatewayError> result = Result<void, GatewayError>::ok();
        if (state) {
            result = driver_->openAll();
        } else {
            result = driver_->closeAll();
        }
        
        json response;
        if (result.is_ok()) {
            response["success"] = true;
            response["state"] = state;
            response["message"] = state ? "All relays opened" : "All relays closed";
        } else {
            response["success"] = false;
            response["error"] = result.error().message();
        }
        
        return makeOkResponse(response);
        
    } catch (const std::exception& e) {
        return makeErrorResponse(400, std::string("Invalid request: ") + e.what());
    }
}

HttpResponse RelayApiHandler::handleGetDI(const HttpRequest& /*request*/) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!connected_) {
        return makeErrorResponse(400, "Not connected");
    }
    
    auto result = driver_->readDigitalInputs();
    
    json response;
    if (result.is_ok()) {
        response["success"] = true;
        response["diStates"] = result.value();
    } else {
        response["success"] = false;
        response["error"] = result.error().message();
    }
    
    return makeOkResponse(response);
}

HttpResponse RelayApiHandler::handleGetVersion(const HttpRequest& /*request*/) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!connected_) {
        return makeErrorResponse(400, "Not connected");
    }
    
    auto result = driver_->readSoftwareVersion();
    
    json response;
    if (result.is_ok()) {
        response["success"] = true;
        response["version"] = result.value();
    } else {
        response["success"] = false;
        response["error"] = result.error().message();
    }
    
    return makeOkResponse(response);
}

} // namespace gateway

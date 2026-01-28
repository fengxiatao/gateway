#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include <string>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>

namespace gateway {

// HTTP 请求方法
enum class HttpMethod {
    GET,
    POST,
    PUT,
    DELETE,
    PATCH,
    OPTIONS
};

// HTTP 请求
struct HttpRequest {
    HttpMethod method;
    std::string path;
    std::string query;
    std::unordered_map<std::string, std::string> headers;
    std::unordered_map<std::string, std::string> params;  // 路由参数
    std::string body;
    std::string clientIp;
    
    // 辅助方法
    nlohmann::json jsonBody() const;
    std::string getHeader(const std::string& name) const;
    std::string getParam(const std::string& name) const;
    std::string getQuery(const std::string& name) const;
};

// HTTP 响应
struct HttpResponse {
    int statusCode = 200;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
    
    // 静态工厂方法
    static HttpResponse ok(const nlohmann::json& data);
    static HttpResponse created(const nlohmann::json& data);
    static HttpResponse noContent();
    static HttpResponse badRequest(const std::string& message);
    static HttpResponse unauthorized(const std::string& message = "Unauthorized");
    static HttpResponse forbidden(const std::string& message = "Forbidden");
    static HttpResponse notFound(const std::string& message = "Not Found");
    static HttpResponse internalError(const std::string& message);
    static HttpResponse json(int code, const nlohmann::json& data);
};

// 请求处理器
using HttpHandler = std::function<HttpResponse(const HttpRequest&)>;

// 中间件
using HttpMiddleware = std::function<HttpResponse(const HttpRequest&, HttpHandler)>;

// 路由配置
struct Route {
    HttpMethod method;
    std::string pattern;  // 支持 :param 形式的路由参数
    HttpHandler handler;
    std::string description;
};

// HTTP 服务器配置
struct HttpServerConfig {
    std::string host = "0.0.0.0";
    uint16_t port = 8080;
    uint32_t maxConnections = 100;
    uint32_t timeoutSeconds = 30;
    bool enableCors = true;
    bool enableStaticFiles = true;
    std::string staticFilesPath = "/var/www/gateway";
    std::string apiPrefix = "/api/v1";
    
    // 认证配置
    bool enableAuth = true;
    std::string jwtSecret;
    uint32_t tokenExpireSeconds = 3600;
};

// HTTP 服务器接口
class IHttpServer {
public:
    virtual ~IHttpServer() = default;
    
    virtual Result<void, GatewayError> initialize(const HttpServerConfig& config) = 0;
    virtual Result<void, GatewayError> start() = 0;
    virtual void stop() = 0;
    virtual bool isRunning() const = 0;
    
    // 路由注册
    virtual void addRoute(HttpMethod method, const std::string& path, 
                         HttpHandler handler, const std::string& description = "") = 0;
    virtual void addMiddleware(HttpMiddleware middleware) = 0;
    
    // 便捷方法
    void get(const std::string& path, HttpHandler handler, const std::string& desc = "") {
        addRoute(HttpMethod::GET, path, std::move(handler), desc);
    }
    void post(const std::string& path, HttpHandler handler, const std::string& desc = "") {
        addRoute(HttpMethod::POST, path, std::move(handler), desc);
    }
    void put(const std::string& path, HttpHandler handler, const std::string& desc = "") {
        addRoute(HttpMethod::PUT, path, std::move(handler), desc);
    }
    void del(const std::string& path, HttpHandler handler, const std::string& desc = "") {
        addRoute(HttpMethod::DELETE, path, std::move(handler), desc);
    }
};

// 基于 libmicrohttpd 的 HTTP 服务器实现
class MicroHttpServer : public IHttpServer {
public:
    MicroHttpServer();
    ~MicroHttpServer() override;
    
    Result<void, GatewayError> initialize(const HttpServerConfig& config) override;
    Result<void, GatewayError> start() override;
    void stop() override;
    bool isRunning() const override;
    
    void addRoute(HttpMethod method, const std::string& path, 
                 HttpHandler handler, const std::string& description = "") override;
    void addMiddleware(HttpMiddleware middleware) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gateway

#include "gateway/api/http_server.hpp"
#include <regex>
#include <sstream>
#include <algorithm>
#include <atomic>
#include <thread>
#include <mutex>

// 注意: 实际项目中需要链接 libmicrohttpd
// 这里提供一个基于标准库的简化实现框架

namespace gateway {

// ========== HttpRequest 辅助方法 ==========

nlohmann::json HttpRequest::jsonBody() const {
    try {
        if (body.empty()) {
            return nlohmann::json::object();
        }
        return nlohmann::json::parse(body);
    } catch (...) {
        return nlohmann::json::object();
    }
}

std::string HttpRequest::getHeader(const std::string& name) const {
    auto it = headers.find(name);
    if (it != headers.end()) {
        return it->second;
    }
    // 尝试小写
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    it = headers.find(lower);
    return (it != headers.end()) ? it->second : "";
}

std::string HttpRequest::getParam(const std::string& name) const {
    auto it = params.find(name);
    return (it != params.end()) ? it->second : "";
}

std::string HttpRequest::getQuery(const std::string& name) const {
    // 解析 query string: name1=value1&name2=value2
    if (query.empty()) return "";
    
    std::string target = name + "=";
    size_t pos = query.find(target);
    if (pos == std::string::npos) return "";
    
    size_t start = pos + target.length();
    size_t end = query.find('&', start);
    if (end == std::string::npos) {
        return query.substr(start);
    }
    return query.substr(start, end - start);
}

// ========== HttpResponse 静态工厂方法 ==========

HttpResponse HttpResponse::ok(const nlohmann::json& data) {
    return json(200, {{"code", 0}, {"message", "success"}, {"data", data}});
}

HttpResponse HttpResponse::created(const nlohmann::json& data) {
    return json(201, {{"code", 0}, {"message", "created"}, {"data", data}});
}

HttpResponse HttpResponse::noContent() {
    HttpResponse resp;
    resp.statusCode = 204;
    return resp;
}

HttpResponse HttpResponse::badRequest(const std::string& message) {
    return json(400, {{"code", 400}, {"message", message}});
}

HttpResponse HttpResponse::unauthorized(const std::string& message) {
    return json(401, {{"code", 401}, {"message", message}});
}

HttpResponse HttpResponse::forbidden(const std::string& message) {
    return json(403, {{"code", 403}, {"message", message}});
}

HttpResponse HttpResponse::notFound(const std::string& message) {
    return json(404, {{"code", 404}, {"message", message}});
}

HttpResponse HttpResponse::internalError(const std::string& message) {
    return json(500, {{"code", 500}, {"message", message}});
}

HttpResponse HttpResponse::json(int code, const nlohmann::json& data) {
    HttpResponse resp;
    resp.statusCode = code;
    resp.headers["Content-Type"] = "application/json; charset=utf-8";
    resp.body = data.dump();
    return resp;
}

// ========== MicroHttpServer 实现 ==========

struct MicroHttpServer::Impl {
    HttpServerConfig config;
    std::vector<Route> routes;
    std::vector<HttpMiddleware> middlewares;
    std::atomic<bool> running{false};
    std::thread serverThread;
    std::mutex routeMutex;
    
    // 路由匹配
    struct RouteMatch {
        bool matched = false;
        HttpHandler handler;
        std::unordered_map<std::string, std::string> params;
    };
    
    RouteMatch matchRoute(HttpMethod method, const std::string& path) {
        std::lock_guard<std::mutex> lock(routeMutex);
        
        for (const auto& route : routes) {
            if (route.method != method) continue;
            
            // 转换路由模式为正则表达式
            // /devices/:id -> /devices/([^/]+)
            std::string pattern = route.pattern;
            std::vector<std::string> paramNames;
            
            std::regex paramRegex(":([a-zA-Z_][a-zA-Z0-9_]*)");
            std::smatch match;
            std::string tempPattern = pattern;
            
            while (std::regex_search(tempPattern, match, paramRegex)) {
                paramNames.push_back(match[1].str());
                tempPattern = match.suffix();
            }
            
            // 替换 :param 为捕获组
            std::string regexPattern = std::regex_replace(pattern, paramRegex, "([^/]+)");
            regexPattern = "^" + regexPattern + "$";
            
            std::regex routeRegex(regexPattern);
            std::smatch pathMatch;
            
            if (std::regex_match(path, pathMatch, routeRegex)) {
                RouteMatch result;
                result.matched = true;
                result.handler = route.handler;
                
                // 提取路由参数
                for (size_t i = 0; i < paramNames.size() && i + 1 < pathMatch.size(); ++i) {
                    result.params[paramNames[i]] = pathMatch[i + 1].str();
                }
                
                return result;
            }
        }
        
        return RouteMatch{};
    }
    
    HttpResponse handleRequest(const HttpRequest& request) {
        // 匹配路由
        auto match = matchRoute(request.method, request.path);
        
        if (!match.matched) {
            return HttpResponse::notFound("Route not found: " + request.path);
        }
        
        // 创建带参数的请求
        HttpRequest reqWithParams = request;
        reqWithParams.params = match.params;
        
        // 构建中间件链
        HttpHandler finalHandler = match.handler;
        
        for (auto it = middlewares.rbegin(); it != middlewares.rend(); ++it) {
            auto middleware = *it;
            auto nextHandler = finalHandler;
            finalHandler = [middleware, nextHandler](const HttpRequest& req) {
                return middleware(req, nextHandler);
            };
        }
        
        try {
            return finalHandler(reqWithParams);
        } catch (const std::exception& e) {
            return HttpResponse::internalError(std::string("Internal error: ") + e.what());
        }
    }
    
    // CORS 中间件
    static HttpResponse corsMiddleware(const HttpRequest& req, HttpHandler next) {
        if (req.method == HttpMethod::OPTIONS) {
            HttpResponse resp;
            resp.statusCode = 204;
            resp.headers["Access-Control-Allow-Origin"] = "*";
            resp.headers["Access-Control-Allow-Methods"] = "GET, POST, PUT, DELETE, OPTIONS";
            resp.headers["Access-Control-Allow-Headers"] = "Content-Type, Authorization";
            resp.headers["Access-Control-Max-Age"] = "86400";
            return resp;
        }
        
        auto resp = next(req);
        resp.headers["Access-Control-Allow-Origin"] = "*";
        return resp;
    }
};

MicroHttpServer::MicroHttpServer() : impl_(std::make_unique<Impl>()) {}

MicroHttpServer::~MicroHttpServer() {
    stop();
}

Result<void, GatewayError> MicroHttpServer::initialize(const HttpServerConfig& config) {
    impl_->config = config;
    
    // 添加默认中间件
    if (config.enableCors) {
        impl_->middlewares.push_back(Impl::corsMiddleware);
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> MicroHttpServer::start() {
    if (impl_->running) {
        return Result<void, GatewayError>::ok();
    }
    
    impl_->running = true;
    
    // TODO: 实际项目中这里应该启动 libmicrohttpd 服务器
    // 这里只是框架实现
    // 
    // MHD_Daemon* daemon = MHD_start_daemon(
    //     MHD_USE_SELECT_INTERNALLY | MHD_USE_DEBUG,
    //     impl_->config.port,
    //     nullptr, nullptr,
    //     &request_handler, impl_.get(),
    //     MHD_OPTION_END);
    
    return Result<void, GatewayError>::ok();
}

void MicroHttpServer::stop() {
    impl_->running = false;
    
    if (impl_->serverThread.joinable()) {
        impl_->serverThread.join();
    }
}

bool MicroHttpServer::isRunning() const {
    return impl_->running;
}

void MicroHttpServer::addRoute(HttpMethod method, const std::string& path, 
                               HttpHandler handler, const std::string& description) {
    std::lock_guard<std::mutex> lock(impl_->routeMutex);
    
    Route route;
    route.method = method;
    route.pattern = impl_->config.apiPrefix + path;
    route.handler = std::move(handler);
    route.description = description;
    
    impl_->routes.push_back(std::move(route));
}

void MicroHttpServer::addMiddleware(HttpMiddleware middleware) {
    impl_->middlewares.push_back(std::move(middleware));
}

} // namespace gateway

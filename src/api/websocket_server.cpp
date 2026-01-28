#include "gateway/api/websocket_server.hpp"
#include <atomic>
#include <thread>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <queue>

namespace gateway {

// ========== LibWebSocketServer 实现 ==========

struct LibWebSocketServer::Impl {
    WebSocketServerConfig config;
    std::atomic<bool> running{false};
    std::thread serverThread;
    
    // 连接管理
    mutable std::mutex connectionMutex;
    std::unordered_map<WsConnectionId, WsConnectionInfo> connections;
    uint64_t nextConnectionId = 1;
    
    // 主题订阅
    std::mutex subscriptionMutex;
    std::unordered_map<std::string, std::unordered_set<WsConnectionId>> topicSubscribers;
    std::unordered_map<WsConnectionId, std::unordered_set<std::string>> connectionTopics;
    
    // 消息队列
    std::mutex sendMutex;
    std::unordered_map<WsConnectionId, std::queue<std::string>> sendQueues;
    
    // 回调
    WsOpenCallback onOpen;
    WsMessageCallback onMessage;
    WsCloseCallback onClose;
    WsErrorCallback onError;
    
    // 主题匹配（支持通配符）
    bool topicMatches(const std::string& pattern, const std::string& topic) {
        // 简单实现：+ 匹配单层，# 匹配多层
        if (pattern == topic) return true;
        if (pattern == "#") return true;
        
        std::vector<std::string> patternParts, topicParts;
        
        // 分割路径
        auto split = [](const std::string& s, char delim) {
            std::vector<std::string> result;
            std::string part;
            for (char c : s) {
                if (c == delim) {
                    result.push_back(part);
                    part.clear();
                } else {
                    part += c;
                }
            }
            result.push_back(part);
            return result;
        };
        
        patternParts = split(pattern, '/');
        topicParts = split(topic, '/');
        
        size_t pi = 0, ti = 0;
        while (pi < patternParts.size() && ti < topicParts.size()) {
            if (patternParts[pi] == "#") {
                return true;  // # 匹配剩余所有
            }
            if (patternParts[pi] == "+" || patternParts[pi] == topicParts[ti]) {
                pi++;
                ti++;
            } else {
                return false;
            }
        }
        
        return pi == patternParts.size() && ti == topicParts.size();
    }
    
    std::unordered_set<WsConnectionId> getSubscribers(const std::string& topic) {
        std::lock_guard<std::mutex> lock(subscriptionMutex);
        std::unordered_set<WsConnectionId> result;
        
        for (const auto& [pattern, subscribers] : topicSubscribers) {
            if (topicMatches(pattern, topic)) {
                result.insert(subscribers.begin(), subscribers.end());
            }
        }
        
        return result;
    }
};

LibWebSocketServer::LibWebSocketServer() : impl_(std::make_unique<Impl>()) {}

LibWebSocketServer::~LibWebSocketServer() {
    stop();
}

Result<void, GatewayError> LibWebSocketServer::initialize(const WebSocketServerConfig& config) {
    impl_->config = config;
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> LibWebSocketServer::start() {
    if (impl_->running) {
        return Result<void, GatewayError>::ok();
    }
    
    impl_->running = true;
    
    // TODO: 实际项目中启动 libwebsockets 服务器
    // struct lws_context_creation_info info;
    // memset(&info, 0, sizeof info);
    // info.port = impl_->config.port;
    // info.protocols = protocols;
    // lws_context* context = lws_create_context(&info);
    
    return Result<void, GatewayError>::ok();
}

void LibWebSocketServer::stop() {
    impl_->running = false;
    
    if (impl_->serverThread.joinable()) {
        impl_->serverThread.join();
    }
}

bool LibWebSocketServer::isRunning() const {
    return impl_->running;
}

std::vector<WsConnectionInfo> LibWebSocketServer::getConnections() const {
    std::lock_guard<std::mutex> lock(impl_->connectionMutex);
    std::vector<WsConnectionInfo> result;
    result.reserve(impl_->connections.size());
    
    for (const auto& [id, info] : impl_->connections) {
        result.push_back(info);
    }
    
    return result;
}

Result<void, GatewayError> LibWebSocketServer::closeConnection(WsConnectionId id, 
                                                               int code, 
                                                               const std::string& reason) {
    std::lock_guard<std::mutex> lock(impl_->connectionMutex);
    
    auto it = impl_->connections.find(id);
    if (it == impl_->connections.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("WebSocket", "Connection not found: " + std::to_string(id)));
    }
    
    // TODO: 实际关闭 WebSocket 连接
    // lws_close_reason(wsi, code, reason.c_str(), reason.length());
    
    impl_->connections.erase(it);
    
    // 清理订阅
    {
        std::lock_guard<std::mutex> subLock(impl_->subscriptionMutex);
        auto topicsIt = impl_->connectionTopics.find(id);
        if (topicsIt != impl_->connectionTopics.end()) {
            for (const auto& topic : topicsIt->second) {
                impl_->topicSubscribers[topic].erase(id);
            }
            impl_->connectionTopics.erase(topicsIt);
        }
    }
    
    (void)code;
    (void)reason;
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> LibWebSocketServer::send(WsConnectionId id, const std::string& message) {
    std::lock_guard<std::mutex> lock(impl_->sendMutex);
    impl_->sendQueues[id].push(message);
    
    // TODO: 触发 libwebsockets 发送
    // lws_callback_on_writable(wsi);
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> LibWebSocketServer::send(WsConnectionId id, const nlohmann::json& message) {
    return send(id, message.dump());
}

Result<void, GatewayError> LibWebSocketServer::broadcast(const std::string& message) {
    std::lock_guard<std::mutex> lock(impl_->connectionMutex);
    
    for (const auto& [id, _] : impl_->connections) {
        send(id, message);
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> LibWebSocketServer::broadcast(const nlohmann::json& message) {
    return broadcast(message.dump());
}

void LibWebSocketServer::subscribe(WsConnectionId id, const std::string& topic) {
    std::lock_guard<std::mutex> lock(impl_->subscriptionMutex);
    impl_->topicSubscribers[topic].insert(id);
    impl_->connectionTopics[id].insert(topic);
}

void LibWebSocketServer::unsubscribe(WsConnectionId id, const std::string& topic) {
    std::lock_guard<std::mutex> lock(impl_->subscriptionMutex);
    impl_->topicSubscribers[topic].erase(id);
    impl_->connectionTopics[id].erase(topic);
}

Result<void, GatewayError> LibWebSocketServer::publish(const std::string& topic, const nlohmann::json& message) {
    auto subscribers = impl_->getSubscribers(topic);
    
    nlohmann::json envelope;
    envelope["topic"] = topic;
    envelope["data"] = message;
    envelope["timestamp"] = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    
    std::string payload = envelope.dump();
    
    for (auto id : subscribers) {
        send(id, payload);
    }
    
    return Result<void, GatewayError>::ok();
}

void LibWebSocketServer::setOnOpen(WsOpenCallback callback) {
    impl_->onOpen = std::move(callback);
}

void LibWebSocketServer::setOnMessage(WsMessageCallback callback) {
    impl_->onMessage = std::move(callback);
}

void LibWebSocketServer::setOnClose(WsCloseCallback callback) {
    impl_->onClose = std::move(callback);
}

void LibWebSocketServer::setOnError(WsErrorCallback callback) {
    impl_->onError = std::move(callback);
}

} // namespace gateway

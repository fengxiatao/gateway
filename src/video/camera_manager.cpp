#include "gateway/video/camera_manager.hpp"

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

#include <sstream>
#include <regex>
#include <random>

namespace gateway {

CameraManager::CameraManager() = default;

CameraManager::~CameraManager() {
    shutdown();
}

Result<void, GatewayError> CameraManager::initialize() {
    if (initialized_) {
        return Result<void, GatewayError>::ok();
    }
    
    // 启动状态监控线程
    monitorRunning_ = true;
    monitorThread_ = std::thread(&CameraManager::statusMonitorThread, this);
    
    initialized_ = true;
    return Result<void, GatewayError>::ok();
}

void CameraManager::shutdown() {
    if (!initialized_) {
        return;
    }
    
    monitorRunning_ = false;
    if (monitorThread_.joinable()) {
        monitorThread_.join();
    }
    
    initialized_ = false;
}

Result<std::vector<CameraInfo>, GatewayError> CameraManager::discoverOnvifDevices(uint32_t timeoutSeconds) {
    std::vector<CameraInfo> devices;
    
    // 创建 UDP 套接字
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        return Result<std::vector<CameraInfo>, GatewayError>::err(
            GatewayError::ioError("Failed to create socket"));
    }
    
    // 设置广播选项
    int broadcastEnable = 1;
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &broadcastEnable, sizeof(broadcastEnable));
    
    // 设置超时
    struct timeval tv;
    tv.tv_sec = static_cast<long>(timeoutSeconds);
    tv.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    
    // WS-Discovery 多播地址
    struct sockaddr_in destAddr;
    destAddr.sin_family = AF_INET;
    destAddr.sin_port = htons(3702);  // WS-Discovery 端口
    inet_pton(AF_INET, "239.255.255.250", &destAddr.sin_addr);  // WS-Discovery 多播地址
    
    // 发送探测消息
    std::string probeMessage = buildOnvifProbeMessage();
    sendto(sock, probeMessage.c_str(), probeMessage.size(), 0,
           reinterpret_cast<struct sockaddr*>(&destAddr), sizeof(destAddr));
    
    // 接收响应
    char buffer[65536];
    struct sockaddr_in srcAddr;
    socklen_t srcAddrLen = sizeof(srcAddr);
    
    auto startTime = std::chrono::steady_clock::now();
    while (true) {
        auto elapsed = std::chrono::steady_clock::now() - startTime;
        if (elapsed >= std::chrono::seconds(timeoutSeconds)) {
            break;
        }
        
        ssize_t recvLen = recvfrom(sock, buffer, sizeof(buffer) - 1, 0,
                                    reinterpret_cast<struct sockaddr*>(&srcAddr), &srcAddrLen);
        
        if (recvLen > 0) {
            buffer[recvLen] = '\0';
            auto camera = parseOnvifProbeResponse(buffer);
            if (camera) {
                char ipStr[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &srcAddr.sin_addr, ipStr, INET_ADDRSTRLEN);
                camera->host = ipStr;
                
                // 获取详细信息
                getOnvifDeviceInfo(*camera);
                getOnvifMediaProfiles(*camera);
                
                devices.push_back(*camera);
            }
        } else {
            break;  // 超时或错误
        }
    }
    
    close(sock);
    
    return Result<std::vector<CameraInfo>, GatewayError>::ok(std::move(devices));
}

Result<void, GatewayError> CameraManager::addCamera(const CameraInfo& camera) {
    std::lock_guard<std::mutex> lock(cameraMutex_);
    
    if (cameras_.find(camera.id) != cameras_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Camera already exists: " + camera.id));
    }
    
    cameras_[camera.id] = camera;
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> CameraManager::removeCamera(const std::string& cameraId) {
    std::lock_guard<std::mutex> lock(cameraMutex_);
    
    auto it = cameras_.find(cameraId);
    if (it == cameras_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Camera not found: " + cameraId));
    }
    
    cameras_.erase(it);
    
    return Result<void, GatewayError>::ok();
}

std::optional<CameraInfo> CameraManager::getCamera(const std::string& cameraId) const {
    std::lock_guard<std::mutex> lock(cameraMutex_);
    
    auto it = cameras_.find(cameraId);
    if (it != cameras_.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::vector<CameraInfo> CameraManager::getAllCameras() const {
    std::lock_guard<std::mutex> lock(cameraMutex_);
    
    std::vector<CameraInfo> result;
    result.reserve(cameras_.size());
    
    for (const auto& [_, camera] : cameras_) {
        result.push_back(camera);
    }
    
    return result;
}

size_t CameraManager::cameraCount() const {
    std::lock_guard<std::mutex> lock(cameraMutex_);
    return cameras_.size();
}

Result<std::string, GatewayError> CameraManager::getStreamUrl(const std::string& cameraId, bool mainStream) {
    auto camera = getCamera(cameraId);
    if (!camera) {
        return Result<std::string, GatewayError>::err(
            GatewayError::configError("Camera not found: " + cameraId));
    }
    
    // 如果已有缓存的 URL
    std::string url = mainStream ? camera->mainStreamUrl : camera->subStreamUrl;
    if (!url.empty()) {
        return Result<std::string, GatewayError>::ok(url);
    }
    
    // 根据摄像头类型构建 URL
    if (camera->type == CameraType::ONVIF) {
        return getOnvifStreamUri(*camera, mainStream);
    } else {
        // 构建标准 RTSP URL
        std::stringstream ss;
        ss << "rtsp://";
        if (!camera->username.empty()) {
            ss << camera->username << ":" << camera->password << "@";
        }
        ss << camera->host << ":" << camera->port;
        
        if (mainStream) {
            ss << "/Streaming/Channels/101";  // 海康威视风格
        } else {
            ss << "/Streaming/Channels/102";
        }
        
        return Result<std::string, GatewayError>::ok(ss.str());
    }
}

Result<std::vector<uint8_t>, GatewayError> CameraManager::getSnapshot(const std::string& cameraId) {
    auto camera = getCamera(cameraId);
    if (!camera) {
        return Result<std::vector<uint8_t>, GatewayError>::err(
            GatewayError::configError("Camera not found: " + cameraId));
    }
    
    // TODO: 实际实现需要使用 libcurl 或 ONVIF GetSnapshot
    // 这里返回空数据
    
    return Result<std::vector<uint8_t>, GatewayError>::ok(std::vector<uint8_t>());
}

Result<void, GatewayError> CameraManager::ptzControl(
    const std::string& cameraId,
    PtzCommand command,
    float speed) {
    
    auto camera = getCamera(cameraId);
    if (!camera) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Camera not found: " + cameraId));
    }
    
    if (!camera->supportsPtz) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("Camera", "PTZ not supported"));
    }
    
    if (camera->type == CameraType::ONVIF) {
        return sendOnvifPtzCommand(*camera, command, speed);
    }
    
    // TODO: 实现其他协议的 PTZ 控制
    
    return Result<void, GatewayError>::err(
        GatewayError::protocolError("Camera", "PTZ control not implemented for this camera type"));
}

Result<void, GatewayError> CameraManager::gotoPreset(const std::string& cameraId, int presetIndex) {
    auto camera = getCamera(cameraId);
    if (!camera) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Camera not found: " + cameraId));
    }
    
    // TODO: 实现预置点跳转
    (void)presetIndex;
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> CameraManager::setPreset(
    const std::string& cameraId,
    int presetIndex,
    const std::string& name) {
    
    auto camera = getCamera(cameraId);
    if (!camera) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Camera not found: " + cameraId));
    }
    
    // TODO: 实现预置点设置
    (void)presetIndex;
    (void)name;
    
    return Result<void, GatewayError>::ok();
}

Result<std::vector<std::pair<int, std::string>>, GatewayError> CameraManager::getPresets(const std::string& cameraId) {
    auto camera = getCamera(cameraId);
    if (!camera) {
        return Result<std::vector<std::pair<int, std::string>>, GatewayError>::err(
            GatewayError::configError("Camera not found: " + cameraId));
    }
    
    // TODO: 实现预置点列表获取
    
    return Result<std::vector<std::pair<int, std::string>>, GatewayError>::ok(
        std::vector<std::pair<int, std::string>>());
}

Result<void, GatewayError> CameraManager::refreshStatus(const std::string& cameraId) {
    std::lock_guard<std::mutex> lock(cameraMutex_);
    
    auto it = cameras_.find(cameraId);
    if (it == cameras_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Camera not found: " + cameraId));
    }
    
    // TODO: 实际检查摄像头连接状态
    // 可以尝试连接 RTSP 或发送 ONVIF GetSystemDateAndTime
    
    it->second.status = CameraStatus::Online;
    it->second.lastSeen = std::chrono::system_clock::now();
    
    return Result<void, GatewayError>::ok();
}

void CameraManager::refreshAllStatus() {
    std::vector<std::string> cameraIds;
    
    {
        std::lock_guard<std::mutex> lock(cameraMutex_);
        for (const auto& [id, _] : cameras_) {
            cameraIds.push_back(id);
        }
    }
    
    for (const auto& id : cameraIds) {
        refreshStatus(id);
    }
}

CameraStatus CameraManager::getCameraStatus(const std::string& cameraId) const {
    std::lock_guard<std::mutex> lock(cameraMutex_);
    
    auto it = cameras_.find(cameraId);
    if (it != cameras_.end()) {
        return it->second.status;
    }
    return CameraStatus::Unknown;
}

size_t CameraManager::onlineCameraCount() const {
    std::lock_guard<std::mutex> lock(cameraMutex_);
    
    size_t count = 0;
    for (const auto& [_, camera] : cameras_) {
        if (camera.status == CameraStatus::Online || camera.status == CameraStatus::Recording) {
            count++;
        }
    }
    return count;
}

uint64_t CameraManager::subscribeEvent(CameraEventCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    uint64_t id = nextCallbackId_++;
    eventCallbacks_[id] = std::move(callback);
    return id;
}

void CameraManager::unsubscribeEvent(uint64_t subscriptionId) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    eventCallbacks_.erase(subscriptionId);
}

Result<void, GatewayError> CameraManager::startEventListener(const std::string& cameraId) {
    auto camera = getCamera(cameraId);
    if (!camera) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Camera not found: " + cameraId));
    }
    
    // TODO: 实现 ONVIF 事件订阅
    // 使用 ONVIF Event 服务的 CreatePullPointSubscription
    
    return Result<void, GatewayError>::ok();
}

void CameraManager::stopEventListener(const std::string& cameraId) {
    // TODO: 取消 ONVIF 事件订阅
    (void)cameraId;
}

std::string CameraManager::buildOnvifProbeMessage() {
    // 生成消息 ID
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 15);
    
    std::stringstream uuidSs;
    uuidSs << std::hex;
    for (int i = 0; i < 32; ++i) {
        if (i == 8 || i == 12 || i == 16 || i == 20) {
            uuidSs << "-";
        }
        uuidSs << dis(gen);
    }
    std::string uuid = uuidSs.str();
    
    // WS-Discovery Probe 消息
    std::stringstream ss;
    ss << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
       << "<s:Envelope xmlns:s=\"http://www.w3.org/2003/05/soap-envelope\" "
       << "xmlns:a=\"http://schemas.xmlsoap.org/ws/2004/08/addressing\" "
       << "xmlns:d=\"http://schemas.xmlsoap.org/ws/2005/04/discovery\" "
       << "xmlns:dn=\"http://www.onvif.org/ver10/network/wsdl\">"
       << "<s:Header>"
       << "<a:Action>http://schemas.xmlsoap.org/ws/2005/04/discovery/Probe</a:Action>"
       << "<a:MessageID>urn:uuid:" << uuid << "</a:MessageID>"
       << "<a:To>urn:schemas-xmlsoap-org:ws:2005:04:discovery</a:To>"
       << "</s:Header>"
       << "<s:Body>"
       << "<d:Probe>"
       << "<d:Types>dn:NetworkVideoTransmitter</d:Types>"
       << "</d:Probe>"
       << "</s:Body>"
       << "</s:Envelope>";
    
    return ss.str();
}

std::optional<CameraInfo> CameraManager::parseOnvifProbeResponse(const std::string& response) {
    CameraInfo camera;
    camera.type = CameraType::ONVIF;
    
    // 简单解析 XAddrs
    std::regex xaddrsRegex(R"(<[^:]*:XAddrs>([^<]+)</[^:]*:XAddrs>)");
    std::smatch match;
    
    if (std::regex_search(response, match, xaddrsRegex)) {
        camera.onvifUrl = match[1].str();
        
        // 从 URL 中提取 ID
        std::hash<std::string> hasher;
        camera.id = "onvif_" + std::to_string(hasher(camera.onvifUrl) & 0xFFFFFF);
        
        return camera;
    }
    
    return std::nullopt;
}

Result<void, GatewayError> CameraManager::getOnvifDeviceInfo(CameraInfo& camera) {
    // TODO: 实际实现需要发送 ONVIF GetDeviceInformation 请求
    // 使用 gSOAP 或手动构建 SOAP 请求
    
    camera.name = "ONVIF Camera";
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> CameraManager::getOnvifMediaProfiles(CameraInfo& camera) {
    // TODO: 实际实现需要发送 ONVIF GetProfiles 请求
    
    camera.profileToken = "Profile_1";
    camera.supportsPtz = true;
    camera.supportsPreset = true;
    
    return Result<void, GatewayError>::ok();
}

Result<std::string, GatewayError> CameraManager::getOnvifStreamUri(const CameraInfo& camera, bool mainStream) {
    // TODO: 实际实现需要发送 ONVIF GetStreamUri 请求
    (void)mainStream;
    
    std::stringstream ss;
    ss << "rtsp://";
    if (!camera.username.empty()) {
        ss << camera.username << ":" << camera.password << "@";
    }
    ss << camera.host << ":" << camera.port << "/onvif1";
    
    return Result<std::string, GatewayError>::ok(ss.str());
}

Result<void, GatewayError> CameraManager::sendOnvifPtzCommand(
    const CameraInfo& camera,
    PtzCommand command,
    float speed) {
    
    // TODO: 实际实现需要发送 ONVIF ContinuousMove/Stop 请求
    (void)camera;
    (void)command;
    (void)speed;
    
    return Result<void, GatewayError>::ok();
}

void CameraManager::notifyEvent(const CameraEvent& event) {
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

void CameraManager::statusMonitorThread() {
    while (monitorRunning_) {
        // 等待指定间隔
        for (uint32_t i = 0; i < monitorIntervalSeconds_ * 10 && monitorRunning_; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        
        if (!monitorRunning_) {
            break;
        }
        
        // 刷新所有摄像头状态
        refreshAllStatus();
    }
}

} // namespace gateway

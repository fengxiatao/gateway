#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"

#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <atomic>
#include <thread>
#include <functional>
#include <unordered_map>
#include <chrono>
#include <nlohmann/json.hpp>

namespace gateway {

/**
 * @brief 摄像头类型
 */
enum class CameraType {
    Unknown,
    ONVIF,          // ONVIF 协议摄像头
    RTSP,           // 纯 RTSP 摄像头
    Hikvision,      // 海康威视私有协议
    Dahua           // 大华私有协议
};

inline const char* cameraTypeToString(CameraType type) {
    switch (type) {
        case CameraType::ONVIF:     return "onvif";
        case CameraType::RTSP:      return "rtsp";
        case CameraType::Hikvision: return "hikvision";
        case CameraType::Dahua:     return "dahua";
        default:                    return "unknown";
    }
}

/**
 * @brief 摄像头状态
 */
enum class CameraStatus {
    Unknown,
    Online,
    Offline,
    Recording,
    Error
};

/**
 * @brief 摄像头信息
 */
struct CameraInfo {
    std::string id;                         // 摄像头 ID
    std::string name;                       // 名称
    CameraType type = CameraType::Unknown;
    std::string host;                       // IP 地址
    uint16_t port = 554;                    // RTSP 端口
    std::string username;                   // 用户名
    std::string password;                   // 密码
    
    // 视频流信息
    std::string mainStreamUrl;              // 主码流 URL
    std::string subStreamUrl;               // 子码流 URL
    int width = 1920;                       // 分辨率
    int height = 1080;
    int fps = 25;                           // 帧率
    
    // ONVIF 特定
    std::string onvifUrl;                   // ONVIF 服务地址
    std::string profileToken;               // ONVIF Profile Token
    
    // PTZ 信息
    bool supportsPtz = false;               // 是否支持云台
    bool supportsPreset = false;            // 是否支持预置点
    
    CameraStatus status = CameraStatus::Unknown;
    std::chrono::system_clock::time_point lastSeen;
};

/**
 * @brief PTZ 命令
 */
enum class PtzCommand {
    Stop,
    Up,
    Down,
    Left,
    Right,
    UpLeft,
    UpRight,
    DownLeft,
    DownRight,
    ZoomIn,
    ZoomOut,
    FocusNear,
    FocusFar
};

/**
 * @brief 摄像头事件类型
 */
enum class CameraEventType {
    MotionDetected,     // 移动检测
    LineDetected,       // 越界检测
    FaceDetected,       // 人脸检测
    AlarmTriggered,     // 报警触发
    StatusChanged       // 状态变化
};

/**
 * @brief 摄像头事件
 */
struct CameraEvent {
    std::string cameraId;
    CameraEventType type;
    std::chrono::system_clock::time_point timestamp;
    nlohmann::json data;                    // 事件数据
};

/**
 * @brief 摄像头事件回调
 */
using CameraEventCallback = std::function<void(const CameraEvent&)>;

/**
 * @brief 摄像头管理器
 * 
 * 功能:
 * - ONVIF 设备发现和管理
 * - RTSP 流获取
 * - PTZ 云台控制
 * - 事件订阅
 */
class CameraManager {
public:
    CameraManager();
    ~CameraManager();
    
    /**
     * @brief 初始化
     */
    Result<void, GatewayError> initialize();
    
    /**
     * @brief 关闭
     */
    void shutdown();
    
    // ========================================================================
    // ONVIF 设备发现
    // ========================================================================
    
    /**
     * @brief 发现 ONVIF 设备
     * @param timeoutSeconds 超时时间 (秒)
     * @return 发现的设备列表
     */
    Result<std::vector<CameraInfo>, GatewayError> discoverOnvifDevices(uint32_t timeoutSeconds = 5);
    
    // ========================================================================
    // 摄像头管理
    // ========================================================================
    
    /**
     * @brief 添加摄像头
     * @param camera 摄像头信息
     */
    Result<void, GatewayError> addCamera(const CameraInfo& camera);
    
    /**
     * @brief 删除摄像头
     * @param cameraId 摄像头 ID
     */
    Result<void, GatewayError> removeCamera(const std::string& cameraId);
    
    /**
     * @brief 获取摄像头信息
     */
    std::optional<CameraInfo> getCamera(const std::string& cameraId) const;
    
    /**
     * @brief 获取所有摄像头
     */
    std::vector<CameraInfo> getAllCameras() const;
    
    /**
     * @brief 获取摄像头数量
     */
    size_t cameraCount() const;
    
    // ========================================================================
    // 视频流
    // ========================================================================
    
    /**
     * @brief 获取 RTSP 流地址
     * @param cameraId 摄像头 ID
     * @param mainStream 是否主码流
     */
    Result<std::string, GatewayError> getStreamUrl(const std::string& cameraId, bool mainStream = true);
    
    /**
     * @brief 获取快照
     * @param cameraId 摄像头 ID
     * @return 图片数据 (JPEG)
     */
    Result<std::vector<uint8_t>, GatewayError> getSnapshot(const std::string& cameraId);
    
    // ========================================================================
    // PTZ 控制
    // ========================================================================
    
    /**
     * @brief 发送 PTZ 命令
     * @param cameraId 摄像头 ID
     * @param command PTZ 命令
     * @param speed 速度 (0.0-1.0)
     */
    Result<void, GatewayError> ptzControl(
        const std::string& cameraId,
        PtzCommand command,
        float speed = 0.5f);
    
    /**
     * @brief 转到预置点
     * @param cameraId 摄像头 ID
     * @param presetIndex 预置点索引
     */
    Result<void, GatewayError> gotoPreset(const std::string& cameraId, int presetIndex);
    
    /**
     * @brief 设置预置点
     * @param cameraId 摄像头 ID
     * @param presetIndex 预置点索引
     * @param name 预置点名称
     */
    Result<void, GatewayError> setPreset(
        const std::string& cameraId,
        int presetIndex,
        const std::string& name = "");
    
    /**
     * @brief 获取预置点列表
     * @param cameraId 摄像头 ID
     */
    Result<std::vector<std::pair<int, std::string>>, GatewayError> getPresets(const std::string& cameraId);
    
    // ========================================================================
    // 状态监控
    // ========================================================================
    
    /**
     * @brief 刷新摄像头状态
     * @param cameraId 摄像头 ID
     */
    Result<void, GatewayError> refreshStatus(const std::string& cameraId);
    
    /**
     * @brief 刷新所有摄像头状态
     */
    void refreshAllStatus();
    
    /**
     * @brief 获取摄像头状态
     */
    CameraStatus getCameraStatus(const std::string& cameraId) const;
    
    /**
     * @brief 获取在线摄像头数量
     */
    size_t onlineCameraCount() const;
    
    // ========================================================================
    // 事件订阅
    // ========================================================================
    
    /**
     * @brief 订阅摄像头事件
     * @param callback 事件回调
     * @return 订阅 ID
     */
    uint64_t subscribeEvent(CameraEventCallback callback);
    
    /**
     * @brief 取消订阅
     * @param subscriptionId 订阅 ID
     */
    void unsubscribeEvent(uint64_t subscriptionId);
    
    /**
     * @brief 开始事件监听 (ONVIF 事件订阅)
     * @param cameraId 摄像头 ID
     */
    Result<void, GatewayError> startEventListener(const std::string& cameraId);
    
    /**
     * @brief 停止事件监听
     * @param cameraId 摄像头 ID
     */
    void stopEventListener(const std::string& cameraId);

private:
    // ONVIF 探测消息
    std::string buildOnvifProbeMessage();
    
    // 解析 ONVIF 探测响应
    std::optional<CameraInfo> parseOnvifProbeResponse(const std::string& response);
    
    // 获取 ONVIF 设备信息
    Result<void, GatewayError> getOnvifDeviceInfo(CameraInfo& camera);
    
    // 获取 ONVIF 媒体配置
    Result<void, GatewayError> getOnvifMediaProfiles(CameraInfo& camera);
    
    // 获取 ONVIF 流 URI
    Result<std::string, GatewayError> getOnvifStreamUri(const CameraInfo& camera, bool mainStream);
    
    // 发送 ONVIF PTZ 命令
    Result<void, GatewayError> sendOnvifPtzCommand(
        const CameraInfo& camera,
        PtzCommand command,
        float speed);
    
    // 通知事件
    void notifyEvent(const CameraEvent& event);
    
    // 状态监控线程
    void statusMonitorThread();
    
    std::atomic<bool> initialized_{false};
    
    // 摄像头存储
    mutable std::mutex cameraMutex_;
    std::unordered_map<std::string, CameraInfo> cameras_;
    
    // 事件订阅
    mutable std::mutex callbackMutex_;
    std::unordered_map<uint64_t, CameraEventCallback> eventCallbacks_;
    uint64_t nextCallbackId_ = 1;
    
    // 状态监控
    std::thread monitorThread_;
    std::atomic<bool> monitorRunning_{false};
    uint32_t monitorIntervalSeconds_ = 30;
};

} // namespace gateway

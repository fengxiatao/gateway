#pragma once

#include "gateway/device/device_driver.hpp"
#include <atomic>
#include <queue>
#include <functional>

namespace gateway {

/**
 * @brief 门禁事件类型
 */
enum class AccessEventType {
    FaceRecognized,      // 人脸识别成功
    FaceUnknown,         // 未知人脸
    DoorOpened,          // 门已打开
    DoorClosed,          // 门已关闭
    Alarm,               // 报警
    DeviceOnline,        // 设备上线
    DeviceOffline        // 设备离线
};

inline const char* accessEventTypeToString(AccessEventType type) {
    switch (type) {
        case AccessEventType::FaceRecognized: return "face_recognized";
        case AccessEventType::FaceUnknown:    return "face_unknown";
        case AccessEventType::DoorOpened:     return "door_opened";
        case AccessEventType::DoorClosed:     return "door_closed";
        case AccessEventType::Alarm:          return "alarm";
        case AccessEventType::DeviceOnline:   return "device_online";
        case AccessEventType::DeviceOffline:  return "device_offline";
        default:                              return "unknown";
    }
}

/**
 * @brief 门禁事件
 */
struct AccessEvent {
    AccessEventType type;
    std::string userId;                         // 用户 ID (人脸识别时)
    std::string userName;                       // 用户名称
    double confidence = 0.0;                    // 识别置信度 (0-1)
    std::string imageUrl;                       // 抓拍图片 URL
    std::chrono::system_clock::time_point timestamp;
    nlohmann::json extra;                       // 额外数据
};

/**
 * @brief 门禁状态
 */
struct FaceAccessState {
    bool isOnline = false;
    bool doorOpen = false;                      // 门开关状态
    uint32_t todayPassCount = 0;                // 今日通行人数
    uint32_t registeredFaceCount = 0;           // 已注册人脸数量
    std::chrono::system_clock::time_point lastEvent;
    std::string lastUserId;
    std::string lastUserName;
};

/**
 * @brief 门禁事件回调
 */
using AccessEventCallback = std::function<void(const AccessEvent&)>;

/**
 * @brief 人脸门禁控制器
 * 
 * 通过 HTTP API 与人脸门禁设备通信
 * 支持事件订阅、远程开门、人脸库管理等功能
 * 
 * 支持的门禁厂商 API 风格:
 * - 海康威视 (ISAPI)
 * - 大华 (HTTP)
 * - 宇视 (HTTP)
 * - 通用 HTTP REST API
 */
class FaceAccessController : public IDeviceDriver {
public:
    /**
     * @brief 构造函数
     * @param deviceId 设备 ID
     */
    explicit FaceAccessController(const std::string& deviceId);
    ~FaceAccessController() override;
    
    // IDeviceDriver 接口实现
    DeviceType deviceType() const override { return DeviceType::FaceAccess; }
    const std::string& deviceId() const override { return deviceId_; }
    Result<void, GatewayError> initialize(const nlohmann::json& config) override;
    Result<void, GatewayError> start() override;
    void stop() override;
    bool isRunning() const override { return running_; }
    DeviceDriverStatus status() const override;
    Result<void, GatewayError> poll() override;
    nlohmann::json getState() const override;
    
    // ========================================================================
    // 门禁控制接口
    // ========================================================================
    
    /**
     * @brief 远程开门
     */
    Result<void, GatewayError> openDoor();
    
    /**
     * @brief 远程关门 (如果支持)
     */
    Result<void, GatewayError> closeDoor();
    
    /**
     * @brief 常开模式
     * @param enable 是否启用
     */
    Result<void, GatewayError> setAlwaysOpen(bool enable);
    
    /**
     * @brief 触发报警
     */
    Result<void, GatewayError> triggerAlarm();
    
    /**
     * @brief 清除报警
     */
    Result<void, GatewayError> clearAlarm();
    
    // ========================================================================
    // 人脸库管理
    // ========================================================================
    
    /**
     * @brief 添加人脸
     * @param userId 用户 ID
     * @param userName 用户名称
     * @param faceImageBase64 人脸图片 (Base64 编码)
     */
    Result<void, GatewayError> addFace(
        const std::string& userId,
        const std::string& userName,
        const std::string& faceImageBase64);
    
    /**
     * @brief 删除人脸
     * @param userId 用户 ID
     */
    Result<void, GatewayError> deleteFace(const std::string& userId);
    
    /**
     * @brief 获取人脸列表
     */
    Result<std::vector<std::pair<std::string, std::string>>, GatewayError> listFaces();
    
    /**
     * @brief 清空人脸库
     */
    Result<void, GatewayError> clearAllFaces();
    
    // ========================================================================
    // 事件订阅
    // ========================================================================
    
    /**
     * @brief 订阅门禁事件
     * @param callback 事件回调
     * @return 订阅 ID
     */
    uint64_t subscribeEvent(AccessEventCallback callback);
    
    /**
     * @brief 取消订阅
     * @param subscriptionId 订阅 ID
     */
    void unsubscribeEvent(uint64_t subscriptionId);
    
    /**
     * @brief 获取最近事件
     * @param count 事件数量
     */
    std::vector<AccessEvent> getRecentEvents(size_t count = 10) const;
    
    // ========================================================================
    // 状态查询
    // ========================================================================
    
    /**
     * @brief 获取门禁状态
     */
    FaceAccessState getAccessState() const;
    
    /**
     * @brief 检查门是否打开
     */
    bool isDoorOpen() const;
    
    /**
     * @brief 获取今日通行人数
     */
    uint32_t getTodayPassCount() const;
    
    // ========================================================================
    // 配置接口
    // ========================================================================
    
    /**
     * @brief 设置设备 IP 地址
     */
    void setHost(const std::string& host) { host_ = host; }
    
    /**
     * @brief 设置设备端口
     */
    void setPort(uint16_t port) { port_ = port; }
    
    /**
     * @brief 设置认证凭据
     */
    void setCredentials(const std::string& username, const std::string& password);
    
    /**
     * @brief 设置 API 类型
     * @param type "hikvision", "dahua", "generic"
     */
    void setApiType(const std::string& type) { apiType_ = type; }

private:
    // HTTP 请求方法
    Result<nlohmann::json, GatewayError> httpGet(const std::string& path);
    Result<nlohmann::json, GatewayError> httpPost(const std::string& path, const nlohmann::json& body);
    Result<nlohmann::json, GatewayError> httpPut(const std::string& path, const nlohmann::json& body);
    Result<nlohmann::json, GatewayError> httpDelete(const std::string& path);
    
    // API 适配层
    std::string buildUrl(const std::string& path);
    void addAuthHeaders(/* curl handle */);
    
    // 事件轮询
    Result<void, GatewayError> pollEvents();
    
    // 通知事件
    void notifyEvent(const AccessEvent& event);
    
    // 更新通信状态
    void updateCommunicationSuccess();
    void updateCommunicationError(const std::string& error);
    
    std::string deviceId_;
    std::string host_;
    uint16_t port_ = 80;
    std::string username_;
    std::string password_;
    std::string apiType_ = "generic";
    
    // 状态
    FaceAccessState state_;
    DeviceDriverStatus status_;
    mutable std::mutex stateMutex_;
    std::atomic<bool> running_{false};
    
    // 事件历史
    static constexpr size_t MAX_EVENT_HISTORY = 100;
    std::deque<AccessEvent> eventHistory_;
    mutable std::mutex eventMutex_;
    
    // 事件订阅
    std::unordered_map<uint64_t, AccessEventCallback> eventCallbacks_;
    uint64_t nextCallbackId_ = 1;
    mutable std::mutex callbackMutex_;
};

} // namespace gateway

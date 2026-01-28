#pragma once

#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"
#include "gateway/model/device_template.hpp"
#include "gateway/template/template_parser.hpp"
#include "gateway/template/template_serializer.hpp"
#include <string>
#include <memory>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <future>
#include <functional>

namespace gateway {

/**
 * @brief 模板管理器接口
 * 
 * 负责设备模板的加载、存储、更新和持久化
 */
class ITemplateManager {
public:
    virtual ~ITemplateManager() = default;
    
    /**
     * @brief 从 JSON 字符串加载设备模板
     * @param json JSON 字符串
     * @return 加载结果，成功返回模板 ID
     */
    virtual std::future<Result<TemplateId, GatewayError>> loadTemplate(const std::string& json) = 0;
    
    /**
     * @brief 获取已加载的设备模板
     * @param id 模板 ID
     * @return 模板指针，如果不存在返回 nullptr
     */
    virtual std::shared_ptr<DeviceTemplate> getTemplate(const TemplateId& id) = 0;
    
    /**
     * @brief 热更新设备模板
     * @param id 模板 ID
     * @param json 新的 JSON 字符串
     * @return 更新结果
     */
    virtual std::future<Result<void, GatewayError>> updateTemplate(const TemplateId& id, const std::string& json) = 0;
    
    /**
     * @brief 删除设备模板
     * @param id 模板 ID
     * @return 删除结果
     */
    virtual std::future<Result<void, GatewayError>> removeTemplate(const TemplateId& id) = 0;
    
    /**
     * @brief 列出所有模板 ID
     * @return 模板 ID 列表
     */
    virtual std::vector<TemplateId> listTemplates() = 0;
    
    /**
     * @brief 获取模板数量
     * @return 模板数量
     */
    virtual size_t templateCount() const = 0;
    
    /**
     * @brief 检查模板是否存在
     * @param id 模板 ID
     * @return 是否存在
     */
    virtual bool hasTemplate(const TemplateId& id) const = 0;
    
    /**
     * @brief 持久化所有模板到本地存储
     * @return 持久化结果
     */
    virtual std::future<Result<void, GatewayError>> persistTemplates() = 0;
    
    /**
     * @brief 从本地存储恢复模板
     * @return 恢复的模板数量
     */
    virtual std::future<Result<size_t, GatewayError>> restoreTemplates() = 0;
    
    /**
     * @brief 设置存储目录
     * @param path 存储目录路径
     */
    virtual void setStoragePath(const std::string& path) = 0;
    
    /**
     * @brief 获取存储目录
     * @return 存储目录路径
     */
    virtual std::string getStoragePath() const = 0;
};

/**
 * @brief 模板管理器实现
 * 
 * 线程安全的模板管理器，支持模板的 CRUD 操作和持久化
 */
class TemplateManager : public ITemplateManager {
public:
    /**
     * @brief 构造函数
     * @param storagePath 模板存储目录路径
     */
    explicit TemplateManager(const std::string& storagePath = "./templates");
    
    ~TemplateManager() override = default;
    
    // 禁止拷贝
    TemplateManager(const TemplateManager&) = delete;
    TemplateManager& operator=(const TemplateManager&) = delete;
    
    // 允许移动
    TemplateManager(TemplateManager&&) = default;
    TemplateManager& operator=(TemplateManager&&) = default;
    
    std::future<Result<TemplateId, GatewayError>> loadTemplate(const std::string& json) override;
    std::shared_ptr<DeviceTemplate> getTemplate(const TemplateId& id) override;
    std::future<Result<void, GatewayError>> updateTemplate(const TemplateId& id, const std::string& json) override;
    std::future<Result<void, GatewayError>> removeTemplate(const TemplateId& id) override;
    std::vector<TemplateId> listTemplates() override;
    size_t templateCount() const override;
    bool hasTemplate(const TemplateId& id) const override;
    std::future<Result<void, GatewayError>> persistTemplates() override;
    std::future<Result<size_t, GatewayError>> restoreTemplates() override;
    void setStoragePath(const std::string& path) override;
    std::string getStoragePath() const override;

private:
    // 内部同步版本的方法
    Result<TemplateId, GatewayError> loadTemplateSync(const std::string& json);
    Result<void, GatewayError> updateTemplateSync(const TemplateId& id, const std::string& json);
    Result<void, GatewayError> removeTemplateSync(const TemplateId& id);
    Result<void, GatewayError> persistTemplatesSync();
    Result<size_t, GatewayError> restoreTemplatesSync();
    
    // 持久化单个模板
    Result<void, GatewayError> persistTemplate(const DeviceTemplate& tmpl);
    
    // 获取模板文件路径
    std::string getTemplateFilePath(const TemplateId& id) const;
    
    mutable std::mutex mutex_;
    std::unordered_map<TemplateId, std::shared_ptr<DeviceTemplate>> templates_;
    std::string storagePath_;
    std::unique_ptr<ITemplateParser> parser_;
    std::unique_ptr<ITemplateSerializer> serializer_;
};

} // namespace gateway

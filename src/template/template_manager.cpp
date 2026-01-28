#include "gateway/template/template_manager.hpp"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>

namespace fs = std::filesystem;

namespace gateway {

TemplateManager::TemplateManager(const std::string& storagePath)
    : storagePath_(storagePath)
    , parser_(std::make_unique<JsonTemplateParser>())
    , serializer_(std::make_unique<JsonTemplateSerializer>())
{
}

std::future<Result<TemplateId, GatewayError>> TemplateManager::loadTemplate(const std::string& json) {
    return std::async(std::launch::async, [this, json]() {
        return loadTemplateSync(json);
    });
}

Result<TemplateId, GatewayError> TemplateManager::loadTemplateSync(const std::string& json) {
    // 解析模板
    auto parseResult = parser_->parse(json);
    if (parseResult.is_err()) {
        return Result<TemplateId, GatewayError>::err(parseResult.error());
    }
    
    auto tmpl = std::make_shared<DeviceTemplate>(std::move(parseResult.value()));
    TemplateId id = tmpl->id;
    
    // 线程安全地添加到存储
    {
        std::lock_guard<std::mutex> lock(mutex_);
        templates_[id] = tmpl;
    }
    
    return Result<TemplateId, GatewayError>::ok(id);
}

std::shared_ptr<DeviceTemplate> TemplateManager::getTemplate(const TemplateId& id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = templates_.find(id);
    if (it != templates_.end()) {
        return it->second;
    }
    return nullptr;
}

std::future<Result<void, GatewayError>> TemplateManager::updateTemplate(
    const TemplateId& id, const std::string& json) {
    return std::async(std::launch::async, [this, id, json]() {
        return updateTemplateSync(id, json);
    });
}

Result<void, GatewayError> TemplateManager::updateTemplateSync(
    const TemplateId& id, const std::string& json) {
    // 检查模板是否存在
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (templates_.find(id) == templates_.end()) {
            return Result<void, GatewayError>::err(
                GatewayError::configError("Template not found: " + id));
        }
    }
    
    // 解析新模板
    auto parseResult = parser_->parse(json);
    if (parseResult.is_err()) {
        return Result<void, GatewayError>::err(parseResult.error());
    }
    
    auto newTmpl = std::make_shared<DeviceTemplate>(std::move(parseResult.value()));
    
    // 验证 ID 匹配
    if (newTmpl->id != id) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Template ID mismatch: expected " + id + ", got " + newTmpl->id));
    }
    
    // 线程安全地更新
    {
        std::lock_guard<std::mutex> lock(mutex_);
        templates_[id] = newTmpl;
    }
    
    return Result<void, GatewayError>::ok();
}

std::future<Result<void, GatewayError>> TemplateManager::removeTemplate(const TemplateId& id) {
    return std::async(std::launch::async, [this, id]() {
        return removeTemplateSync(id);
    });
}

Result<void, GatewayError> TemplateManager::removeTemplateSync(const TemplateId& id) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = templates_.find(id);
    if (it == templates_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Template not found: " + id));
    }
    
    templates_.erase(it);
    
    // 删除持久化文件（如果存在）
    std::string filePath = getTemplateFilePath(id);
    std::error_code ec;
    if (fs::exists(filePath, ec)) {
        fs::remove(filePath, ec);
        // 忽略删除错误，模板已从内存中移除
    }
    
    return Result<void, GatewayError>::ok();
}

std::vector<TemplateId> TemplateManager::listTemplates() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::vector<TemplateId> ids;
    ids.reserve(templates_.size());
    
    for (const auto& [id, _] : templates_) {
        ids.push_back(id);
    }
    
    // 排序以保证一致的顺序
    std::sort(ids.begin(), ids.end());
    
    return ids;
}

size_t TemplateManager::templateCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return templates_.size();
}

bool TemplateManager::hasTemplate(const TemplateId& id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return templates_.find(id) != templates_.end();
}

std::future<Result<void, GatewayError>> TemplateManager::persistTemplates() {
    return std::async(std::launch::async, [this]() {
        return persistTemplatesSync();
    });
}

Result<void, GatewayError> TemplateManager::persistTemplatesSync() {
    // 创建存储目录
    std::error_code ec;
    if (!fs::exists(storagePath_, ec)) {
        if (!fs::create_directories(storagePath_, ec)) {
            return Result<void, GatewayError>::err(
                GatewayError::ioError("Failed to create storage directory: " + storagePath_));
        }
    }
    
    // 获取所有模板的快照
    std::vector<std::shared_ptr<DeviceTemplate>> templatesCopy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        templatesCopy.reserve(templates_.size());
        for (const auto& [_, tmpl] : templates_) {
            templatesCopy.push_back(tmpl);
        }
    }
    
    // 持久化每个模板
    for (const auto& tmpl : templatesCopy) {
        auto result = persistTemplate(*tmpl);
        if (result.is_err()) {
            return result;
        }
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> TemplateManager::persistTemplate(const DeviceTemplate& tmpl) {
    // 序列化模板
    auto jsonResult = serializer_->serializePretty(tmpl);
    if (jsonResult.is_err()) {
        return Result<void, GatewayError>::err(jsonResult.error());
    }
    
    std::string filePath = getTemplateFilePath(tmpl.id);
    std::string tempPath = filePath + ".tmp";
    
    // 原子写入：先写入临时文件，再重命名
    {
        std::ofstream file(tempPath);
        if (!file.is_open()) {
            return Result<void, GatewayError>::err(
                GatewayError::ioError("Failed to open file for writing: " + tempPath));
        }
        
        file << jsonResult.value();
        file.flush();
        
        if (!file.good()) {
            return Result<void, GatewayError>::err(
                GatewayError::ioError("Failed to write to file: " + tempPath));
        }
    }
    
    // 重命名临时文件为目标文件（原子操作）
    std::error_code ec;
    fs::rename(tempPath, filePath, ec);
    if (ec) {
        // 清理临时文件
        fs::remove(tempPath, ec);
        return Result<void, GatewayError>::err(
            GatewayError::ioError("Failed to rename temp file: " + ec.message()));
    }
    
    return Result<void, GatewayError>::ok();
}

std::future<Result<size_t, GatewayError>> TemplateManager::restoreTemplates() {
    return std::async(std::launch::async, [this]() {
        return restoreTemplatesSync();
    });
}

Result<size_t, GatewayError> TemplateManager::restoreTemplatesSync() {
    std::error_code ec;
    
    // 检查存储目录是否存在
    if (!fs::exists(storagePath_, ec)) {
        // 目录不存在，没有模板需要恢复
        return Result<size_t, GatewayError>::ok(0);
    }
    
    if (!fs::is_directory(storagePath_, ec)) {
        return Result<size_t, GatewayError>::err(
            GatewayError::ioError("Storage path is not a directory: " + storagePath_));
    }
    
    size_t loadedCount = 0;
    
    // 遍历目录中的所有 .json 文件
    for (const auto& entry : fs::directory_iterator(storagePath_, ec)) {
        if (ec) {
            return Result<size_t, GatewayError>::err(
                GatewayError::ioError("Failed to iterate directory: " + ec.message()));
        }
        
        if (!entry.is_regular_file()) {
            continue;
        }
        
        auto path = entry.path();
        if (path.extension() != ".json") {
            continue;
        }
        
        // 读取文件内容
        std::ifstream file(path);
        if (!file.is_open()) {
            // 跳过无法打开的文件
            continue;
        }
        
        std::stringstream buffer;
        buffer << file.rdbuf();
        std::string json = buffer.str();
        
        // 加载模板
        auto loadResult = loadTemplateSync(json);
        if (loadResult.is_ok()) {
            loadedCount++;
        }
        // 忽略加载失败的模板，继续处理其他模板
    }
    
    return Result<size_t, GatewayError>::ok(loadedCount);
}

void TemplateManager::setStoragePath(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    storagePath_ = path;
}

std::string TemplateManager::getStoragePath() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return storagePath_;
}

std::string TemplateManager::getTemplateFilePath(const TemplateId& id) const {
    return storagePath_ + "/" + id + ".json";
}

} // namespace gateway

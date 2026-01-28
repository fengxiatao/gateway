#include "gateway/cloud/cloud_bridge.hpp"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstring>

namespace gateway {

// ============================================================================
// CloudBridgeFactory 实现
// ============================================================================

CloudBridgeFactory& CloudBridgeFactory::instance() {
    static CloudBridgeFactory factory;
    return factory;
}

void CloudBridgeFactory::registerBridge(CloudPlatformType type, CloudBridgeCreator creator) {
    creators_[type] = std::move(creator);
}

std::unique_ptr<ICloudBridge> CloudBridgeFactory::createBridge(CloudPlatformType type) {
    auto it = creators_.find(type);
    if (it != creators_.end()) {
        return it->second();
    }
    return nullptr;
}

bool CloudBridgeFactory::hasBridge(CloudPlatformType type) const {
    return creators_.find(type) != creators_.end();
}

std::vector<CloudPlatformType> CloudBridgeFactory::registeredTypes() const {
    std::vector<CloudPlatformType> types;
    types.reserve(creators_.size());
    for (const auto& [type, _] : creators_) {
        types.push_back(type);
    }
    return types;
}

// ============================================================================
// InMemoryCredentialStore 实现
// ============================================================================

Result<void, GatewayError> InMemoryCredentialStore::store(
    const std::string& key, const CloudCredentials& credentials) {
    credentials_[key] = credentials;
    return Result<void, GatewayError>::ok();
}

Result<CloudCredentials, GatewayError> InMemoryCredentialStore::retrieve(const std::string& key) {
    auto it = credentials_.find(key);
    if (it == credentials_.end()) {
        return Result<CloudCredentials, GatewayError>::err(
            GatewayError::configError("Credential not found: " + key));
    }
    return Result<CloudCredentials, GatewayError>::ok(it->second);
}

Result<void, GatewayError> InMemoryCredentialStore::remove(const std::string& key) {
    auto it = credentials_.find(key);
    if (it == credentials_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Credential not found: " + key));
    }
    credentials_.erase(it);
    return Result<void, GatewayError>::ok();
}

bool InMemoryCredentialStore::exists(const std::string& key) const {
    return credentials_.find(key) != credentials_.end();
}

std::vector<std::string> InMemoryCredentialStore::listKeys() const {
    std::vector<std::string> keys;
    keys.reserve(credentials_.size());
    for (const auto& [key, _] : credentials_) {
        keys.push_back(key);
    }
    return keys;
}


// ============================================================================
// FileCredentialStore 实现
// ============================================================================

FileCredentialStore::FileCredentialStore(const std::string& storagePath, const std::string& encryptionKey)
    : storagePath_(storagePath)
    , encryptionKey_(encryptionKey)
{}

Result<void, GatewayError> FileCredentialStore::store(
    const std::string& key, const CloudCredentials& credentials) {
    credentials_[key] = credentials;
    return save();
}

Result<CloudCredentials, GatewayError> FileCredentialStore::retrieve(const std::string& key) {
    auto it = credentials_.find(key);
    if (it == credentials_.end()) {
        return Result<CloudCredentials, GatewayError>::err(
            GatewayError::configError("Credential not found: " + key));
    }
    return Result<CloudCredentials, GatewayError>::ok(it->second);
}

Result<void, GatewayError> FileCredentialStore::remove(const std::string& key) {
    auto it = credentials_.find(key);
    if (it == credentials_.end()) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Credential not found: " + key));
    }
    credentials_.erase(it);
    return save();
}

bool FileCredentialStore::exists(const std::string& key) const {
    return credentials_.find(key) != credentials_.end();
}

std::vector<std::string> FileCredentialStore::listKeys() const {
    std::vector<std::string> keys;
    keys.reserve(credentials_.size());
    for (const auto& [key, _] : credentials_) {
        keys.push_back(key);
    }
    return keys;
}

Result<void, GatewayError> FileCredentialStore::load() {
    std::ifstream file(storagePath_);
    if (!file.is_open()) {
        // 文件不存在不是错误，可能是首次运行
        return Result<void, GatewayError>::ok();
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string content = buffer.str();
    file.close();

    // 解密内容
    if (!encryptionKey_.empty()) {
        content = decrypt(content);
    }

    // 简单的行格式解析: key|platform|accessId|accessSecret|region
    credentials_.clear();
    std::istringstream stream(content);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.empty()) continue;

        std::vector<std::string> parts;
        std::istringstream lineStream(line);
        std::string part;
        while (std::getline(lineStream, part, '|')) {
            parts.push_back(part);
        }

        if (parts.size() >= 5) {
            CloudCredentials cred;
            auto platformOpt = cloud_platform_type_from_string(parts[1]);
            if (!platformOpt) continue;
            
            cred.platform = *platformOpt;
            cred.accessId = parts[2];
            cred.accessSecret = parts[3];
            cred.region = parts[4];
            credentials_[parts[0]] = cred;
        }
    }

    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> FileCredentialStore::save() {
    std::ostringstream content;
    for (const auto& [key, cred] : credentials_) {
        content << key << "|"
                << cloud_platform_type_to_string(cred.platform) << "|"
                << cred.accessId << "|"
                << cred.accessSecret << "|"
                << cred.region << "\n";
    }

    std::string data = content.str();
    
    // 加密内容
    if (!encryptionKey_.empty()) {
        data = encrypt(data);
    }

    std::ofstream file(storagePath_);
    if (!file.is_open()) {
        return Result<void, GatewayError>::err(
            GatewayError::ioError("Failed to open credential file: " + storagePath_));
    }

    file << data;
    file.close();

    if (file.fail()) {
        return Result<void, GatewayError>::err(
            GatewayError::ioError("Failed to write credential file: " + storagePath_));
    }

    return Result<void, GatewayError>::ok();
}

std::string FileCredentialStore::encrypt(const std::string& data) const {
    // 简单的 XOR 加密（生产环境应使用 AES 等强加密）
    std::string result = data;
    for (size_t i = 0; i < result.size(); ++i) {
        result[i] ^= encryptionKey_[i % encryptionKey_.size()];
    }
    return result;
}

std::string FileCredentialStore::decrypt(const std::string& data) const {
    // XOR 加密是对称的，解密与加密相同
    return encrypt(data);
}

} // namespace gateway

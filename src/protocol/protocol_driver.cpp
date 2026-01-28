#include "gateway/protocol/protocol_driver.hpp"

namespace gateway {

ProtocolDriverFactory& ProtocolDriverFactory::instance() {
    static ProtocolDriverFactory factory;
    return factory;
}

void ProtocolDriverFactory::registerDriver(ProtocolType type, ProtocolDriverCreator creator) {
    creators_[type] = std::move(creator);
}

std::unique_ptr<IProtocolDriver> ProtocolDriverFactory::createDriver(ProtocolType type) {
    auto it = creators_.find(type);
    if (it != creators_.end()) {
        return it->second();
    }
    return nullptr;
}

bool ProtocolDriverFactory::hasDriver(ProtocolType type) const {
    return creators_.find(type) != creators_.end();
}

std::vector<ProtocolType> ProtocolDriverFactory::registeredTypes() const {
    std::vector<ProtocolType> types;
    types.reserve(creators_.size());
    for (const auto& [type, _] : creators_) {
        types.push_back(type);
    }
    return types;
}

} // namespace gateway

#include "gateway/device/light_controller.hpp"
#include <algorithm>

namespace gateway {

LightController::LightController(const std::string& deviceId)
    : deviceId_(deviceId)
{
    // 初始化通道名称
    for (size_t i = 0; i < MAX_CHANNELS; ++i) {
        channelNames_[i] = "Light " + std::to_string(i + 1);
    }
}

LightController::~LightController() {
    stop();
}

Result<void, GatewayError> LightController::initialize(const nlohmann::json& config) {
    try {
        // 解析连接配置
        if (config.contains("host")) {
            host_ = config["host"].get<std::string>();
        }
        if (config.contains("port")) {
            port_ = config["port"].get<uint16_t>();
        }
        if (config.contains("unit_id")) {
            unitId_ = config["unit_id"].get<uint8_t>();
        }
        
        // 寄存器地址配置
        if (config.contains("coil_base_address")) {
            coilBaseAddress_ = config["coil_base_address"].get<uint16_t>();
        }
        if (config.contains("brightness_base_address")) {
            brightnessBaseAddress_ = config["brightness_base_address"].get<uint16_t>();
        }
        if (config.contains("color_temp_base_address")) {
            colorTempBaseAddress_ = config["color_temp_base_address"].get<uint16_t>();
        }
        
        // 参数范围
        if (config.contains("brightness_range")) {
            auto& range = config["brightness_range"];
            minBrightness_ = range.value("min", 0);
            maxBrightness_ = range.value("max", 100);
        }
        if (config.contains("color_temp_range")) {
            auto& range = config["color_temp_range"];
            minColorTemp_ = range.value("min", 2700);
            maxColorTemp_ = range.value("max", 6500);
        }
        
        // 通道名称
        if (config.contains("channel_names") && config["channel_names"].is_array()) {
            auto& names = config["channel_names"];
            for (size_t i = 0; i < std::min(names.size(), MAX_CHANNELS); ++i) {
                channelNames_[i] = names[i].get<std::string>();
            }
        }
        
        return Result<void, GatewayError>::ok();
    } catch (const std::exception& e) {
        return Result<void, GatewayError>::err(
            GatewayError::configError(std::string("Failed to parse config: ") + e.what()));
    }
}

Result<void, GatewayError> LightController::start() {
    if (running_) {
        return Result<void, GatewayError>::ok();
    }
    
    // 连接设备
    auto connectResult = connect();
    if (!connectResult.is_ok()) {
        updateCommunicationError(connectResult.error().message());
    }
    
    // 读取初始状态
    auto readResult = readAllStates();
    if (readResult.is_ok()) {
        updateCommunicationSuccess();
    } else {
        updateCommunicationError(readResult.error().message());
    }
    
    running_ = true;
    return Result<void, GatewayError>::ok();
}

void LightController::stop() {
    running_ = false;
    disconnect();
}

DeviceDriverStatus LightController::status() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return status_;
}

Result<void, GatewayError> LightController::poll() {
    if (!running_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("LightController", "Device not running"));
    }
    
    auto result = readAllStates();
    if (result.is_ok()) {
        updateCommunicationSuccess();
    } else {
        updateCommunicationError(result.error().message());
    }
    
    return result;
}

nlohmann::json LightController::getState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    
    nlohmann::json state;
    state["device_id"] = deviceId_;
    state["device_type"] = "light_controller";
    state["host"] = host_;
    state["port"] = port_;
    state["is_online"] = status_.isOnline;
    
    nlohmann::json channels = nlohmann::json::array();
    for (size_t i = 0; i < MAX_CHANNELS; ++i) {
        nlohmann::json ch;
        ch["index"] = i;
        ch["name"] = channelNames_[i];
        ch["is_on"] = channelStates_[i].isOn;
        ch["brightness"] = channelStates_[i].brightness;
        ch["color_temp"] = channelStates_[i].colorTemp;
        ch["on_count"] = channelStates_[i].onCount;
        ch["total_on_time_seconds"] = channelStates_[i].totalOnTimeSeconds;
        channels.push_back(ch);
    }
    state["channels"] = channels;
    
    return state;
}

Result<void, GatewayError> LightController::turnOn(uint8_t channel) {
    if (!isValidChannel(channel)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    return writeSwitch(channel, true);
}

Result<void, GatewayError> LightController::turnOff(uint8_t channel) {
    if (!isValidChannel(channel)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    return writeSwitch(channel, false);
}

Result<void, GatewayError> LightController::toggle(uint8_t channel) {
    if (!isValidChannel(channel)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    bool currentState;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        currentState = channelStates_[channel].isOn;
    }
    
    return writeSwitch(channel, !currentState);
}

Result<void, GatewayError> LightController::setBrightness(uint8_t channel, uint8_t brightness) {
    if (!isValidChannel(channel)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    brightness = std::clamp(brightness, minBrightness_, maxBrightness_);
    return writeBrightness(channel, brightness);
}

Result<void, GatewayError> LightController::setColorTemperature(uint8_t channel, uint16_t colorTemp) {
    if (!isValidChannel(channel)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    colorTemp = std::clamp(colorTemp, minColorTemp_, maxColorTemp_);
    return writeColorTemp(channel, colorTemp);
}

Result<void, GatewayError> LightController::allOn() {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("LightController", "Not connected"));
    }
    
    std::vector<bool> values(MAX_CHANNELS, true);
    auto result = modbusDriver_->writeMultipleCoils(coilBaseAddress_, values);
    if (!result.is_ok()) {
        updateCommunicationError(result.error().message());
        return result;
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        auto now = std::chrono::system_clock::now();
        for (size_t i = 0; i < MAX_CHANNELS; ++i) {
            if (!channelStates_[i].isOn) {
                channelStates_[i].isOn = true;
                channelStates_[i].lastChange = now;
                channelStates_[i].onCount++;
            }
        }
    }
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> LightController::allOff() {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("LightController", "Not connected"));
    }
    
    std::vector<bool> values(MAX_CHANNELS, false);
    auto result = modbusDriver_->writeMultipleCoils(coilBaseAddress_, values);
    if (!result.is_ok()) {
        updateCommunicationError(result.error().message());
        return result;
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        auto now = std::chrono::system_clock::now();
        for (size_t i = 0; i < MAX_CHANNELS; ++i) {
            if (channelStates_[i].isOn) {
                channelStates_[i].isOn = false;
                channelStates_[i].lastChange = now;
            }
        }
    }
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> LightController::setAllBrightness(uint8_t brightness) {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("LightController", "Not connected"));
    }
    
    brightness = std::clamp(brightness, minBrightness_, maxBrightness_);
    
    std::vector<uint16_t> values(MAX_CHANNELS, brightness);
    auto result = modbusDriver_->writeMultipleRegisters(brightnessBaseAddress_, values);
    if (!result.is_ok()) {
        updateCommunicationError(result.error().message());
        return result;
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        for (size_t i = 0; i < MAX_CHANNELS; ++i) {
            channelStates_[i].brightness = brightness;
        }
    }
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> LightController::applyScene(const LightScene& scene) {
    // 先设置开关状态
    for (size_t i = 0; i < MAX_CHANNELS; ++i) {
        auto result = writeSwitch(static_cast<uint8_t>(i), scene.states[i]);
        if (!result.is_ok()) {
            return result;
        }
    }
    
    // 再设置亮度
    for (size_t i = 0; i < MAX_CHANNELS; ++i) {
        if (scene.states[i]) {
            auto result = writeBrightness(static_cast<uint8_t>(i), scene.brightness[i]);
            if (!result.is_ok()) {
                return result;
            }
        }
    }
    
    return Result<void, GatewayError>::ok();
}

LightState LightController::getChannelState(uint8_t channel) const {
    if (!isValidChannel(channel)) {
        return LightState{};
    }
    
    std::lock_guard<std::mutex> lock(stateMutex_);
    return channelStates_[channel];
}

std::array<LightState, LightController::MAX_CHANNELS> LightController::getAllStates() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return channelStates_;
}

bool LightController::isChannelOn(uint8_t channel) const {
    if (!isValidChannel(channel)) {
        return false;
    }
    
    std::lock_guard<std::mutex> lock(stateMutex_);
    return channelStates_[channel].isOn;
}

uint8_t LightController::getBrightness(uint8_t channel) const {
    if (!isValidChannel(channel)) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(stateMutex_);
    return channelStates_[channel].brightness;
}

size_t LightController::activeLightCount() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    
    size_t count = 0;
    for (const auto& state : channelStates_) {
        if (state.isOn) {
            count++;
        }
    }
    return count;
}

void LightController::setChannelName(uint8_t channel, const std::string& name) {
    if (isValidChannel(channel)) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        channelNames_[channel] = name;
    }
}

std::string LightController::getChannelName(uint8_t channel) const {
    if (!isValidChannel(channel)) {
        return "";
    }
    
    std::lock_guard<std::mutex> lock(stateMutex_);
    return channelNames_[channel];
}

void LightController::setBrightnessRange(uint8_t min, uint8_t max) {
    minBrightness_ = min;
    maxBrightness_ = max;
}

void LightController::setColorTempRange(uint16_t min, uint16_t max) {
    minColorTemp_ = min;
    maxColorTemp_ = max;
}

Result<void, GatewayError> LightController::connect() {
    if (connected_ && modbusDriver_ && modbusDriver_->isConnected()) {
        return Result<void, GatewayError>::ok();
    }
    
    modbusDriver_ = std::make_shared<ModbusTcpDriver>();
    
    ModbusTcpConfig tcpConfig;
    tcpConfig.host = host_;
    tcpConfig.port = port_;
    tcpConfig.unitId = unitId_;
    
    ConnectionConfig connConfig;
    connConfig.protocol = tcpConfig;
    connConfig.timeoutMs = 3000;
    
    auto result = modbusDriver_->connect(connConfig);
    if (result.is_ok()) {
        connected_ = true;
    }
    
    return result;
}

void LightController::disconnect() {
    if (modbusDriver_) {
        modbusDriver_->disconnect();
        connected_ = false;
    }
}

Result<void, GatewayError> LightController::readAllStates() {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("LightController", "Not connected"));
    }
    
    // 读取开关状态 (线圈)
    auto coilResult = modbusDriver_->readRegisters(
        ModbusTcpDriver::FunctionCode::ReadCoils,
        coilBaseAddress_,
        MAX_CHANNELS);
    
    if (!coilResult.is_ok()) {
        return Result<void, GatewayError>::err(coilResult.error());
    }
    
    // 读取亮度 (保持寄存器)
    auto brightnessResult = modbusDriver_->readRegisters(
        ModbusTcpDriver::FunctionCode::ReadHoldingRegisters,
        brightnessBaseAddress_,
        MAX_CHANNELS);
    
    // 读取色温 (保持寄存器)
    auto colorTempResult = modbusDriver_->readRegisters(
        ModbusTcpDriver::FunctionCode::ReadHoldingRegisters,
        colorTempBaseAddress_,
        MAX_CHANNELS);
    
    // 更新状态
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        auto now = std::chrono::system_clock::now();
        
        auto& coils = coilResult.value();
        for (size_t i = 0; i < std::min(coils.size(), MAX_CHANNELS); ++i) {
            bool newState = coils[i] != 0;
            if (channelStates_[i].isOn != newState) {
                channelStates_[i].lastChange = now;
                if (newState) {
                    channelStates_[i].onCount++;
                }
            }
            channelStates_[i].isOn = newState;
        }
        
        if (brightnessResult.is_ok()) {
            auto& brightness = brightnessResult.value();
            for (size_t i = 0; i < std::min(brightness.size(), MAX_CHANNELS); ++i) {
                channelStates_[i].brightness = static_cast<uint8_t>(
                    std::min(brightness[i], static_cast<uint16_t>(100)));
            }
        }
        
        if (colorTempResult.is_ok()) {
            auto& colorTemp = colorTempResult.value();
            for (size_t i = 0; i < std::min(colorTemp.size(), MAX_CHANNELS); ++i) {
                channelStates_[i].colorTemp = colorTemp[i];
            }
        }
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> LightController::writeSwitch(uint8_t channel, bool state) {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("LightController", "Not connected"));
    }
    
    auto result = modbusDriver_->writeCoil(coilBaseAddress_ + channel, state);
    if (!result.is_ok()) {
        updateCommunicationError(result.error().message());
        return result;
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (channelStates_[channel].isOn != state) {
            channelStates_[channel].isOn = state;
            channelStates_[channel].lastChange = std::chrono::system_clock::now();
            if (state) {
                channelStates_[channel].onCount++;
            }
        }
    }
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> LightController::writeBrightness(uint8_t channel, uint8_t brightness) {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("LightController", "Not connected"));
    }
    
    auto result = modbusDriver_->writeRegister(brightnessBaseAddress_ + channel, brightness);
    if (!result.is_ok()) {
        updateCommunicationError(result.error().message());
        return result;
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        channelStates_[channel].brightness = brightness;
    }
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> LightController::writeColorTemp(uint8_t channel, uint16_t colorTemp) {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("LightController", "Not connected"));
    }
    
    auto result = modbusDriver_->writeRegister(colorTempBaseAddress_ + channel, colorTemp);
    if (!result.is_ok()) {
        updateCommunicationError(result.error().message());
        return result;
    }
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        channelStates_[channel].colorTemp = colorTemp;
    }
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

void LightController::updateCommunicationSuccess() {
    std::lock_guard<std::mutex> lock(stateMutex_);
    status_.isOnline = true;
    status_.lastCommunication = std::chrono::system_clock::now();
    status_.lastError.clear();
}

void LightController::updateCommunicationError(const std::string& error) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    status_.errorCount++;
    status_.lastError = error;
    
    if (status_.errorCount >= 3) {
        status_.isOnline = false;
    }
}

} // namespace gateway

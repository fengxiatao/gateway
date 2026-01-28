#include "gateway/device/relay_controller.hpp"
#include <thread>

namespace gateway {

RelayController::RelayController(
    const std::string& deviceId, 
    std::shared_ptr<ModbusRtuDriver> modbusDriver)
    : Rs485DeviceDriver(deviceId, modbusDriver)
{
    // 初始化通道名称
    for (size_t i = 0; i < MAX_CHANNELS; ++i) {
        channelNames_[i] = "Channel " + std::to_string(i + 1);
    }
}

RelayController::~RelayController() {
    stop();
}

Result<void, GatewayError> RelayController::initialize(const nlohmann::json& config) {
    try {
        // 解析配置
        if (config.contains("slave_id")) {
            slaveId_ = config["slave_id"].get<uint8_t>();
        }
        
        if (config.contains("coil_base_address")) {
            coilBaseAddress_ = config["coil_base_address"].get<uint16_t>();
        }
        
        if (config.contains("status_register_address")) {
            statusRegisterAddress_ = config["status_register_address"].get<uint16_t>();
        }
        
        if (config.contains("use_coil_mode")) {
            useCoilMode_ = config["use_coil_mode"].get<bool>();
        }
        
        if (config.contains("default_pulse_duration_ms")) {
            defaultPulseDurationMs_ = config["default_pulse_duration_ms"].get<uint32_t>();
        }
        
        // 解析通道名称
        if (config.contains("channel_names") && config["channel_names"].is_array()) {
            auto names = config["channel_names"];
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

Result<void, GatewayError> RelayController::start() {
    if (running_) {
        return Result<void, GatewayError>::ok();
    }
    
    // 读取初始状态
    auto result = readAllStates();
    if (!result.is_ok()) {
        // 允许启动失败但记录错误
        updateCommunicationError(result.error().message());
    } else {
        updateCommunicationSuccess();
    }
    
    running_ = true;
    return Result<void, GatewayError>::ok();
}

void RelayController::stop() {
    running_ = false;
}

Result<void, GatewayError> RelayController::poll() {
    if (!running_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("RelayController", "Device not running"));
    }
    
    auto result = readAllStates();
    if (result.is_ok()) {
        updateCommunicationSuccess();
    } else {
        updateCommunicationError(result.error().message());
    }
    
    return result;
}

nlohmann::json RelayController::getState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    
    nlohmann::json state;
    state["device_id"] = deviceId_;
    state["device_type"] = "relay_controller";
    state["slave_id"] = slaveId_;
    state["is_online"] = status_.isOnline;
    
    nlohmann::json channels = nlohmann::json::array();
    for (size_t i = 0; i < MAX_CHANNELS; ++i) {
        nlohmann::json ch;
        ch["index"] = i;
        ch["name"] = channelNames_[i];
        ch["is_on"] = channelStates_[i].isOn;
        ch["on_count"] = channelStates_[i].onCount;
        
        if (channelStates_[i].lastChange.time_since_epoch().count() > 0) {
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                channelStates_[i].lastChange.time_since_epoch()).count();
            ch["last_change_ms"] = ms;
        }
        
        channels.push_back(ch);
    }
    state["channels"] = channels;
    
    return state;
}

Result<void, GatewayError> RelayController::turnOn(uint8_t channel) {
    if (!isValidChannel(channel)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    return writeChannel(channel, true);
}

Result<void, GatewayError> RelayController::turnOff(uint8_t channel) {
    if (!isValidChannel(channel)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    return writeChannel(channel, false);
}

Result<void, GatewayError> RelayController::toggle(uint8_t channel) {
    if (!isValidChannel(channel)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    bool currentState;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        currentState = channelStates_[channel].isOn;
    }
    
    return writeChannel(channel, !currentState);
}

Result<void, GatewayError> RelayController::setAll(uint8_t states) {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("RelayController", "Modbus driver not available"));
    }
    
    if (useCoilMode_) {
        // 使用线圈批量写入
        std::vector<bool> coilValues;
        for (int i = 0; i < 8; ++i) {
            coilValues.push_back((states >> i) & 0x01);
        }
        
        auto result = modbusDriver_->writeMultipleCoils(coilBaseAddress_, coilValues);
        if (!result.is_ok()) {
            updateCommunicationError(result.error().message());
            return result;
        }
    } else {
        // 使用寄存器写入
        auto result = modbusDriver_->writeRegister(statusRegisterAddress_, states);
        if (!result.is_ok()) {
            updateCommunicationError(result.error().message());
            return result;
        }
    }
    
    // 更新本地状态
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        auto now = std::chrono::system_clock::now();
        for (size_t i = 0; i < MAX_CHANNELS; ++i) {
            bool newState = (states >> i) & 0x01;
            if (channelStates_[i].isOn != newState) {
                channelStates_[i].isOn = newState;
                channelStates_[i].lastChange = now;
                if (newState) {
                    channelStates_[i].onCount++;
                }
            }
        }
    }
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> RelayController::allOff() {
    return setAll(0x00);
}

Result<void, GatewayError> RelayController::pulse(uint8_t channel, uint32_t durationMs) {
    if (!isValidChannel(channel)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid channel: " + std::to_string(channel)));
    }
    
    // 打开继电器
    auto onResult = turnOn(channel);
    if (!onResult.is_ok()) {
        return onResult;
    }
    
    // 等待指定时间
    std::this_thread::sleep_for(std::chrono::milliseconds(durationMs));
    
    // 关闭继电器
    return turnOff(channel);
}

Result<void, GatewayError> RelayController::openDoor(uint8_t doorIndex, uint32_t durationMs) {
    // 开门就是脉冲控制
    return pulse(doorIndex, durationMs);
}

RelayState RelayController::getChannelState(uint8_t channel) const {
    if (!isValidChannel(channel)) {
        return RelayState{};
    }
    
    std::lock_guard<std::mutex> lock(stateMutex_);
    return channelStates_[channel];
}

std::array<RelayState, RelayController::MAX_CHANNELS> RelayController::getAllStates() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return channelStates_;
}

bool RelayController::isChannelOn(uint8_t channel) const {
    if (!isValidChannel(channel)) {
        return false;
    }
    
    std::lock_guard<std::mutex> lock(stateMutex_);
    return channelStates_[channel].isOn;
}

size_t RelayController::activeChannelCount() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    
    size_t count = 0;
    for (const auto& state : channelStates_) {
        if (state.isOn) {
            count++;
        }
    }
    return count;
}

void RelayController::setChannelName(uint8_t channel, const std::string& name) {
    if (isValidChannel(channel)) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        channelNames_[channel] = name;
    }
}

std::string RelayController::getChannelName(uint8_t channel) const {
    if (!isValidChannel(channel)) {
        return "";
    }
    
    std::lock_guard<std::mutex> lock(stateMutex_);
    return channelNames_[channel];
}

Result<void, GatewayError> RelayController::readAllStates() {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("RelayController", "Modbus driver not available"));
    }
    
    if (useCoilMode_) {
        // 读取线圈状态
        auto result = modbusDriver_->readRegisters(
            ModbusRtuDriver::FunctionCode::ReadCoils, 
            coilBaseAddress_, 
            MAX_CHANNELS);
        
        if (!result.is_ok()) {
            return Result<void, GatewayError>::err(result.error());
        }
        
        auto& values = result.value();
        
        std::lock_guard<std::mutex> lock(stateMutex_);
        auto now = std::chrono::system_clock::now();
        
        for (size_t i = 0; i < std::min(values.size(), MAX_CHANNELS); ++i) {
            bool newState = values[i] != 0;
            if (channelStates_[i].isOn != newState) {
                channelStates_[i].lastChange = now;
                if (newState) {
                    channelStates_[i].onCount++;
                }
            }
            channelStates_[i].isOn = newState;
        }
    } else {
        // 读取状态寄存器
        auto result = modbusDriver_->readRegisters(
            ModbusRtuDriver::FunctionCode::ReadHoldingRegisters,
            statusRegisterAddress_,
            1);
        
        if (!result.is_ok()) {
            return Result<void, GatewayError>::err(result.error());
        }
        
        uint16_t states = result.value()[0];
        
        std::lock_guard<std::mutex> lock(stateMutex_);
        auto now = std::chrono::system_clock::now();
        
        for (size_t i = 0; i < MAX_CHANNELS; ++i) {
            bool newState = (states >> i) & 0x01;
            if (channelStates_[i].isOn != newState) {
                channelStates_[i].lastChange = now;
                if (newState) {
                    channelStates_[i].onCount++;
                }
            }
            channelStates_[i].isOn = newState;
        }
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> RelayController::writeChannel(uint8_t channel, bool state) {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("RelayController", "Modbus driver not available"));
    }
    
    Result<void, GatewayError> writeResult = Result<void, GatewayError>::ok();
    
    if (useCoilMode_) {
        // 写入单个线圈
        writeResult = modbusDriver_->writeCoil(coilBaseAddress_ + channel, state);
    } else {
        // 先读取当前状态，再修改相应位
        auto readResult = modbusDriver_->readRegisters(
            ModbusRtuDriver::FunctionCode::ReadHoldingRegisters,
            statusRegisterAddress_,
            1);
        
        if (!readResult.is_ok()) {
            return Result<void, GatewayError>::err(readResult.error());
        }
        
        uint16_t currentStates = readResult.value()[0];
        if (state) {
            currentStates |= (1 << channel);
        } else {
            currentStates &= ~(1 << channel);
        }
        
        writeResult = modbusDriver_->writeRegister(statusRegisterAddress_, currentStates);
    }
    
    if (!writeResult.is_ok()) {
        updateCommunicationError(writeResult.error().message());
        return writeResult;
    }
    
    // 更新本地状态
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

} // namespace gateway

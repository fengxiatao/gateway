#include "gateway/device/ac_controller.hpp"
#include <algorithm>

namespace gateway {

AcController::AcController(
    const std::string& deviceId, 
    std::shared_ptr<ModbusRtuDriver> modbusDriver)
    : Rs485DeviceDriver(deviceId, modbusDriver)
{
}

AcController::~AcController() {
    stop();
}

Result<void, GatewayError> AcController::initialize(const nlohmann::json& config) {
    try {
        // 解析配置
        if (config.contains("slave_id")) {
            slaveId_ = config["slave_id"].get<uint8_t>();
        }
        
        // 温度范围
        if (config.contains("min_temp")) {
            minTemp_ = config["min_temp"].get<double>();
        }
        if (config.contains("max_temp")) {
            maxTemp_ = config["max_temp"].get<double>();
        }
        if (config.contains("temp_scale")) {
            tempScale_ = config["temp_scale"].get<double>();
        }
        
        // 寄存器地址配置
        if (config.contains("registers")) {
            auto& regs = config["registers"];
            if (regs.contains("power"))         regPower_ = regs["power"].get<uint16_t>();
            if (regs.contains("mode"))          regMode_ = regs["mode"].get<uint16_t>();
            if (regs.contains("target_temp"))   regTargetTemp_ = regs["target_temp"].get<uint16_t>();
            if (regs.contains("fan_speed"))     regFanSpeed_ = regs["fan_speed"].get<uint16_t>();
            if (regs.contains("swing"))         regSwing_ = regs["swing"].get<uint16_t>();
            if (regs.contains("sleep"))         regSleep_ = regs["sleep"].get<uint16_t>();
            if (regs.contains("eco"))           regEco_ = regs["eco"].get<uint16_t>();
            if (regs.contains("current_temp"))  regCurrentTemp_ = regs["current_temp"].get<uint16_t>();
            if (regs.contains("humidity"))      regHumidity_ = regs["humidity"].get<uint16_t>();
            if (regs.contains("error"))         regError_ = regs["error"].get<uint16_t>();
        }
        
        return Result<void, GatewayError>::ok();
    } catch (const std::exception& e) {
        return Result<void, GatewayError>::err(
            GatewayError::configError(std::string("Failed to parse config: ") + e.what()));
    }
}

Result<void, GatewayError> AcController::start() {
    if (running_) {
        return Result<void, GatewayError>::ok();
    }
    
    // 读取初始状态
    auto result = readState();
    if (!result.is_ok()) {
        updateCommunicationError(result.error().message());
    } else {
        updateCommunicationSuccess();
    }
    
    running_ = true;
    return Result<void, GatewayError>::ok();
}

void AcController::stop() {
    running_ = false;
}

Result<void, GatewayError> AcController::poll() {
    if (!running_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("AcController", "Device not running"));
    }
    
    auto result = readState();
    if (result.is_ok()) {
        updateCommunicationSuccess();
    } else {
        updateCommunicationError(result.error().message());
    }
    
    return result;
}

nlohmann::json AcController::getState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    
    nlohmann::json state;
    state["device_id"] = deviceId_;
    state["device_type"] = "air_conditioner";
    state["slave_id"] = slaveId_;
    state["is_online"] = status_.isOnline;
    
    state["power_on"] = state_.powerOn;
    state["mode"] = acModeToString(state_.mode);
    state["target_temp"] = state_.targetTemp;
    state["current_temp"] = state_.currentTemp;
    state["fan_speed"] = fanSpeedToString(state_.fanSpeed);
    state["swing"] = state_.swing;
    state["sleep"] = state_.sleep;
    state["eco"] = state_.eco;
    state["humidity"] = state_.humidity;
    state["error_code"] = state_.errorCode;
    
    if (state_.lastUpdate.time_since_epoch().count() > 0) {
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            state_.lastUpdate.time_since_epoch()).count();
        state["last_update_ms"] = ms;
    }
    
    return state;
}

Result<void, GatewayError> AcController::powerOn() {
    return setPower(true);
}

Result<void, GatewayError> AcController::powerOff() {
    return setPower(false);
}

Result<void, GatewayError> AcController::setPower(bool on) {
    auto result = writeRegister(regPower_, on ? 1 : 0);
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.powerOn = on;
        if (!on) {
            state_.mode = AcMode::Off;
        }
    }
    return result;
}

Result<void, GatewayError> AcController::setMode(AcMode mode) {
    auto result = writeRegister(regMode_, static_cast<uint16_t>(mode));
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.mode = mode;
        if (mode != AcMode::Off && !state_.powerOn) {
            state_.powerOn = true;
        }
    }
    return result;
}

Result<void, GatewayError> AcController::setTargetTemperature(double tempCelsius) {
    // 限制温度范围
    tempCelsius = std::clamp(tempCelsius, minTemp_, maxTemp_);
    
    // 转换为寄存器值
    uint16_t regValue = static_cast<uint16_t>(tempCelsius * tempScale_);
    
    auto result = writeRegister(regTargetTemp_, regValue);
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.targetTemp = tempCelsius;
    }
    return result;
}

Result<void, GatewayError> AcController::setFanSpeed(FanSpeed speed) {
    auto result = writeRegister(regFanSpeed_, static_cast<uint16_t>(speed));
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.fanSpeed = speed;
    }
    return result;
}

Result<void, GatewayError> AcController::setSwing(bool enable) {
    auto result = writeRegister(regSwing_, enable ? 1 : 0);
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.swing = enable;
    }
    return result;
}

Result<void, GatewayError> AcController::setSleepMode(bool enable) {
    auto result = writeRegister(regSleep_, enable ? 1 : 0);
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.sleep = enable;
    }
    return result;
}

Result<void, GatewayError> AcController::setEcoMode(bool enable) {
    auto result = writeRegister(regEco_, enable ? 1 : 0);
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.eco = enable;
    }
    return result;
}

Result<void, GatewayError> AcController::quickSet(bool power, AcMode mode, double temp, FanSpeed fanSpeed) {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("AcController", "Modbus driver not available"));
    }
    
    // 准备多个寄存器值
    std::vector<uint16_t> values;
    values.push_back(power ? 1 : 0);
    values.push_back(static_cast<uint16_t>(mode));
    values.push_back(static_cast<uint16_t>(std::clamp(temp, minTemp_, maxTemp_) * tempScale_));
    values.push_back(static_cast<uint16_t>(fanSpeed));
    
    // 批量写入 (假设寄存器是连续的)
    auto result = modbusDriver_->writeMultipleRegisters(regPower_, values);
    if (!result.is_ok()) {
        updateCommunicationError(result.error().message());
        return result;
    }
    
    // 更新本地状态
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.powerOn = power;
        state_.mode = mode;
        state_.targetTemp = std::clamp(temp, minTemp_, maxTemp_);
        state_.fanSpeed = fanSpeed;
        state_.lastUpdate = std::chrono::system_clock::now();
    }
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

AcState AcController::getAcState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_;
}

double AcController::getCurrentTemperature() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.currentTemp;
}

double AcController::getTargetTemperature() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.targetTemp;
}

bool AcController::isPowerOn() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.powerOn;
}

AcMode AcController::getMode() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.mode;
}

bool AcController::hasError() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.errorCode != 0;
}

uint8_t AcController::getErrorCode() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.errorCode;
}

void AcController::setTemperatureRange(double minTemp, double maxTemp) {
    minTemp_ = minTemp;
    maxTemp_ = maxTemp;
}

Result<void, GatewayError> AcController::readState() {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("AcController", "Modbus driver not available"));
    }
    
    // 读取保持寄存器 (控制状态)
    auto holdingResult = modbusDriver_->readRegisters(
        ModbusRtuDriver::FunctionCode::ReadHoldingRegisters,
        regPower_,
        7);  // power, mode, temp, fan, swing, sleep, eco
    
    if (!holdingResult.is_ok()) {
        return Result<void, GatewayError>::err(holdingResult.error());
    }
    
    auto& holding = holdingResult.value();
    
    // 读取输入寄存器 (传感器数据)
    auto inputResult = modbusDriver_->readRegisters(
        ModbusRtuDriver::FunctionCode::ReadInputRegisters,
        regCurrentTemp_,
        3);  // current_temp, humidity, error
    
    if (!inputResult.is_ok()) {
        return Result<void, GatewayError>::err(inputResult.error());
    }
    
    auto& input = inputResult.value();
    
    // 更新状态
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        
        if (holding.size() >= 7) {
            state_.powerOn = holding[0] != 0;
            state_.mode = static_cast<AcMode>(std::min(holding[1], static_cast<uint16_t>(5)));
            state_.targetTemp = holding[2] / tempScale_;
            state_.fanSpeed = static_cast<FanSpeed>(std::min(holding[3], static_cast<uint16_t>(3)));
            state_.swing = holding[4] != 0;
            state_.sleep = holding[5] != 0;
            state_.eco = holding[6] != 0;
        }
        
        if (input.size() >= 3) {
            state_.currentTemp = input[0] / tempScale_;
            state_.humidity = static_cast<uint8_t>(std::min(input[1], static_cast<uint16_t>(100)));
            state_.errorCode = static_cast<uint8_t>(input[2]);
        }
        
        state_.lastUpdate = std::chrono::system_clock::now();
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> AcController::writeRegister(uint16_t address, uint16_t value) {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("AcController", "Modbus driver not available"));
    }
    
    auto result = modbusDriver_->writeRegister(address, value);
    if (result.is_ok()) {
        updateCommunicationSuccess();
    } else {
        updateCommunicationError(result.error().message());
    }
    
    return result;
}

} // namespace gateway

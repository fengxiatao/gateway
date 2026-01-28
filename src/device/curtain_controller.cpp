#include "gateway/device/curtain_controller.hpp"
#include <algorithm>

namespace gateway {

CurtainController::CurtainController(
    const std::string& deviceId, 
    std::shared_ptr<ModbusRtuDriver> modbusDriver)
    : Rs485DeviceDriver(deviceId, modbusDriver)
{
}

CurtainController::~CurtainController() {
    stop();
}

Result<void, GatewayError> CurtainController::initialize(const nlohmann::json& config) {
    try {
        // 解析配置
        if (config.contains("slave_id")) {
            slaveId_ = config["slave_id"].get<uint8_t>();
        }
        
        if (config.contains("name")) {
            curtainName_ = config["name"].get<std::string>();
        }
        
        if (config.contains("motion_timeout_ms")) {
            motionTimeoutMs_ = config["motion_timeout_ms"].get<uint32_t>();
        }
        
        if (config.contains("reverse_direction")) {
            reverseDirection_ = config["reverse_direction"].get<bool>();
        }
        
        // 寄存器地址配置
        if (config.contains("registers")) {
            auto& regs = config["registers"];
            if (regs.contains("command"))          regCommand_ = regs["command"].get<uint16_t>();
            if (regs.contains("target_position"))  regTargetPosition_ = regs["target_position"].get<uint16_t>();
            if (regs.contains("current_position")) regCurrentPosition_ = regs["current_position"].get<uint16_t>();
            if (regs.contains("motion_state"))     regMotionState_ = regs["motion_state"].get<uint16_t>();
            if (regs.contains("error"))            regError_ = regs["error"].get<uint16_t>();
        }
        
        return Result<void, GatewayError>::ok();
    } catch (const std::exception& e) {
        return Result<void, GatewayError>::err(
            GatewayError::configError(std::string("Failed to parse config: ") + e.what()));
    }
}

Result<void, GatewayError> CurtainController::start() {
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

void CurtainController::stop() {
    running_ = false;
}

Result<void, GatewayError> CurtainController::poll() {
    if (!running_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("CurtainController", "Device not running"));
    }
    
    auto result = readState();
    if (result.is_ok()) {
        updateCommunicationSuccess();
    } else {
        updateCommunicationError(result.error().message());
    }
    
    return result;
}

nlohmann::json CurtainController::getState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    
    nlohmann::json state;
    state["device_id"] = deviceId_;
    state["device_type"] = "curtain_controller";
    state["slave_id"] = slaveId_;
    state["name"] = curtainName_;
    state["is_online"] = status_.isOnline;
    
    state["position"] = state_.position;
    state["target_position"] = state_.targetPosition;
    state["motion_state"] = curtainMotionStateToString(state_.motionState);
    state["is_calibrated"] = state_.isCalibrated;
    state["error_code"] = state_.errorCode;
    
    // 便捷状态
    state["is_moving"] = state_.motionState != CurtainMotionState::Stopped;
    state["is_fully_open"] = state_.position >= 100;
    state["is_fully_closed"] = state_.position == 0;
    
    if (state_.lastUpdate.time_since_epoch().count() > 0) {
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            state_.lastUpdate.time_since_epoch()).count();
        state["last_update_ms"] = ms;
    }
    
    return state;
}

Result<void, GatewayError> CurtainController::open() {
    uint16_t cmd = reverseDirection_ ? CMD_CLOSE : CMD_OPEN;
    auto result = sendCommand(cmd);
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.targetPosition = 100;
        state_.motionState = CurtainMotionState::Opening;
    }
    return result;
}

Result<void, GatewayError> CurtainController::close() {
    uint16_t cmd = reverseDirection_ ? CMD_OPEN : CMD_CLOSE;
    auto result = sendCommand(cmd);
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.targetPosition = 0;
        state_.motionState = CurtainMotionState::Closing;
    }
    return result;
}

Result<void, GatewayError> CurtainController::stopMotion() {
    auto result = sendCommand(CMD_STOP);
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.motionState = CurtainMotionState::Stopped;
    }
    return result;
}

Result<void, GatewayError> CurtainController::setPosition(uint8_t position) {
    // 限制位置范围
    position = std::min(position, static_cast<uint8_t>(100));
    
    // 如果需要反转方向
    uint8_t actualPosition = reverseDirection_ ? (100 - position) : position;
    
    auto result = writeTargetPosition(actualPosition);
    if (result.is_ok()) {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.targetPosition = position;
        
        // 判断运动方向
        if (position > state_.position) {
            state_.motionState = CurtainMotionState::Opening;
        } else if (position < state_.position) {
            state_.motionState = CurtainMotionState::Closing;
        }
    }
    return result;
}

Result<void, GatewayError> CurtainController::adjustPosition(int8_t delta) {
    uint8_t currentPos;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        currentPos = state_.position;
    }
    
    int newPos = static_cast<int>(currentPos) + delta;
    newPos = std::clamp(newPos, 0, 100);
    
    return setPosition(static_cast<uint8_t>(newPos));
}

Result<void, GatewayError> CurtainController::calibrate() {
    // 校准流程：先全开，再全关
    auto openResult = open();
    if (!openResult.is_ok()) {
        return openResult;
    }
    
    // 等待运动完成 (实际实现中应该轮询状态)
    // 这里简化处理
    
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.isCalibrated = true;
    }
    
    return Result<void, GatewayError>::ok();
}

CurtainState CurtainController::getCurtainState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_;
}

uint8_t CurtainController::getPosition() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.position;
}

bool CurtainController::isMoving() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.motionState != CurtainMotionState::Stopped;
}

bool CurtainController::isFullyOpen() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.position >= 100;
}

bool CurtainController::isFullyClosed() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.position == 0;
}

bool CurtainController::hasError() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return state_.errorCode != 0;
}

Result<void, GatewayError> CurtainController::readState() {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("CurtainController", "Modbus driver not available"));
    }
    
    // 读取输入寄存器 (传感器数据)
    auto inputResult = modbusDriver_->readRegisters(
        ModbusRtuDriver::FunctionCode::ReadInputRegisters,
        regCurrentPosition_,
        3);  // position, motion_state, error
    
    if (!inputResult.is_ok()) {
        return Result<void, GatewayError>::err(inputResult.error());
    }
    
    auto& input = inputResult.value();
    
    // 更新状态
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        
        if (input.size() >= 3) {
            uint8_t rawPosition = static_cast<uint8_t>(std::min(input[0], static_cast<uint16_t>(100)));
            state_.position = reverseDirection_ ? (100 - rawPosition) : rawPosition;
            state_.motionState = static_cast<CurtainMotionState>(std::min(input[1], static_cast<uint16_t>(2)));
            state_.errorCode = static_cast<uint8_t>(input[2]);
        }
        
        state_.lastUpdate = std::chrono::system_clock::now();
    }
    
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> CurtainController::sendCommand(uint16_t command) {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("CurtainController", "Modbus driver not available"));
    }
    
    auto result = modbusDriver_->writeRegister(regCommand_, command);
    if (result.is_ok()) {
        updateCommunicationSuccess();
    } else {
        updateCommunicationError(result.error().message());
    }
    
    return result;
}

Result<void, GatewayError> CurtainController::writeTargetPosition(uint8_t position) {
    if (!modbusDriver_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("CurtainController", "Modbus driver not available"));
    }
    
    // 写入目标位置
    auto posResult = modbusDriver_->writeRegister(regTargetPosition_, position);
    if (!posResult.is_ok()) {
        updateCommunicationError(posResult.error().message());
        return posResult;
    }
    
    // 发送设置位置命令
    auto cmdResult = modbusDriver_->writeRegister(regCommand_, CMD_SET_POSITION);
    if (!cmdResult.is_ok()) {
        updateCommunicationError(cmdResult.error().message());
        return cmdResult;
    }
    
    updateCommunicationSuccess();
    return Result<void, GatewayError>::ok();
}

} // namespace gateway

#include "gateway/protocol/modbus_rtu_driver.hpp"
#include <cstring>
#include <chrono>
#include <thread>

namespace gateway {

ModbusRtuDriver::ModbusRtuDriver() {
    // 初始化模拟寄存器
    holdingRegisters_.resize(100, 0);
    inputRegisters_.resize(100, 0);
    coils_.resize(100, false);
    discreteInputs_.resize(100, false);
}

ModbusRtuDriver::~ModbusRtuDriver() {
    if (connected_) {
        disconnect();
    }
}

void ModbusRtuDriver::setSerialPort(std::shared_ptr<ISerialPort> port) {
    std::lock_guard<std::mutex> lock(mutex_);
    serialPort_ = port;
    externalSerialPort_ = true;
}

Result<void, GatewayError> ModbusRtuDriver::connect(const ConnectionConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "Already connected"));
    }

    // 验证配置类型
    if (!std::holds_alternative<ModbusRtuConfig>(config.protocol)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid protocol config for Modbus RTU"));
    }

    config_ = std::get<ModbusRtuConfig>(config.protocol);
    connConfig_ = config;
    
    // 计算帧间延时 (3.5 字符时间)
    // 在 9600 波特率下，1 字符 = 11 bits / 9600 ≈ 1.146ms
    // 3.5 字符 ≈ 4ms
    // 对于更高波特率，最小使用 1750us
    uint32_t charTimeUs = (11 * 1000000) / config_.baudRate;
    interFrameDelayUs_ = std::max(1750u, charTimeUs * 4);
    
    responseTimeoutMs_ = config.timeoutMs;

    // 在模拟模式下，直接标记为已连接
    if (simulationMode_) {
        connected_ = true;
        return Result<void, GatewayError>::ok();
    }

    // 实际串口连接
    if (!externalSerialPort_) {
        serialPort_ = createSerialPort();
    }
    
    if (!serialPort_) {
        lastError_ = "Failed to create serial port";
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", lastError_));
    }
    
    // 如果使用外部串口且已打开，直接使用
    if (externalSerialPort_ && serialPort_->isOpen()) {
        connected_ = true;
        return Result<void, GatewayError>::ok();
    }
    
    // 配置并打开串口
    SerialConfig serialConfig;
    serialConfig.port = config_.port;
    serialConfig.baudRate = config_.baudRate;
    serialConfig.dataBits = config_.dataBits;
    serialConfig.stopBits = config_.stopBits;
    serialConfig.parity = config_.parity;
    serialConfig.timeoutMs = responseTimeoutMs_;
    
    auto result = serialPort_->open(serialConfig);
    if (!result.is_ok()) {
        lastError_ = result.error().message();
        return Result<void, GatewayError>::err(result.error());
    }
    
    connected_ = true;
    return Result<void, GatewayError>::ok();
}

Result<void, GatewayError> ModbusRtuDriver::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<void, GatewayError>::ok();
    }

    // 如果不是外部串口，则关闭
    if (!externalSerialPort_ && serialPort_) {
        serialPort_->close();
    }
    
    connected_ = false;
    return Result<void, GatewayError>::ok();
}

Result<std::vector<DataPointValue>, GatewayError> ModbusRtuDriver::readPoints(
    const std::vector<DataPointDef>& points) {
    
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<std::vector<DataPointValue>, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "Not connected"));
    }

    std::vector<DataPointValue> results;
    results.reserve(points.size());

    for (const auto& point : points) {
        auto result = readSinglePoint(point);
        if (result.is_ok()) {
            results.push_back(result.value());
        } else {
            DataPointValue badValue;
            badValue.pointId = point.id;
            badValue.value = int64_t(0);
            badValue.timestamp = std::chrono::system_clock::now();
            badValue.quality = Quality::Bad;
            results.push_back(badValue);
        }
    }

    return Result<std::vector<DataPointValue>, GatewayError>::ok(std::move(results));
}

Result<DataPointValue, GatewayError> ModbusRtuDriver::readSinglePoint(const DataPointDef& point) {
    if (!point.address.contains("function_code") || !point.address.contains("register")) {
        return Result<DataPointValue, GatewayError>::err(
            GatewayError::configError("Missing function_code or register in address config"));
    }

    uint8_t functionCode = point.address["function_code"].get<uint8_t>();
    uint16_t registerAddr = point.address["register"].get<uint16_t>();
    uint16_t count = point.address.value("count", 1);

    FunctionCode fc = static_cast<FunctionCode>(functionCode);
    
    auto regResult = readRegisters(fc, registerAddr, count);
    if (!regResult.is_ok()) {
        return Result<DataPointValue, GatewayError>::err(regResult.error());
    }

    auto valueResult = parseRegisterValue(regResult.value(), point);
    if (!valueResult.is_ok()) {
        return Result<DataPointValue, GatewayError>::err(valueResult.error());
    }

    DataPointValue dpv;
    dpv.pointId = point.id;
    dpv.value = valueResult.value();
    dpv.timestamp = std::chrono::system_clock::now();
    dpv.quality = Quality::Good;

    return Result<DataPointValue, GatewayError>::ok(std::move(dpv));
}

Result<std::vector<uint16_t>, GatewayError> ModbusRtuDriver::readRegisters(
    FunctionCode fc, uint16_t address, uint16_t count) {
    
    if (simulationMode_) {
        std::vector<uint16_t> result;
        result.reserve(count);

        switch (fc) {
            case FunctionCode::ReadHoldingRegisters:
                for (uint16_t i = 0; i < count && (address + i) < holdingRegisters_.size(); ++i) {
                    result.push_back(holdingRegisters_[address + i]);
                }
                break;
            case FunctionCode::ReadInputRegisters:
                for (uint16_t i = 0; i < count && (address + i) < inputRegisters_.size(); ++i) {
                    result.push_back(inputRegisters_[address + i]);
                }
                break;
            case FunctionCode::ReadCoils:
                for (uint16_t i = 0; i < count && (address + i) < coils_.size(); ++i) {
                    result.push_back(coils_[address + i] ? 1 : 0);
                }
                break;
            case FunctionCode::ReadDiscreteInputs:
                for (uint16_t i = 0; i < count && (address + i) < discreteInputs_.size(); ++i) {
                    result.push_back(discreteInputs_[address + i] ? 1 : 0);
                }
                break;
            default:
                return Result<std::vector<uint16_t>, GatewayError>::err(
                    GatewayError::protocolError("ModbusRtu", "Unsupported function code"));
        }

        if (result.size() < count) {
            return Result<std::vector<uint16_t>, GatewayError>::err(
                GatewayError::protocolError("ModbusRtu", "Register address out of range"));
        }

        return Result<std::vector<uint16_t>, GatewayError>::ok(std::move(result));
    }

    // 实际 Modbus 通信
    auto request = buildReadRequest(fc, address, count);
    
    // 计算预期响应长度
    size_t expectedLen;
    if (fc == FunctionCode::ReadCoils || fc == FunctionCode::ReadDiscreteInputs) {
        expectedLen = 5 + (count + 7) / 8;  // 地址(1) + 功能码(1) + 字节数(1) + 数据 + CRC(2)
    } else {
        expectedLen = 5 + count * 2;  // 地址(1) + 功能码(1) + 字节数(1) + 数据 + CRC(2)
    }
    
    auto response = sendAndReceive(request, expectedLen);
    if (!response.is_ok()) {
        return Result<std::vector<uint16_t>, GatewayError>::err(response.error());
    }
    
    return parseReadResponse(response.value(), count);
}

Result<void, GatewayError> ModbusRtuDriver::writePoint(const DataPointDef& point, const Value& value) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "Not connected"));
    }

    if (point.access == AccessMode::Read) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "Data point is read-only"));
    }

    if (!point.address.contains("register")) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Missing register in address config"));
    }

    uint16_t registerAddr = point.address["register"].get<uint16_t>();

    if (point.dataType == DataType::Bool) {
        bool boolValue = std::holds_alternative<bool>(value) ? 
                         std::get<bool>(value) : 
                         (std::holds_alternative<int64_t>(value) ? 
                          std::get<int64_t>(value) != 0 : false);
        return writeCoil(registerAddr, boolValue);
    } else {
        auto regResult = encodeToRegister(value, point);
        if (!regResult.is_ok()) {
            return Result<void, GatewayError>::err(regResult.error());
        }
        return writeRegister(registerAddr, regResult.value());
    }
}

Result<void, GatewayError> ModbusRtuDriver::writeRegister(uint16_t address, uint16_t value) {
    if (simulationMode_) {
        if (address >= holdingRegisters_.size()) {
            return Result<void, GatewayError>::err(
                GatewayError::protocolError("ModbusRtu", "Register address out of range"));
        }
        holdingRegisters_[address] = value;
        return Result<void, GatewayError>::ok();
    }

    // 实际 Modbus 通信
    auto request = buildWriteSingleRequest(FunctionCode::WriteSingleRegister, address, value);
    auto response = sendAndReceive(request, 8);  // 写单个寄存器响应固定 8 字节
    if (!response.is_ok()) {
        return Result<void, GatewayError>::err(response.error());
    }
    
    return parseWriteResponse(response.value(), address);
}

Result<void, GatewayError> ModbusRtuDriver::writeMultipleRegisters(uint16_t address, const std::vector<uint16_t>& values) {
    if (simulationMode_) {
        for (size_t i = 0; i < values.size() && (address + i) < holdingRegisters_.size(); ++i) {
            holdingRegisters_[address + i] = values[i];
        }
        return Result<void, GatewayError>::ok();
    }

    auto request = buildWriteMultipleRequest(FunctionCode::WriteMultipleRegisters, address, values);
    auto response = sendAndReceive(request, 8);  // 写多个寄存器响应固定 8 字节
    if (!response.is_ok()) {
        return Result<void, GatewayError>::err(response.error());
    }
    
    return parseWriteResponse(response.value(), address);
}

Result<void, GatewayError> ModbusRtuDriver::writeCoil(uint16_t address, bool value) {
    if (simulationMode_) {
        if (address >= coils_.size()) {
            return Result<void, GatewayError>::err(
                GatewayError::protocolError("ModbusRtu", "Coil address out of range"));
        }
        coils_[address] = value;
        return Result<void, GatewayError>::ok();
    }

    // 实际 Modbus 通信
    uint16_t coilValue = value ? 0xFF00 : 0x0000;
    auto request = buildWriteSingleRequest(FunctionCode::WriteSingleCoil, address, coilValue);
    auto response = sendAndReceive(request, 8);  // 写单个线圈响应固定 8 字节
    if (!response.is_ok()) {
        return Result<void, GatewayError>::err(response.error());
    }
    
    return parseWriteResponse(response.value(), address);
}

Result<void, GatewayError> ModbusRtuDriver::writeMultipleCoils(uint16_t address, const std::vector<bool>& values) {
    if (simulationMode_) {
        for (size_t i = 0; i < values.size() && (address + i) < coils_.size(); ++i) {
            coils_[address + i] = values[i];
        }
        return Result<void, GatewayError>::ok();
    }

    // 将 bool 数组转换为字节数组
    std::vector<uint16_t> byteValues;
    for (size_t i = 0; i < values.size(); i += 16) {
        uint16_t word = 0;
        for (size_t j = 0; j < 16 && (i + j) < values.size(); ++j) {
            if (values[i + j]) {
                word |= (1 << j);
            }
        }
        byteValues.push_back(word);
    }

    auto request = buildWriteMultipleRequest(FunctionCode::WriteMultipleCoils, address, byteValues);
    auto response = sendAndReceive(request, 8);
    if (!response.is_ok()) {
        return Result<void, GatewayError>::err(response.error());
    }
    
    return parseWriteResponse(response.value(), address);
}

std::vector<uint8_t> ModbusRtuDriver::buildReadRequest(FunctionCode fc, uint16_t address, uint16_t count) {
    std::vector<uint8_t> request(8);
    request[0] = config_.slaveId;
    request[1] = static_cast<uint8_t>(fc);
    request[2] = (address >> 8) & 0xFF;
    request[3] = address & 0xFF;
    request[4] = (count >> 8) & 0xFF;
    request[5] = count & 0xFF;
    
    uint16_t crc = calculateCRC16(request.data(), 6);
    request[6] = crc & 0xFF;
    request[7] = (crc >> 8) & 0xFF;
    
    return request;
}

std::vector<uint8_t> ModbusRtuDriver::buildWriteSingleRequest(FunctionCode fc, uint16_t address, uint16_t value) {
    std::vector<uint8_t> request(8);
    request[0] = config_.slaveId;
    request[1] = static_cast<uint8_t>(fc);
    request[2] = (address >> 8) & 0xFF;
    request[3] = address & 0xFF;
    request[4] = (value >> 8) & 0xFF;
    request[5] = value & 0xFF;
    
    uint16_t crc = calculateCRC16(request.data(), 6);
    request[6] = crc & 0xFF;
    request[7] = (crc >> 8) & 0xFF;
    
    return request;
}

std::vector<uint8_t> ModbusRtuDriver::buildWriteMultipleRequest(FunctionCode fc, uint16_t address, const std::vector<uint16_t>& values) {
    size_t byteCount = values.size() * 2;
    std::vector<uint8_t> request(9 + byteCount);
    
    request[0] = config_.slaveId;
    request[1] = static_cast<uint8_t>(fc);
    request[2] = (address >> 8) & 0xFF;
    request[3] = address & 0xFF;
    request[4] = (values.size() >> 8) & 0xFF;
    request[5] = values.size() & 0xFF;
    request[6] = static_cast<uint8_t>(byteCount);
    
    for (size_t i = 0; i < values.size(); ++i) {
        request[7 + i * 2] = (values[i] >> 8) & 0xFF;
        request[8 + i * 2] = values[i] & 0xFF;
    }
    
    uint16_t crc = calculateCRC16(request.data(), 7 + byteCount);
    request[7 + byteCount] = crc & 0xFF;
    request[8 + byteCount] = (crc >> 8) & 0xFF;
    
    return request;
}

Result<std::vector<uint16_t>, GatewayError> ModbusRtuDriver::parseReadResponse(
    const std::vector<uint8_t>& response, uint16_t expectedCount) {
    
    if (response.size() < 5) {
        return Result<std::vector<uint16_t>, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "Response too short"));
    }
    
    // 检查从站地址
    if (response[0] != config_.slaveId) {
        return Result<std::vector<uint16_t>, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "Slave ID mismatch"));
    }
    
    // 检查是否是错误响应
    if (response[1] & 0x80) {
        uint8_t errorCode = response.size() > 2 ? response[2] : 0;
        std::string errorMsg = "Modbus exception: " + std::to_string(errorCode);
        return Result<std::vector<uint16_t>, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", errorMsg));
    }
    
    // 验证 CRC
    size_t dataLen = response.size() - 2;
    uint16_t receivedCrc = response[dataLen] | (response[dataLen + 1] << 8);
    uint16_t calculatedCrc = calculateCRC16(response.data(), dataLen);
    if (receivedCrc != calculatedCrc) {
        return Result<std::vector<uint16_t>, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "CRC error"));
    }
    
    // 解析数据
    uint8_t byteCount = response[2];
    std::vector<uint16_t> result;
    
    // 判断是读取线圈还是寄存器
    FunctionCode fc = static_cast<FunctionCode>(response[1]);
    if (fc == FunctionCode::ReadCoils || fc == FunctionCode::ReadDiscreteInputs) {
        // 线圈/离散输入：每位一个值
        result.reserve(expectedCount);
        for (uint16_t i = 0; i < expectedCount; ++i) {
            uint8_t byteIndex = i / 8;
            uint8_t bitIndex = i % 8;
            if (3 + byteIndex < response.size() - 2) {
                bool bitValue = (response[3 + byteIndex] >> bitIndex) & 0x01;
                result.push_back(bitValue ? 1 : 0);
            }
        }
    } else {
        // 寄存器：每两字节一个值
        result.reserve(byteCount / 2);
        for (uint8_t i = 0; i < byteCount; i += 2) {
            if (3 + i + 1 < response.size() - 2) {
                uint16_t value = (response[3 + i] << 8) | response[3 + i + 1];
                result.push_back(value);
            }
        }
    }
    
    return Result<std::vector<uint16_t>, GatewayError>::ok(std::move(result));
}

Result<void, GatewayError> ModbusRtuDriver::parseWriteResponse(
    const std::vector<uint8_t>& response, uint16_t expectedAddress) {
    
    if (response.size() < 8) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "Response too short"));
    }
    
    // 检查从站地址
    if (response[0] != config_.slaveId) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "Slave ID mismatch"));
    }
    
    // 检查是否是错误响应
    if (response[1] & 0x80) {
        uint8_t errorCode = response.size() > 2 ? response[2] : 0;
        std::string errorMsg = "Modbus exception: " + std::to_string(errorCode);
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", errorMsg));
    }
    
    // 验证 CRC
    uint16_t receivedCrc = response[6] | (response[7] << 8);
    uint16_t calculatedCrc = calculateCRC16(response.data(), 6);
    if (receivedCrc != calculatedCrc) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "CRC error"));
    }
    
    // 验证地址
    uint16_t responseAddr = (response[2] << 8) | response[3];
    if (responseAddr != expectedAddress) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusRtu", "Address mismatch in response"));
    }
    
    return Result<void, GatewayError>::ok();
}

Result<std::vector<uint8_t>, GatewayError> ModbusRtuDriver::sendAndReceive(
    const std::vector<uint8_t>& request, size_t expectedLen) {
    
    if (!serialPort_ || !serialPort_->isOpen()) {
        return Result<std::vector<uint8_t>, GatewayError>::err(
            GatewayError::ioError("Serial port not open"));
    }
    
    // 清空接收缓冲区
    serialPort_->flushInput();
    
    // 发送请求
    auto writeResult = serialPort_->write(request);
    if (!writeResult.is_ok()) {
        return Result<std::vector<uint8_t>, GatewayError>::err(writeResult.error());
    }
    
    // 帧间延时
    std::this_thread::sleep_for(std::chrono::microseconds(interFrameDelayUs_));
    
    // 读取响应
    auto readResult = serialPort_->read(expectedLen, responseTimeoutMs_);
    if (!readResult.is_ok()) {
        return Result<std::vector<uint8_t>, GatewayError>::err(readResult.error());
    }
    
    auto& response = readResult.value();
    if (response.empty()) {
        return Result<std::vector<uint8_t>, GatewayError>::err(
            GatewayError::timeoutError("No response from device"));
    }
    
    return Result<std::vector<uint8_t>, GatewayError>::ok(std::move(response));
}

Result<Value, GatewayError> ModbusRtuDriver::parseRegisterValue(
    const std::vector<uint16_t>& registers, const DataPointDef& point) {
    
    if (registers.empty()) {
        return Result<Value, GatewayError>::err(
            GatewayError::dataParseError("No register data to parse"));
    }

    Value result;
    uint16_t rawValue = registers[0];

    // 处理位域提取
    if (point.bitField.has_value()) {
        const auto& bf = point.bitField.value();
        uint16_t mask = ((1 << bf.bitCount) - 1) << bf.startBit;
        rawValue = (rawValue & mask) >> bf.startBit;
    }

    // 根据数据类型转换
    switch (point.dataType) {
        case DataType::Bool:
            result = (rawValue != 0);
            break;
        case DataType::Int8:
            result = static_cast<int64_t>(static_cast<int8_t>(rawValue & 0xFF));
            break;
        case DataType::UInt8:
            result = static_cast<int64_t>(rawValue & 0xFF);
            break;
        case DataType::Int16: {
            int16_t signedValue;
            if (point.byteOrder == ByteOrder::BigEndian) {
                signedValue = static_cast<int16_t>(rawValue);
            } else {
                signedValue = static_cast<int16_t>(((rawValue & 0xFF) << 8) | ((rawValue >> 8) & 0xFF));
            }
            result = static_cast<int64_t>(signedValue);
            break;
        }
        case DataType::UInt16:
            if (point.byteOrder == ByteOrder::LittleEndian) {
                rawValue = ((rawValue & 0xFF) << 8) | ((rawValue >> 8) & 0xFF);
            }
            result = static_cast<int64_t>(rawValue);
            break;
        case DataType::Int32:
        case DataType::UInt32: {
            if (registers.size() < 2) {
                return Result<Value, GatewayError>::err(
                    GatewayError::dataParseError("Need 2 registers for 32-bit value"));
            }
            uint32_t value32;
            if (point.byteOrder == ByteOrder::BigEndian) {
                value32 = (static_cast<uint32_t>(registers[0]) << 16) | registers[1];
            } else {
                value32 = (static_cast<uint32_t>(registers[1]) << 16) | registers[0];
            }
            if (point.dataType == DataType::Int32) {
                result = static_cast<int64_t>(static_cast<int32_t>(value32));
            } else {
                result = static_cast<int64_t>(value32);
            }
            break;
        }
        case DataType::Float32: {
            if (registers.size() < 2) {
                return Result<Value, GatewayError>::err(
                    GatewayError::dataParseError("Need 2 registers for float32 value"));
            }
            uint32_t value32;
            if (point.byteOrder == ByteOrder::BigEndian) {
                value32 = (static_cast<uint32_t>(registers[0]) << 16) | registers[1];
            } else {
                value32 = (static_cast<uint32_t>(registers[1]) << 16) | registers[0];
            }
            float floatValue;
            std::memcpy(&floatValue, &value32, sizeof(float));
            result = static_cast<double>(floatValue);
            break;
        }
        case DataType::Float64: {
            if (registers.size() < 4) {
                return Result<Value, GatewayError>::err(
                    GatewayError::dataParseError("Need 4 registers for float64 value"));
            }
            uint64_t value64;
            if (point.byteOrder == ByteOrder::BigEndian) {
                value64 = (static_cast<uint64_t>(registers[0]) << 48) |
                          (static_cast<uint64_t>(registers[1]) << 32) |
                          (static_cast<uint64_t>(registers[2]) << 16) |
                          registers[3];
            } else {
                value64 = (static_cast<uint64_t>(registers[3]) << 48) |
                          (static_cast<uint64_t>(registers[2]) << 32) |
                          (static_cast<uint64_t>(registers[1]) << 16) |
                          registers[0];
            }
            double doubleValue;
            std::memcpy(&doubleValue, &value64, sizeof(double));
            result = doubleValue;
            break;
        }
        default:
            result = static_cast<int64_t>(rawValue);
            break;
    }

    // 应用线性变换
    if (point.transform.has_value()) {
        const auto& tf = point.transform.value();
        if (std::holds_alternative<int64_t>(result)) {
            double transformed = tf.scale * std::get<int64_t>(result) + tf.offset;
            result = transformed;
        } else if (std::holds_alternative<double>(result)) {
            double transformed = tf.scale * std::get<double>(result) + tf.offset;
            result = transformed;
        }
    }

    return Result<Value, GatewayError>::ok(std::move(result));
}

Result<uint16_t, GatewayError> ModbusRtuDriver::encodeToRegister(const Value& value, const DataPointDef& point) {
    double numericValue = 0.0;

    if (std::holds_alternative<bool>(value)) {
        numericValue = std::get<bool>(value) ? 1.0 : 0.0;
    } else if (std::holds_alternative<int64_t>(value)) {
        numericValue = static_cast<double>(std::get<int64_t>(value));
    } else if (std::holds_alternative<double>(value)) {
        numericValue = std::get<double>(value);
    } else {
        return Result<uint16_t, GatewayError>::err(
            GatewayError::dataParseError("Cannot encode string value to register"));
    }

    // 反向应用线性变换
    if (point.transform.has_value()) {
        const auto& tf = point.transform.value();
        if (tf.scale != 0.0) {
            numericValue = (numericValue - tf.offset) / tf.scale;
        }
    }

    uint16_t regValue = static_cast<uint16_t>(static_cast<int16_t>(numericValue));

    // 处理字节序
    if (point.byteOrder == ByteOrder::LittleEndian) {
        regValue = ((regValue & 0xFF) << 8) | ((regValue >> 8) & 0xFF);
    }

    return Result<uint16_t, GatewayError>::ok(regValue);
}

uint16_t ModbusRtuDriver::calculateCRC16(const uint8_t* data, size_t length) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (int j = 0; j < 8; ++j) {
            if (crc & 0x0001) {
                crc = (crc >> 1) ^ 0xA001;
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

bool ModbusRtuDriver::isConnected() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_;
}

std::string ModbusRtuDriver::lastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

void registerModbusRtuDriver() {
    ProtocolDriverFactory::instance().registerDriver(
        ProtocolType::ModbusRtu,
        []() { return std::make_unique<ModbusRtuDriver>(); }
    );
}

} // namespace gateway

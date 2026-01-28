#include "gateway/protocol/modbus_tcp_driver.hpp"
#include <cstring>
#include <chrono>

namespace gateway {

ModbusTcpDriver::ModbusTcpDriver() {
    holdingRegisters_.resize(100, 0);
    inputRegisters_.resize(100, 0);
    coils_.resize(100, false);
    discreteInputs_.resize(100, false);
}

ModbusTcpDriver::~ModbusTcpDriver() {
    if (connected_) {
        disconnect();
    }
}

Result<void, GatewayError> ModbusTcpDriver::connect(const ConnectionConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusTcp", "Already connected"));
    }

    if (!std::holds_alternative<ModbusTcpConfig>(config.protocol)) {
        return Result<void, GatewayError>::err(
            GatewayError::configError("Invalid protocol config for Modbus TCP"));
    }

    config_ = std::get<ModbusTcpConfig>(config.protocol);
    connConfig_ = config;

    if (simulationMode_) {
        connected_ = true;
        transactionId_ = 0;
        return Result<void, GatewayError>::ok();
    }

    lastError_ = "Real TCP connection not implemented";
    return Result<void, GatewayError>::err(
        GatewayError::protocolError("ModbusTcp", lastError_));
}

Result<void, GatewayError> ModbusTcpDriver::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<void, GatewayError>::ok();
    }

    connected_ = false;
    return Result<void, GatewayError>::ok();
}

Result<std::vector<DataPointValue>, GatewayError> ModbusTcpDriver::readPoints(
    const std::vector<DataPointDef>& points) {
    
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<std::vector<DataPointValue>, GatewayError>::err(
            GatewayError::protocolError("ModbusTcp", "Not connected"));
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

Result<DataPointValue, GatewayError> ModbusTcpDriver::readSinglePoint(const DataPointDef& point) {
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

Result<std::vector<uint16_t>, GatewayError> ModbusTcpDriver::readRegisters(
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
                    GatewayError::protocolError("ModbusTcp", "Unsupported function code"));
        }

        if (result.size() < count) {
            return Result<std::vector<uint16_t>, GatewayError>::err(
                GatewayError::protocolError("ModbusTcp", "Register address out of range"));
        }

        return Result<std::vector<uint16_t>, GatewayError>::ok(std::move(result));
    }

    return Result<std::vector<uint16_t>, GatewayError>::err(
        GatewayError::protocolError("ModbusTcp", "Real Modbus TCP communication not implemented"));
}

Result<void, GatewayError> ModbusTcpDriver::writePoint(const DataPointDef& point, const Value& value) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!connected_) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusTcp", "Not connected"));
    }

    if (point.access == AccessMode::Read) {
        return Result<void, GatewayError>::err(
            GatewayError::protocolError("ModbusTcp", "Data point is read-only"));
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

Result<void, GatewayError> ModbusTcpDriver::writeRegister(uint16_t address, uint16_t value) {
    if (simulationMode_) {
        if (address >= holdingRegisters_.size()) {
            return Result<void, GatewayError>::err(
                GatewayError::protocolError("ModbusTcp", "Register address out of range"));
        }
        holdingRegisters_[address] = value;
        return Result<void, GatewayError>::ok();
    }

    return Result<void, GatewayError>::err(
        GatewayError::protocolError("ModbusTcp", "Real Modbus TCP communication not implemented"));
}

Result<void, GatewayError> ModbusTcpDriver::writeCoil(uint16_t address, bool value) {
    if (simulationMode_) {
        if (address >= coils_.size()) {
            return Result<void, GatewayError>::err(
                GatewayError::protocolError("ModbusTcp", "Coil address out of range"));
        }
        coils_[address] = value;
        return Result<void, GatewayError>::ok();
    }

    return Result<void, GatewayError>::err(
        GatewayError::protocolError("ModbusTcp", "Real Modbus TCP communication not implemented"));
}


Result<Value, GatewayError> ModbusTcpDriver::parseRegisterValue(
    const std::vector<uint16_t>& registers, const DataPointDef& point) {
    
    if (registers.empty()) {
        return Result<Value, GatewayError>::err(
            GatewayError::dataParseError("No register data to parse"));
    }

    Value result;
    uint16_t rawValue = registers[0];

    if (point.bitField.has_value()) {
        const auto& bf = point.bitField.value();
        uint16_t mask = ((1 << bf.bitCount) - 1) << bf.startBit;
        rawValue = (rawValue & mask) >> bf.startBit;
    }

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

Result<uint16_t, GatewayError> ModbusTcpDriver::encodeToRegister(const Value& value, const DataPointDef& point) {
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

    if (point.transform.has_value()) {
        const auto& tf = point.transform.value();
        if (tf.scale != 0.0) {
            numericValue = (numericValue - tf.offset) / tf.scale;
        }
    }

    uint16_t regValue = static_cast<uint16_t>(static_cast<int16_t>(numericValue));

    if (point.byteOrder == ByteOrder::LittleEndian) {
        regValue = ((regValue & 0xFF) << 8) | ((regValue >> 8) & 0xFF);
    }

    return Result<uint16_t, GatewayError>::ok(regValue);
}

std::vector<uint8_t> ModbusTcpDriver::buildMbapHeader(uint16_t length) {
    std::vector<uint8_t> header(7);
    header[0] = (transactionId_ >> 8) & 0xFF;
    header[1] = transactionId_ & 0xFF;
    transactionId_++;
    header[2] = 0;
    header[3] = 0;
    header[4] = (length >> 8) & 0xFF;
    header[5] = length & 0xFF;
    header[6] = config_.unitId;
    return header;
}

Result<std::vector<uint8_t>, GatewayError> ModbusTcpDriver::sendAndReceive(const std::vector<uint8_t>& /*request*/) {
    if (simulationMode_) {
        return Result<std::vector<uint8_t>, GatewayError>::ok({});
    }

    return Result<std::vector<uint8_t>, GatewayError>::err(
        GatewayError::protocolError("ModbusTcp", "Real TCP communication not implemented"));
}

bool ModbusTcpDriver::isConnected() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_;
}

std::string ModbusTcpDriver::lastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

void registerModbusTcpDriver() {
    ProtocolDriverFactory::instance().registerDriver(
        ProtocolType::ModbusTcp,
        []() { return std::make_unique<ModbusTcpDriver>(); }
    );
}

} // namespace gateway

#pragma once

#include "gateway/protocol/protocol_driver.hpp"
#include "gateway/serial/serial_port.hpp"
#include <mutex>
#include <memory>

namespace gateway {

/**
 * @brief Modbus RTU 驱动
 * 通过 RS485 接口实现 Modbus RTU 协议通信
 */
class ModbusRtuDriver : public IProtocolDriver {
public:
    ModbusRtuDriver();
    ~ModbusRtuDriver() override;

    // IProtocolDriver 接口实现
    ProtocolType protocolType() const override { return ProtocolType::ModbusRtu; }
    Result<void, GatewayError> connect(const ConnectionConfig& config) override;
    Result<void, GatewayError> disconnect() override;
    Result<std::vector<DataPointValue>, GatewayError> readPoints(const std::vector<DataPointDef>& points) override;
    Result<void, GatewayError> writePoint(const DataPointDef& point, const Value& value) override;
    bool isConnected() const override;
    std::string lastError() const override;

    /// 获取当前配置
    const ModbusRtuConfig& config() const { return config_; }
    
    /// 设置外部串口实例（用于端口管理器共享）
    void setSerialPort(std::shared_ptr<ISerialPort> port);
    
    /// 启用/禁用模拟模式
    void setSimulationMode(bool enabled) { simulationMode_ = enabled; }
    bool isSimulationMode() const { return simulationMode_; }

    // Modbus 功能码 (公开以便设备驱动使用)
    enum class FunctionCode : uint8_t {
        ReadCoils = 0x01,
        ReadDiscreteInputs = 0x02,
        ReadHoldingRegisters = 0x03,
        ReadInputRegisters = 0x04,
        WriteSingleCoil = 0x05,
        WriteSingleRegister = 0x06,
        WriteMultipleCoils = 0x0F,
        WriteMultipleRegisters = 0x10
    };

    // 公开的寄存器操作方法（供设备驱动层使用）
    Result<std::vector<uint16_t>, GatewayError> readRegisters(FunctionCode fc, uint16_t address, uint16_t count);
    Result<void, GatewayError> writeRegister(uint16_t address, uint16_t value);
    Result<void, GatewayError> writeMultipleRegisters(uint16_t address, const std::vector<uint16_t>& values);
    Result<void, GatewayError> writeCoil(uint16_t address, bool value);
    Result<void, GatewayError> writeMultipleCoils(uint16_t address, const std::vector<bool>& values);

private:
    // 读取单个数据点
    Result<DataPointValue, GatewayError> readSinglePoint(const DataPointDef& point);

    // 解析寄存器值为数据点值
    Result<Value, GatewayError> parseRegisterValue(const std::vector<uint16_t>& registers, 
                                     const DataPointDef& point);

    // 将值编码为寄存器值
    Result<uint16_t, GatewayError> encodeToRegister(const Value& value, const DataPointDef& point);

    // CRC16 计算
    static uint16_t calculateCRC16(const uint8_t* data, size_t length);

    // 串口通信
    Result<std::vector<uint8_t>, GatewayError> sendAndReceive(const std::vector<uint8_t>& request, size_t expectedLen);
    
    // 构建 Modbus 请求帧
    std::vector<uint8_t> buildReadRequest(FunctionCode fc, uint16_t address, uint16_t count);
    std::vector<uint8_t> buildWriteSingleRequest(FunctionCode fc, uint16_t address, uint16_t value);
    std::vector<uint8_t> buildWriteMultipleRequest(FunctionCode fc, uint16_t address, const std::vector<uint16_t>& values);
    
    // 解析 Modbus 响应
    Result<std::vector<uint16_t>, GatewayError> parseReadResponse(const std::vector<uint8_t>& response, uint16_t expectedCount);
    Result<void, GatewayError> parseWriteResponse(const std::vector<uint8_t>& response, uint16_t expectedAddress);

    ModbusRtuConfig config_;
    ConnectionConfig connConfig_;
    bool connected_ = false;
    std::string lastError_;
    mutable std::mutex mutex_;
    
    // 串口实例
    std::shared_ptr<ISerialPort> serialPort_;
    bool externalSerialPort_ = false;  // 是否使用外部传入的串口

    // 模拟寄存器存储（用于测试）
    std::vector<uint16_t> holdingRegisters_;
    std::vector<uint16_t> inputRegisters_;
    std::vector<bool> coils_;
    std::vector<bool> discreteInputs_;
    bool simulationMode_ = true;  // 模拟模式标志
    
    // 通信参数
    uint32_t interFrameDelayUs_ = 3500;  // 帧间延时 (3.5字符时间)
    uint32_t responseTimeoutMs_ = 1000;   // 响应超时
};

/// 注册 Modbus RTU 驱动到工厂
void registerModbusRtuDriver();

} // namespace gateway

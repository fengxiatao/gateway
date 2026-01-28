# 设计文档 - 零代码物联网网关平台

## 概述

本设计文档描述零代码物联网网关平台的技术架构和实现方案。该平台运行在 RK3568 (2GB RAM) 硬件上，采用 **C++17** 语言开发，以确保高性能、低内存占用和良好的嵌入式平台兼容性。

核心设计理念：
- **设备模型驱动**：通过 JSON 设备模板描述设备协议和数据点，运行时动态解析执行
- **插件化协议引擎**：各协议驱动作为动态库（.so），按需加载
- **异步事件驱动**：基于 libuv 或 Boost.Asio 异步 I/O，高效处理并发
- **零拷贝数据处理**：最小化内存分配和数据复制

## 架构

### 系统架构图

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                              云平台 (MQTT/HTTP)                              │
└─────────────────────────────────────────────────────────────────────────────┘
                                       │
                                       ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                              北向接口层                                      │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐ │
│  │ MQTT Client │  │ HTTP Client │  │ 数据缓存队列 │  │ 模板下发接收器      │ │
│  └─────────────┘  └─────────────┘  └─────────────┘  └─────────────────────┘ │
└─────────────────────────────────────────────────────────────────────────────┘
                                       │
                                       ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                              核心服务层                                      │
│  ┌─────────────────┐  ┌─────────────────┐  ┌─────────────────────────────┐  │
│  │ 设备管理器       │  │ 模板管理器       │  │ 边缘计算引擎               │  │
│  │ DeviceManager   │  │ TemplateManager │  │ EdgeComputeEngine          │  │
│  └─────────────────┘  └─────────────────┘  └─────────────────────────────┘  │
│  ┌─────────────────┐  ┌─────────────────┐  ┌─────────────────────────────┐  │
│  │ 数据点存储       │  │ 告警管理器       │  │ 联动规则引擎               │  │
│  │ DataPointStore  │  │ AlarmManager    │  │ LinkageEngine              │  │
│  └─────────────────┘  └─────────────────┘  └─────────────────────────────┘  │
└─────────────────────────────────────────────────────────────────────────────┘
                                       │
                                       ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                              协议引擎层                                      │
│  ┌───────────┐ ┌───────────┐ ┌───────────┐ ┌───────────┐ ┌───────────────┐  │
│  │ Modbus    │ │ MQTT      │ │ OPC-UA    │ │ BACnet    │ │ DL/T645       │  │
│  │ RTU/TCP   │ │ Client    │ │ Client    │ │ IP/MS-TP  │ │ 电表协议      │  │
│  └───────────┘ └───────────┘ └───────────┘ └───────────┘ └───────────────┘  │
└─────────────────────────────────────────────────────────────────────────────┘
                                       │
                                       ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                              云平台桥接层                                    │
│  ┌─────────────────────┐  ┌─────────────────────┐  ┌─────────────────────┐  │
│  │ 小米 IoT Bridge     │  │ 涂鸦 Tuya Bridge    │  │ 通用 REST Bridge    │  │
│  └─────────────────────┘  └─────────────────────┘  └─────────────────────┘  │
└─────────────────────────────────────────────────────────────────────────────┘
                                       │
                                       ▼
┌─────────────────────────────────────────────────────────────────────────────┐
│                              硬件抽象层                                      │
│  ┌───────────┐ ┌───────────┐ ┌───────────┐ ┌───────────┐ ┌───────────────┐  │
│  │ RS485     │ │ RS232     │ │ CAN/CAN-FD│ │ Ethernet  │ │ GPIO          │  │
│  └───────────┘ └───────────┘ └───────────┘ └───────────┘ └───────────────┘  │
└─────────────────────────────────────────────────────────────────────────────┘
```

### 模块依赖关系

```mermaid
graph TD
    A[main] --> B[NorthInterface]
    A --> C[CoreServices]
    A --> D[ProtocolEngine]
    A --> E[CloudBridge]
    
    B --> C
    C --> D
    C --> E
    D --> F[HardwareAbstraction]
    
    C --> G[TemplateManager]
    G --> H[TemplateParser]
    G --> I[TemplateSerializer]
```

## 组件与接口

### 1. 设备模板管理器 (TemplateManager)

负责设备模板的加载、解析、验证和热更新。

```cpp
class ITemplateManager {
public:
    virtual ~ITemplateManager() = default;
    
    /// 从 JSON 字符串加载设备模板
    virtual std::future<Result<TemplateId>> loadTemplate(const std::string& json) = 0;
    
    /// 获取已加载的设备模板
    virtual std::shared_ptr<DeviceTemplate> getTemplate(const TemplateId& id) = 0;
    
    /// 热更新设备模板
    virtual std::future<Result<void>> updateTemplate(const TemplateId& id, const std::string& json) = 0;
    
    /// 删除设备模板
    virtual std::future<Result<void>> removeTemplate(const TemplateId& id) = 0;
    
    /// 列出所有模板
    virtual std::vector<TemplateId> listTemplates() = 0;
    
    /// 持久化模板到本地存储
    virtual std::future<Result<void>> persistTemplates() = 0;
    
    /// 从本地存储恢复模板
    virtual std::future<Result<size_t>> restoreTemplates() = 0;
};
```

### 2. 模板解析器 (TemplateParser)

将 JSON 设备模板解析为内存中的设备模型。

```cpp
class ITemplateParser {
public:
    virtual ~ITemplateParser() = default;
    
    /// 解析 JSON 字符串为设备模板
    virtual Result<DeviceTemplate> parse(const std::string& json) = 0;
    
    /// 验证 JSON 是否符合 Schema
    virtual Result<void> validate(const std::string& json) = 0;
};
```

### 3. 模板序列化器 (TemplateSerializer)

将设备模型序列化回 JSON 格式（用于验证解析正确性）。

```cpp
class ITemplateSerializer {
public:
    virtual ~ITemplateSerializer() = default;
    
    /// 将设备模板序列化为 JSON 字符串
    virtual Result<std::string> serialize(const DeviceTemplate& tmpl) = 0;
    
    /// 将设备模板序列化为格式化的 JSON 字符串
    virtual Result<std::string> serializePretty(const DeviceTemplate& tmpl) = 0;
};
```

### 4. 协议引擎 (ProtocolEngine)

统一的协议驱动接口，各协议实现此接口。

```cpp
class IProtocolDriver {
public:
    virtual ~IProtocolDriver() = default;
    
    /// 协议类型标识
    virtual ProtocolType protocolType() const = 0;
    
    /// 连接设备
    virtual std::future<Result<void>> connect(const ConnectionConfig& config) = 0;
    
    /// 断开连接
    virtual std::future<Result<void>> disconnect() = 0;
    
    /// 读取数据点
    virtual std::future<Result<std::vector<DataPointValue>>> readPoints(
        const std::vector<DataPointDef>& points) = 0;
    
    /// 写入数据点
    virtual std::future<Result<void>> writePoint(
        const DataPointDef& point, const DataPointValue& value) = 0;
    
    /// 检查连接状态
    virtual bool isConnected() const = 0;
};
```

### 5. 云平台桥接器 (CloudBridge)

第三方云平台集成接口。

```cpp
class ICloudBridge {
public:
    virtual ~ICloudBridge() = default;
    
    /// 云平台类型
    virtual CloudPlatformType platformType() const = 0;
    
    /// 初始化连接
    virtual std::future<Result<void>> initialize(const CloudCredentials& credentials) = 0;
    
    /// 获取设备列表
    virtual std::future<Result<std::vector<CloudDevice>>> listDevices() = 0;
    
    /// 获取设备状态
    virtual std::future<Result<DeviceState>> getDeviceState(const std::string& deviceId) = 0;
    
    /// 控制设备
    virtual std::future<Result<void>> controlDevice(
        const std::string& deviceId, const DeviceCommand& command) = 0;
    
    /// 订阅设备状态变化
    using StateChangeCallback = std::function<void(const std::string&, const DeviceState&)>;
    virtual std::future<Result<void>> subscribeStateChanges(StateChangeCallback callback) = 0;
};
```

### 6. 数据点存储 (DataPointStore)

内存中的数据点值存储，支持历史数据缓存。

```cpp
class IDataPointStore {
public:
    virtual ~IDataPointStore() = default;
    
    /// 更新数据点值
    virtual void update(const std::string& deviceId, const std::string& pointId, 
                       const DataPointValue& value) = 0;
    
    /// 获取当前值
    virtual std::optional<DataPointValue> getCurrent(
        const std::string& deviceId, const std::string& pointId) = 0;
    
    /// 获取历史值
    virtual std::vector<DataPointValue> getHistory(
        const std::string& deviceId, const std::string& pointId, 
        std::chrono::seconds duration) = 0;
    
    /// 订阅数据变化
    using DataChangeCallback = std::function<void(const DataPointValue&)>;
    virtual void subscribe(const std::string& deviceId, const std::string& pointId,
                          DataChangeCallback callback) = 0;
};
```

## 数据模型

### 设备模板 (DeviceTemplate)

```cpp
struct DeviceTemplate {
    std::string id;                          // 模板唯一标识
    std::string version;                     // 模板版本
    std::string name;                        // 模板名称
    std::optional<std::string> description;  // 模板描述
    ProtocolConfig protocol;                 // 协议配置
    std::vector<DataPointDef> dataPoints;    // 数据点定义列表
    std::vector<AlarmRule> alarms;           // 告警规则
    std::vector<LinkageRule> linkages;       // 联动规则
    std::vector<AggregationRule> aggregations; // 数据聚合规则
    
    bool operator==(const DeviceTemplate& other) const;
};

// 协议配置 - 使用 std::variant 实现多态
using ProtocolConfig = std::variant<
    ModbusRtuConfig,
    ModbusTcpConfig,
    MqttConfig,
    OpcUaConfig,
    BacnetIpConfig,
    Dlt645Config,
    XiaomiCloudConfig,
    TuyaCloudConfig
>;

struct ModbusRtuConfig {
    std::string port;
    uint32_t baudRate;
    uint8_t dataBits;
    uint8_t stopBits;
    Parity parity;
    uint8_t slaveId;
};

struct ModbusTcpConfig {
    std::string host;
    uint16_t port;
    uint8_t unitId;
};

struct MqttConfig {
    std::string broker;
    uint16_t port;
    std::string clientId;
    std::optional<std::string> username;
    std::optional<std::string> password;
    std::vector<MqttTopic> topics;
};

struct OpcUaConfig {
    std::string endpoint;
    SecurityPolicy securityPolicy;
    std::optional<std::string> username;
    std::optional<std::string> password;
};

struct BacnetIpConfig {
    uint32_t deviceId;
    std::string network;
};

struct Dlt645Config {
    std::string port;
    uint32_t baudRate;
    std::string meterAddress;
};

struct XiaomiCloudConfig {
    std::string appId;
    std::string appSecret;
    std::string region;
};

struct TuyaCloudConfig {
    std::string accessId;
    std::string accessSecret;
    std::string region;
};
```

### 数据点定义 (DataPointDef)

```cpp
struct DataPointDef {
    std::string id;                          // 数据点唯一标识
    std::string name;                        // 数据点名称
    DataType dataType;                       // 数据类型
    AccessMode access;                       // 访问模式
    AddressConfig address;                   // 协议特定地址配置
    ByteOrder byteOrder;                     // 字节序
    std::optional<BitFieldConfig> bitField;  // 位域配置
    std::optional<TransformConfig> transform; // 数值转换配置
    uint32_t pollIntervalMs;                 // 采集周期（毫秒）
    std::optional<std::string> unit;         // 单位
    std::optional<std::string> description;  // 描述
    
    bool operator==(const DataPointDef& other) const;
};

enum class DataType {
    Bool,
    Int8,
    Int16,
    Int32,
    Int64,
    UInt8,
    UInt16,
    UInt32,
    UInt64,
    Float32,
    Float64,
    String
};

enum class ByteOrder {
    BigEndian,
    LittleEndian,
    BigEndianSwap,    // CDAB
    LittleEndianSwap  // BADC
};

struct BitFieldConfig {
    uint8_t startBit;
    uint8_t bitCount;
};

struct TransformConfig {
    double scale;   // 线性变换: y = scale * x + offset
    double offset;
};
```

### 数据点值 (DataPointValue)

```cpp
struct DataPointValue {
    std::string pointId;                     // 数据点 ID
    Value value;                             // 值
    std::chrono::system_clock::time_point timestamp; // 时间戳
    Quality quality;                         // 质量标志
    
    bool operator==(const DataPointValue& other) const;
};

// 值类型 - 使用 std::variant
using Value = std::variant<bool, int64_t, double, std::string>;

enum class Quality {
    Good,
    Bad,
    Uncertain
};
```

### 告警规则 (AlarmRule)

```cpp
struct AlarmRule {
    std::string id;
    std::string name;
    std::string pointId;
    AlarmCondition condition;
    AlarmSeverity severity;
    std::string message;
};

// 告警条件
using AlarmCondition = std::variant<
    GreaterThan,
    LessThan,
    Equal,
    NotEqual,
    InRange,
    OutOfRange
>;

struct GreaterThan { double threshold; };
struct LessThan { double threshold; };
struct Equal { Value value; };
struct NotEqual { Value value; };
struct InRange { double min; double max; };
struct OutOfRange { double min; double max; };
```



### JSON Schema 示例

设备模板的 JSON Schema 定义：

```json
{
  "$schema": "http://json-schema.org/draft-07/schema#",
  "type": "object",
  "required": ["id", "version", "name", "protocol", "data_points"],
  "properties": {
    "id": { "type": "string" },
    "version": { "type": "string", "pattern": "^\\d+\\.\\d+\\.\\d+$" },
    "name": { "type": "string" },
    "description": { "type": "string" },
    "protocol": {
      "type": "object",
      "required": ["type"],
      "properties": {
        "type": { 
          "type": "string",
          "enum": ["modbus_rtu", "modbus_tcp", "mqtt", "opc_ua", "bacnet_ip", "dlt645", "xiaomi_cloud", "tuya_cloud"]
        }
      }
    },
    "data_points": {
      "type": "array",
      "items": {
        "type": "object",
        "required": ["id", "name", "data_type", "access", "address"],
        "properties": {
          "id": { "type": "string" },
          "name": { "type": "string" },
          "data_type": { 
            "type": "string",
            "enum": ["bool", "int8", "int16", "int32", "int64", "uint8", "uint16", "uint32", "uint64", "float32", "float64", "string"]
          },
          "access": { "type": "string", "enum": ["read", "write", "read_write"] },
          "byte_order": { "type": "string", "enum": ["big_endian", "little_endian"] },
          "transform": {
            "type": "object",
            "properties": {
              "scale": { "type": "number" },
              "offset": { "type": "number" }
            }
          }
        }
      }
    }
  }
}
```

### 设备模板示例

Modbus RTU 温湿度传感器模板：

```json
{
  "id": "temp_humidity_sensor_v1",
  "version": "1.0.0",
  "name": "温湿度传感器",
  "description": "RS485 Modbus RTU 温湿度传感器",
  "protocol": {
    "type": "modbus_rtu",
    "port": "/dev/ttyS7",
    "baud_rate": 9600,
    "data_bits": 8,
    "stop_bits": 1,
    "parity": "none",
    "slave_id": 1
  },
  "data_points": [
    {
      "id": "temperature",
      "name": "温度",
      "data_type": "int16",
      "access": "read",
      "address": {
        "function_code": 3,
        "register": 0,
        "count": 1
      },
      "byte_order": "big_endian",
      "transform": {
        "scale": 0.1,
        "offset": 0
      },
      "poll_interval_ms": 5000,
      "unit": "°C"
    },
    {
      "id": "humidity",
      "name": "湿度",
      "data_type": "int16",
      "access": "read",
      "address": {
        "function_code": 3,
        "register": 1,
        "count": 1
      },
      "byte_order": "big_endian",
      "transform": {
        "scale": 0.1,
        "offset": 0
      },
      "poll_interval_ms": 5000,
      "unit": "%RH"
    }
  ],
  "alarms": [
    {
      "id": "high_temp_alarm",
      "name": "高温告警",
      "point_id": "temperature",
      "condition": { "type": "greater_than", "value": 40.0 },
      "severity": "warning",
      "message": "温度超过 40°C"
    }
  ]
}
```

涂鸦智能插座模板：

```json
{
  "id": "tuya_smart_plug_v1",
  "version": "1.0.0",
  "name": "涂鸦智能插座",
  "description": "通过涂鸦云平台控制的智能插座",
  "protocol": {
    "type": "tuya_cloud",
    "access_id": "${TUYA_ACCESS_ID}",
    "access_secret": "${TUYA_ACCESS_SECRET}",
    "region": "cn"
  },
  "data_points": [
    {
      "id": "switch",
      "name": "开关状态",
      "data_type": "bool",
      "access": "read_write",
      "address": {
        "dp_id": "1"
      },
      "poll_interval_ms": 10000
    },
    {
      "id": "power",
      "name": "当前功率",
      "data_type": "float32",
      "access": "read",
      "address": {
        "dp_id": "19"
      },
      "transform": {
        "scale": 0.1,
        "offset": 0
      },
      "poll_interval_ms": 10000,
      "unit": "W"
    }
  ]
}
```

## 错误处理

### 错误类型定义

```cpp
// 使用 std::expected (C++23) 或自定义 Result 类型
template<typename T>
using Result = std::expected<T, GatewayError>;

// 错误类型
class GatewayError {
public:
    enum class Code {
        TemplateParseError,
        TemplateValidationError,
        ProtocolError,
        DeviceOffline,
        CloudPlatformError,
        DataParseError,
        IoError,
        ConfigError
    };
    
    Code code() const { return code_; }
    const std::string& message() const { return message_; }
    const std::string& location() const { return location_; }
    
    static GatewayError templateParseError(const std::string& msg, const std::string& loc) {
        return GatewayError(Code::TemplateParseError, msg, loc);
    }
    
    static GatewayError protocolError(const std::string& protocol, const std::string& msg) {
        return GatewayError(Code::ProtocolError, protocol + ": " + msg);
    }
    
    static GatewayError deviceOffline(const std::string& deviceId) {
        return GatewayError(Code::DeviceOffline, "Device offline: " + deviceId);
    }

private:
    GatewayError(Code code, const std::string& msg, const std::string& loc = "")
        : code_(code), message_(msg), location_(loc) {}
    
    Code code_;
    std::string message_;
    std::string location_;
};
```

### 错误处理策略

1. **模板解析错误**：拒绝加载，返回详细错误位置和原因
2. **协议通信错误**：重试 3 次，失败后标记设备离线
3. **数据解析错误**：记录日志，使用上一次有效值或默认值
4. **云平台错误**：记录日志，30 秒后自动重试
5. **系统资源不足**：触发告警，尝试释放缓存



## 正确性属性

*属性是系统在所有有效执行中应保持为真的特征或行为——本质上是关于系统应该做什么的形式化陈述。属性作为人类可读规范和机器可验证正确性保证之间的桥梁。*

基于需求文档的验收标准，以下是可通过属性测试验证的正确性属性：

### Property 1: 模板解析往返一致性 (Round-Trip)

*对于任意*有效的设备模板 JSON，解析后再序列化，然后再次解析，应该得到与第一次解析等效的设备模型。

```
∀ json ∈ ValidTemplateJSON:
  parse(serialize(parse(json))) ≡ parse(json)
```

**验证: 需求 1.6**

### Property 2: JSON Schema 验证正确性

*对于任意* JSON 字符串，如果它符合预定义的 JSON Schema，则解析器应成功解析；如果不符合，则应返回验证错误。

```
∀ json ∈ String:
  conforms_to_schema(json) ⟹ parse(json).is_ok()
  ¬conforms_to_schema(json) ⟹ parse(json).is_err()
```

**验证: 需求 1.2**

### Property 3: 语法错误报告包含位置信息

*对于任意*包含语法错误的 JSON 字符串，解析器返回的错误应包含非空的位置信息（行号或字符偏移）。

```
∀ json ∈ InvalidJSON:
  let err = parse(json).unwrap_err()
  err.location.is_some() ∧ err.message.len() > 0
```

**验证: 需求 1.3**

### Property 4: 模板持久化往返一致性

*对于任意*已加载的设备模板集合，持久化到本地存储后再恢复，应得到相同数量和内容的模板。

```
∀ templates ∈ Set<DeviceTemplate>:
  let manager = TemplateManager::new()
  for t in templates: manager.load(t)
  manager.persist()
  let restored = manager.restore()
  restored.len() == templates.len() ∧
  ∀ t ∈ templates: restored.contains(t)
```

**验证: 需求 1.5**

### Property 5: 数据类型解析正确性

*对于任意*支持的数据类型和对应的字节表示，解析后的值应与原始值在数值上等效。

```
∀ data_type ∈ {Bool, Int8, Int16, Int32, Float32, Float64, String}:
∀ value ∈ valid_values(data_type):
  let bytes = encode(value, data_type)
  decode(bytes, data_type) ≡ value
```

**验证: 需求 3.1**

### Property 6: 字节序解析正确性

*对于任意*多字节数值和字节序配置，解析结果应符合指定的字节序规则。

```
∀ value ∈ MultiByteValue:
∀ byte_order ∈ {BigEndian, LittleEndian}:
  let bytes_be = encode(value, BigEndian)
  let bytes_le = encode(value, LittleEndian)
  decode(bytes_be, BigEndian) == decode(bytes_le, LittleEndian) == value
```

**验证: 需求 3.2**

### Property 7: 位域提取正确性

*对于任意*寄存器值和位域配置（起始位、位数），提取的值应等于对应位的数值。

```
∀ register ∈ u16:
∀ start_bit ∈ 0..16:
∀ bit_count ∈ 1..(16-start_bit):
  let extracted = extract_bits(register, start_bit, bit_count)
  extracted == (register >> start_bit) & ((1 << bit_count) - 1)
```

**验证: 需求 3.3**

### Property 8: 线性变换正确性

*对于任意*原始值和转换参数（scale, offset），转换后的值应满足 y = scale * x + offset。

```
∀ raw_value ∈ f64:
∀ scale ∈ f64 (scale ≠ 0):
∀ offset ∈ f64:
  let transformed = apply_transform(raw_value, scale, offset)
  |transformed - (scale * raw_value + offset)| < ε
```

**验证: 需求 3.4**

### Property 9: 数据聚合计算正确性

*对于任意*非空数据序列，聚合计算（平均值、最大值、最小值）应与标准算法结果一致。

```
∀ values ∈ NonEmptyVec<f64>:
  aggregate_avg(values) == values.sum() / values.len()
  aggregate_max(values) == values.iter().max()
  aggregate_min(values) == values.iter().min()
```

**验证: 需求 5.1**

### Property 10: 告警触发正确性

*对于任意*数据点值和告警阈值配置，当值超出阈值时应触发告警，否则不应触发。

```
∀ value ∈ f64:
∀ threshold ∈ f64:
∀ condition ∈ {GreaterThan, LessThan}:
  let should_alarm = match condition {
    GreaterThan => value > threshold,
    LessThan => value < threshold,
  }
  check_alarm(value, condition, threshold) == should_alarm
```

**验证: 需求 5.2**

### Property 11: 联动条件判断正确性

*对于任意*数据点状态和联动条件，条件判断结果应与预期逻辑一致。

```
∀ state ∈ DeviceState:
∀ condition ∈ LinkageCondition:
  evaluate_condition(state, condition) == expected_result(state, condition)
```

**验证: 需求 5.3**

## 测试策略

### 单元测试

使用 Google Test (gtest) 框架进行单元测试：

1. **模板解析器测试**
   - 有效模板解析成功
   - 无效模板返回详细错误
   - 各协议类型配置解析

2. **数据类型解析测试**
   - 各数据类型的编解码
   - 字节序处理
   - 位域提取

3. **边缘计算测试**
   - 聚合计算
   - 告警判断
   - 联动条件评估

### 属性测试

使用 **RapidCheck** 库进行属性测试，每个属性测试运行至少 100 次迭代：

```cpp
#include <rapidcheck.h>

// Property 1: 模板解析往返一致性
RC_GTEST_PROP(TemplateParser, RoundTrip, (const DeviceTemplate& tmpl)) {
    // **Feature: iot-gateway-platform, Property 1: 模板解析往返一致性**
    // **Validates: Requirements 1.6**
    
    auto serializer = std::make_unique<JsonTemplateSerializer>();
    auto parser = std::make_unique<JsonTemplateParser>();
    
    auto json1 = serializer->serialize(tmpl);
    RC_ASSERT(json1.has_value());
    
    auto parsed = parser->parse(json1.value());
    RC_ASSERT(parsed.has_value());
    
    auto json2 = serializer->serialize(parsed.value());
    RC_ASSERT(json2.has_value());
    
    auto parsed2 = parser->parse(json2.value());
    RC_ASSERT(parsed2.has_value());
    
    RC_ASSERT(parsed.value() == parsed2.value());
}
```

### 测试标注格式

每个属性测试必须包含以下格式的注释：

```cpp
// **Feature: iot-gateway-platform, Property {number}: {property_text}**
// **Validates: Requirements {requirement_number}**
```

### 依赖库

- **nlohmann/json**: JSON 解析和序列化
- **Google Test**: 单元测试框架
- **RapidCheck**: 属性测试框架
- **Boost.Asio**: 异步 I/O
- **libmodbus**: Modbus 协议实现
- **Paho MQTT C++**: MQTT 客户端
- **open62541**: OPC-UA 客户端
- **libcurl**: HTTP 客户端（用于云平台 API）

### 集成测试

集成测试覆盖以下场景（需要模拟器或实际硬件）：

1. Modbus RTU/TCP 通信
2. MQTT 消息收发
3. 云平台 API 调用
4. 端到端数据流


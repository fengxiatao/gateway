# 需求文档 - 零代码物联网网关平台

## 简介

本项目旨在为公司自研的 RK3568 网关硬件开发一套高性能、可扩展的物联网网关软件平台。该平台的核心目标是实现**零代码设备接入**——通过云端下发设备描述文件（设备模板），网关能够动态解析并适配新的南向设备，无需重新编译或部署代码。

平台采用设备模型驱动架构，支持 Modbus RTU/TCP、MQTT、OPC-UA 等主流工业协议，并提供统一的北向云平台接口，实现设备数据采集、协议转换、边缘计算和云端交互。

### 硬件平台规格
- 处理器：RK3568 四核 ARM Cortex-A55
- 内存：2GB DDR4
- 存储：eMMC + Micro SD
- 通信接口：RS485 x3、RS232 x1、CAN/CAN-FD x2、千兆以太网 x2
- 扩展：USB3.0、PCIe

## 术语表

- **Gateway（网关）**：运行在 RK3568 硬件上的物联网网关软件系统
- **Device Template（设备模板）**：描述南向设备协议、数据点、解析规则的 JSON 配置文件
- **South Interface（南向接口）**：网关与现场设备通信的接口，包括 RS485、CAN、以太网等
- **North Interface（北向接口）**：网关与云平台通信的接口，通常为 MQTT 或 HTTP
- **Protocol Engine（协议引擎）**：运行时解析设备模板并执行协议通信的核心组件
- **Data Point（数据点）**：设备上的一个可读写的数据项，如温度、开关状态等
- **Device Model（设备模型）**：设备的抽象描述，包含数据点定义、协议参数、解析规则
- **Edge Computing（边缘计算）**：在网关本地执行的数据处理和业务逻辑
- **Template Parser（模板解析器）**：将 JSON 设备模板文件解析为内存中设备模型的组件
- **Template Serializer（模板序列化器）**：将设备模型序列化为 JSON 设备模板文件的组件
- **Cloud Bridge（云平台桥接）**：通过第三方云平台 API 控制云端设备的组件
- **Third-Party Cloud（第三方云平台）**：小米 IoT、涂鸦 Tuya 等智能设备云平台

## 需求

### 需求 1：设备模板管理

**用户故事：** 作为系统管理员，我希望通过云端下发设备模板文件，使网关能够动态识别和适配新设备，从而实现零代码设备接入。

#### 验收标准

1. WHEN 云平台下发新的设备模板文件 THEN Gateway SHALL 在 5 秒内完成模板解析并加载到内存
2. WHEN Template Parser 解析设备模板 THEN Gateway SHALL 验证模板格式符合预定义的 JSON Schema
3. WHEN 设备模板包含语法错误 THEN Gateway SHALL 拒绝加载并向云平台报告具体错误位置和原因
4. WHEN 设备模板更新时 THEN Gateway SHALL 支持热更新，在不中断其他设备通信的情况下重新加载模板
5. WHEN Gateway 重启后 THEN Gateway SHALL 自动加载本地缓存的所有有效设备模板
6. WHEN 设备模板被解析后 THEN Template Serializer SHALL 能够将设备模型序列化回等效的模板文件（用于验证解析正确性）

### 需求 2：南向协议支持

**用户故事：** 作为设备集成工程师，我希望网关支持多种工业通信协议，使其能够连接不同厂商的现场设备。

#### 验收标准

1. WHEN 设备模板指定 Modbus RTU 协议 THEN Gateway SHALL 通过 RS485 接口按照模板定义的寄存器地址和数据类型进行通信
2. WHEN 设备模板指定 Modbus TCP 协议 THEN Gateway SHALL 通过以太网接口与设备建立 TCP 连接并执行 Modbus 通信
3. WHEN 设备模板指定 MQTT 协议 THEN Gateway SHALL 作为 MQTT 客户端订阅和发布设备数据
4. WHEN 设备模板指定 OPC-UA 协议 THEN Gateway SHALL 作为 OPC-UA 客户端连接 OPC-UA 服务器并读写节点数据
5. WHEN 设备模板指定 BACnet 协议 THEN Gateway SHALL 通过 BACnet/IP 或 BACnet MS/TP 与楼宇自动化设备通信
6. WHEN 设备模板指定 DL/T645 协议 THEN Gateway SHALL 通过 RS485 接口按照 DL/T645-2007 标准与电能表通信
7. WHEN 设备模板定义数据解析规则 THEN Protocol Engine SHALL 按照规则将原始字节数据转换为标准数据类型
8. WHEN 南向设备通信超时 THEN Gateway SHALL 在 3 次重试失败后标记设备离线并上报云平台
9. WHILE Gateway 运行期间 THEN Gateway SHALL 支持同时管理至少 100 个南向设备连接

### 需求 3：数据点定义与解析

**用户故事：** 作为设备集成工程师，我希望在设备模板中灵活定义数据点的解析规则，使网关能够正确读取各种格式的设备数据。

#### 验收标准

1. WHEN 设备模板定义数据点 THEN Gateway SHALL 支持以下数据类型：bool、int8、int16、int32、float32、float64、string
2. WHEN 设备模板指定字节序 THEN Protocol Engine SHALL 按照指定的大端或小端格式解析数据
3. WHEN 设备模板定义位域解析 THEN Protocol Engine SHALL 能够从单个寄存器中提取多个布尔状态位
4. WHEN 设备模板定义数值转换公式 THEN Protocol Engine SHALL 应用线性变换（y = ax + b）将原始值转换为工程值
5. WHEN 数据点解析失败 THEN Gateway SHALL 记录错误日志并使用上一次有效值或默认值

### 需求 4：北向云平台通信

**用户故事：** 作为云平台运维人员，我希望网关能够稳定地与云平台进行双向通信，实现数据上报和远程控制。

#### 验收标准

1. WHEN Gateway 启动后 THEN Gateway SHALL 在 30 秒内与云平台建立 MQTT 连接
2. WHEN 数据点值发生变化 THEN Gateway SHALL 在 1 秒内将变化数据上报云平台
3. WHEN 云平台下发控制指令 THEN Gateway SHALL 在 500 毫秒内将指令转发给目标南向设备
4. WHEN 北向网络连接中断 THEN Gateway SHALL 将数据缓存到本地存储，待连接恢复后自动补传
5. WHILE 网络连接中断期间 THEN Gateway SHALL 缓存至少 24 小时的设备数据
6. WHEN 云平台下发设备模板 THEN Gateway SHALL 通过 MQTT 主题接收并触发模板更新流程

### 需求 5：边缘计算能力

**用户故事：** 作为系统架构师，我希望网关具备边缘计算能力，能够在本地执行数据处理和简单业务逻辑，减少云端负载。

#### 验收标准

1. WHEN 设备模板定义数据聚合规则 THEN Gateway SHALL 在本地计算平均值、最大值、最小值等统计数据
2. WHEN 设备模板定义告警规则 THEN Gateway SHALL 在数据点超出阈值时立即触发本地告警
3. WHEN 设备模板定义联动规则 THEN Gateway SHALL 根据条件自动执行设备控制动作
4. WHEN 边缘计算任务执行时 THEN Gateway SHALL 确保单个任务执行时间不超过 100 毫秒

### 需求 9：第三方云平台桥接

**用户故事：** 作为智能家居集成商，我希望网关能够通过第三方云平台（小米、涂鸦等）控制智能设备，实现统一的设备管理。

#### 验收标准

1. WHEN 设备模板指定小米 IoT 云平台 THEN Gateway SHALL 通过小米 IoT API 获取设备列表和状态
2. WHEN 设备模板指定涂鸦 Tuya 云平台 THEN Gateway SHALL 通过涂鸦 OpenAPI 获取设备列表和状态
3. WHEN 云平台下发控制指令给第三方云设备 THEN Gateway SHALL 调用对应第三方云平台 API 执行控制
4. WHEN 第三方云设备状态变化 THEN Gateway SHALL 在 5 秒内同步状态到本地设备模型
5. WHEN 第三方云平台 API 调用失败 THEN Gateway SHALL 记录错误并在 30 秒后自动重试
6. WHEN 设备模板定义第三方云平台凭证 THEN Gateway SHALL 安全存储 API Key 和 Secret
7. WHILE Gateway 运行期间 THEN Gateway SHALL 支持同时连接多个第三方云平台

### 需求 6：系统监控与运维

**用户故事：** 作为运维工程师，我希望能够远程监控网关运行状态，及时发现和处理异常情况。

#### 验收标准

1. WHILE Gateway 运行期间 THEN Gateway SHALL 每 60 秒向云平台上报 CPU 使用率、内存使用率、存储空间等系统指标
2. WHEN 系统资源使用率超过 80% THEN Gateway SHALL 向云平台发送告警通知
3. WHEN 云平台下发重启指令 THEN Gateway SHALL 在完成数据持久化后执行安全重启
4. WHEN Gateway 发生异常崩溃 THEN Gateway SHALL 在重启后自动恢复到崩溃前的运行状态
5. WHEN 云平台请求日志 THEN Gateway SHALL 上传指定时间范围内的运行日志

### 需求 7：安全性

**用户故事：** 作为安全管理员，我希望网关具备完善的安全机制，防止未授权访问和数据泄露。

#### 验收标准

1. WHEN Gateway 与云平台通信时 THEN Gateway SHALL 使用 TLS 1.2 或更高版本加密所有数据传输
2. WHEN 设备模板下发时 THEN Gateway SHALL 验证模板的数字签名确保来源可信
3. WHEN 用户尝试本地登录 THEN Gateway SHALL 要求用户名和密码认证
4. WHEN 连续 5 次登录失败 THEN Gateway SHALL 锁定账户 30 分钟

### 需求 8：性能与资源约束

**用户故事：** 作为嵌入式开发工程师，我希望网关软件在 2GB 内存的 RK3568 平台上高效运行，充分利用硬件资源。

#### 验收标准

1. WHILE Gateway 正常运行时 THEN Gateway SHALL 内存占用不超过 512MB
2. WHILE Gateway 正常运行时 THEN Gateway SHALL CPU 平均使用率不超过 30%
3. WHEN Gateway 冷启动时 THEN Gateway SHALL 在 30 秒内完成初始化并开始正常工作
4. WHEN 同时处理 100 个设备的数据采集 THEN Gateway SHALL 保持数据采集周期误差在 10% 以内

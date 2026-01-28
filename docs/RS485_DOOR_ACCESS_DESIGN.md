# RS485 继电器门禁控制 - 技术设计文档

## 硬件型号

**微雪 Modbus RTU Relay (D)** - 8路继电器模块

参考文档: https://www.waveshare.net/wiki/Modbus_RTU_Relay_(D)

## 1. 场景描述

```
┌─────────────┐     RS485 总线      ┌─────────────────┐
│  RK3568     │ =================== │  8口继电器模块   │
│  边缘网关   │                     │  (Modbus RTU)   │
└─────────────┘                     └────────┬────────┘
                                             │
                    ┌────────────────────────┴────────────────────────┐
                    │                        │                        │
               ┌────┴────┐              ┌────┴────┐              ┌────┴────┐
               │ 办公室1 │              │ 办公室2 │    ...       │ 办公室8 │
               │  门锁   │              │  门锁   │              │  门锁   │
               └─────────┘              └─────────┘              └─────────┘
```

## 2. 技术问题清单

### 2.1 通信层问题

| 问题 | 风险等级 | 现象 | 原因 |
|------|---------|------|------|
| **总线冲突** | 🔴 高 | 多个命令同时发送导致通信失败 | RS485 是半双工，同一时间只能一个主机发送 |
| **通信超时** | 🔴 高 | 命令无响应 | 线路干扰、接触不良、从站故障 |
| **CRC 校验失败** | 🟡 中 | 数据包被丢弃 | 电磁干扰、波特率不匹配 |
| **地址冲突** | 🔴 高 | 控制错误的设备 | 多个设备配置了相同地址 |
| **波特率不匹配** | 🔴 高 | 完全无法通信 | 主从设备波特率配置不一致 |

### 2.2 继电器层问题

| 问题 | 风险等级 | 现象 | 原因 |
|------|---------|------|------|
| **触点抖动** | 🟡 中 | 继电器频繁吸合/释放 | 短时间内多次触发 |
| **触点粘连** | 🔴 高 | 继电器无法释放 | 负载过大、频繁开关导致触点烧蚀 |
| **机械寿命** | 🟡 中 | 继电器失效 | 超过额定动作次数 |
| **状态不同步** | 🟡 中 | 软件状态与实际不一致 | 命令丢失、未读取反馈 |

### 2.3 门禁应用层问题

| 问题 | 风险等级 | 现象 | 原因 |
|------|---------|------|------|
| **并发开门** | 🟡 中 | 多人同时刷卡，部分失败 | 命令排队处理不当 |
| **开门超时** | 🟡 中 | 门长时间未关闭 | 用户忘记关门、门禁传感器故障 |
| **消防联动失败** | 🔴 高 | 紧急情况无法开门 | 通信故障、程序 bug |
| **防夹人** | 🔴 高 | 门关闭时夹伤人员 | 没有检测门中间是否有障碍物 |
| **断电处理** | 🔴 高 | 断电后门打不开 | 没有考虑 fail-safe 设计 |

## 3. 解决方案

### 3.1 总线冲突解决方案

```cpp
// 解决方案：总线互斥锁 + 命令队列

class DoorAccessRelayController {
private:
    std::mutex busMutex_;  // 总线访问互斥锁
    std::priority_queue<UnlockRequest> requestQueue_;  // 优先级队列
    
    Result<void, GatewayError> executeModbusCommand(...) {
        // 确保同一时间只有一个命令访问总线
        std::lock_guard<std::mutex> lock(busMutex_);
        
        // 执行 Modbus 命令
        return modbusDriver_->writeSingleCoil(address, value);
    }
};
```

### 3.2 通信重试机制

```cpp
// 解决方案：指数退避重试

Result<void, GatewayError> executeWithRetry(uint8_t channel, bool state) {
    const uint32_t MAX_RETRIES = 3;
    const uint32_t BASE_DELAY_MS = 100;
    
    for (uint32_t retry = 0; retry <= MAX_RETRIES; ++retry) {
        auto result = executeModbusCommand(channel, state);
        
        if (result.is_ok()) {
            return result;  // 成功
        }
        
        // 指数退避
        uint32_t delayMs = BASE_DELAY_MS * (1 << retry);  // 100, 200, 400, 800ms
        std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
        
        statistics_.retryCount++;
    }
    
    return Result<void, GatewayError>::err(
        GatewayError::protocolError("Modbus", "Max retries exceeded"));
}
```

### 3.3 防抖动设计

```cpp
// 解决方案：冷却时间检查

struct DoorAccessConfig {
    uint32_t cooldownMs = 2000;  // 同一门 2 秒内不能重复开锁
};

bool canOperateChannel(uint8_t channel) const {
    auto now = std::chrono::steady_clock::now();
    auto lastUnlock = channelStatus_[channel].lastUnlockTime;
    
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        now - lastUnlock).count();
    
    if (elapsed < config_.cooldownMs) {
        // 在冷却期内，拒绝请求
        return false;
    }
    
    return true;
}
```

### 3.4 并发请求处理

```cpp
// 解决方案：优先级队列

enum class UnlockPriority {
    Normal = 0,     // 普通刷卡
    High = 1,       // 远程管理
    Emergency = 2,  // 消防联动
    System = 3      // 系统级
};

// 紧急请求优先处理
std::priority_queue<UnlockRequest> requestQueue_;

// 消防联动：直接执行，不走队列
Result<void, GatewayError> unlockAll() {
    for (uint8_t i = 0; i < channelCount_; ++i) {
        // 同步执行，不入队
        executeModbusCommand(i, true, MAX_RETRIES);
    }
    return Result<void, GatewayError>::ok();
}
```

### 3.5 状态同步设计

```cpp
// 解决方案：定时轮询 + 事件驱动

void statusPollingThread() {
    while (running_) {
        // 每秒轮询一次继电器状态
        auto states = readRelayStates();
        
        for (size_t i = 0; i < states.size(); ++i) {
            if (states[i] != channelStatus_[i].relayOn) {
                // 状态变化，触发回调
                channelStatus_[i].relayOn = states[i];
                if (doorStateCallback_) {
                    doorStateCallback_(i, states[i] ? DoorState::Unlocked : DoorState::Locked);
                }
            }
        }
        
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }
}
```

### 3.6 开门超时告警

```cpp
// 解决方案：超时检测 + 告警回调

void checkDoorOpenTimeout() {
    auto now = std::chrono::steady_clock::now();
    
    for (auto& channel : channelStatus_) {
        if (channel.relayOn) {  // 继电器处于开启状态
            auto openDuration = std::chrono::duration_cast<std::chrono::seconds>(
                now - channel.lastStateChangeTime).count();
            
            if (openDuration > 30) {  // 超过 30 秒
                if (alarmCallback_) {
                    alarmCallback_(channel.channel, "DOOR_OPEN_TIMEOUT",
                        "门 " + std::to_string(channel.channel) + " 开启超过 30 秒");
                }
            }
        }
    }
}
```

### 3.7 自动锁定设计

```cpp
// 解决方案：定时自动关闭继电器

void autoLockThread() {
    while (running_) {
        std::unique_lock<std::mutex> lock(autoLockMutex_);
        
        // 等待需要自动锁定的任务
        autoLockCondition_.wait(lock, [this]() {
            return !running_ || !autoLockTasks_.empty();
        });
        
        auto now = std::chrono::steady_clock::now();
        
        // 执行到期的锁定任务
        for (auto& task : autoLockTasks_) {
            if (now >= task.lockTime) {
                executeModbusCommand(task.channel, false);  // 关闭继电器
            }
        }
    }
}
```

## 4. 配置参数建议

```json
{
  "door_access": {
    "rs485": {
      "port": "/dev/ttyUSB0",
      "baudRate": 9600,
      "slaveAddress": 1,
      "parity": "none",
      "stopBits": 1
    },
    "timing": {
      "unlockDurationMs": 3000,
      "cooldownMs": 2000,
      "commandTimeoutMs": 1000,
      "maxRetryCount": 3,
      "retryDelayMs": 100,
      "pollIntervalMs": 1000
    },
    "safety": {
      "doorOpenTimeoutMs": 30000,
      "enableFireMode": true,
      "failSafeUnlock": true
    }
  }
}
```

## 5. 微雪继电器 Modbus 协议详解

### 5.1 支持的功能码

| 功能码 | 功能 | 用途 |
|--------|------|------|
| **0x01** | 读线圈状态 | 读取继电器当前状态 |
| **0x02** | 读离散输入 | 读取 DI 数字量输入 |
| **0x03** | 读保持寄存器 | 读取配置参数 |
| **0x05** | 写单个线圈 | 控制单个继电器 |
| **0x0F** | 写多个线圈 | 同时控制多个继电器 |
| **0x10** | 写多个寄存器 | ⭐ **闪开闪闭** / 配置 |

### 5.2 ⭐ 闪开功能 (门禁核心)

**闪开** = 继电器先吸合，延时后**硬件自动释放**

这是门禁场景的**最佳实践**，优势：
- 硬件定时，不依赖软件
- 即使网关崩溃，继电器也会自动复位
- 时间精度 100ms，最长 25.5 秒

```
指令格式 (以通道0为例，延时3秒):

发送: 01 10 01 00 00 01 02 00 1E XX XX
      │  │  ├───┤ ├───┤ │  ├───┤ ├───┤
      │  │  │     │     │  │     └─ CRC16
      │  │  │     │     │  └─ 延时值 (0x1E = 30 × 100ms = 3秒)
      │  │  │     │     └─ 字节数
      │  │  │     └─ 寄存器数量 (1个)
      │  │  └─ 寄存器地址 (0x0100 + channel)
      │  └─ 功能码 0x10
      └─ 设备地址

返回: 01 10 01 00 00 01 XX XX
```

### 5.3 控制单个继电器 (功能码 0x05)

```
开启通道0:
发送: 01 05 00 00 FF 00 8C 3A
      │  │  ├───┤ ├───┤ ├───┤
      │  │  │     │     └─ CRC16
      │  │  │     └─ 数据 (0xFF00=开, 0x0000=关)
      │  │  └─ 线圈地址 (0x0000 + channel)
      │  └─ 功能码 0x05
      └─ 设备地址

返回: 01 05 00 00 FF 00 8C 3A  (原样返回)
```

### 5.4 读取继电器状态 (功能码 0x01)

```
读取8路状态:
发送: 01 01 00 00 00 08 3D CC
      │  │  ├───┤ ├───┤ ├───┤
      │  │  │     │     └─ CRC16
      │  │  │     └─ 数量 (8个)
      │  │  └─ 起始地址
      │  └─ 功能码 0x01
      └─ 设备地址

返回: 01 01 01 0F XX XX
      │  │  │  │  └─ CRC16
      │  │  │  └─ 状态掩码 (0x0F = CH1-4开, CH5-8关)
      │  │  └─ 字节数
      │  └─ 功能码
      └─ 设备地址
```

### 5.5 DI 数字量输入 (门磁检测)

模块带有 8 路数字量输入，可用于检测门磁状态：

```
┌──────────────────────────────────────────┐
│  DI 接线:                                 │
│                                          │
│  门磁传感器 (干接点) ───┬─── DI1         │
│                       └─── DGND          │
│                                          │
│  读取响应时间: ~75ms                      │
└──────────────────────────────────────────┘
```

## 6. 硬件注意事项

### 6.1 RS485 总线布线

```
┌──────────────────────────────────────────────────────────────┐
│                     RS485 布线规范                            │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│  ✅ 正确布线：                                                │
│                                                              │
│    网关 ─────┬─────┬─────┬─────┬───── 继电器模块            │
│              │     │     │     │                             │
│            120Ω                120Ω   (两端加终端电阻)       │
│                                                              │
│  ❌ 错误布线：                                                │
│                                                              │
│    网关 ─────┼─────┼─────┼─────┼───── 继电器模块            │
│              │     │     │     │                             │
│           分支过多，反射干扰                                  │
│                                                              │
├──────────────────────────────────────────────────────────────┤
│  关键参数：                                                   │
│  • 总线最大长度：1200m (9600bps)                              │
│  • 最大节点数：32 个                                          │
│  • 推荐使用双绞屏蔽线                                         │
│  • 两端各加 120Ω 终端电阻                                     │
│  • 波特率越高，最大距离越短                                    │
└──────────────────────────────────────────────────────────────┘
```

### 6.2 继电器选型

| 参数 | 建议值 | 说明 |
|------|-------|------|
| 额定电流 | ≥5A | 考虑门禁电磁锁功率 |
| 机械寿命 | ≥10万次 | 每天100次，可用3年 |
| 触点形式 | 常开(NO) | 断电时门锁锁定 |
| 响应时间 | <10ms | 快速响应 |

### 6.3 Fail-Safe 设计

```
┌──────────────────────────────────────────────────────────────┐
│                   Fail-Safe 设计原则                          │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│  门禁场景的安全设计：                                         │
│                                                              │
│  1. 消防优先：                                                │
│     - 火灾时自动开启所有门                                    │
│     - 与消防系统联动                                          │
│                                                              │
│  2. 断电处理：                                                │
│     - 使用常开型继电器 + 电磁锁                               │
│     - 断电时电磁锁断电，门可推开                              │
│                                                              │
│  3. 通信故障：                                                │
│     - 超过N秒无心跳，自动解锁                                 │
│     - 本地缓存上次状态                                        │
│                                                              │
│  4. 防夹人：                                                  │
│     - 配合门磁传感器                                          │
│     - 检测到有人时不执行关门                                  │
│                                                              │
└──────────────────────────────────────────────────────────────┘
```

## 7. 测试清单

### 7.1 功能测试

- [ ] 单门开锁测试
- [ ] 8门同时开锁测试
- [ ] 快速连续开锁测试 (防抖动)
- [ ] 开锁超时自动锁定测试
- [ ] 消防联动全开测试

### 7.2 异常测试

- [ ] RS485 断线恢复测试
- [ ] 命令超时重试测试
- [ ] 继电器故障检测测试
- [ ] 断电恢复测试
- [ ] 高并发压力测试

### 7.3 性能指标

| 指标 | 目标值 | 说明 |
|------|-------|------|
| 开锁响应时间 | <500ms | 从刷卡到门开 |
| 命令成功率 | >99.9% | 含重试 |
| 并发处理能力 | 8路/秒 | 8个门同时开锁 |
| 状态同步延迟 | <1秒 | 实际状态与显示状态 |

## 8. 日志和审计

```cpp
// 每次开锁操作都要记录日志
struct UnlockLog {
    std::string timestamp;
    std::string requestId;
    uint8_t channel;
    std::string userId;
    std::string method;      // "card", "face", "remote", "fire"
    bool success;
    uint32_t latencyMs;
    uint32_t retryCount;
    std::string errorMessage;
};

// 保留至少 30 天的开锁记录
// 用于安全审计和问题排查
```

## 9. 监控告警

| 告警类型 | 触发条件 | 处理方式 |
|---------|---------|---------|
| 通信故障 | 连续3次命令失败 | 短信/邮件通知运维 |
| 门开超时 | 门开启超过30秒 | APP推送+声光报警 |
| 继电器故障 | 状态读取异常 | 切换备用通道 |
| 高频操作 | 同一门1分钟内>10次 | 临时锁定+告警 |

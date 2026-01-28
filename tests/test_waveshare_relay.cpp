/**
 * @file test_waveshare_relay.cpp
 * @brief 微雪 Modbus RTU Relay (D) 测试程序
 * 
 * 使用方法:
 *   ./test_waveshare_relay /dev/ttyUSB0 [命令] [参数...]
 * 
 * 命令:
 *   version          - 读取软件版本
 *   status           - 读取继电器状态
 *   di               - 读取数字量输入
 *   on <ch>          - 打开指定通道 (0-7)
 *   off <ch>         - 关闭指定通道
 *   flash <ch> <ms>  - 闪开 (开锁后自动关闭)
 *   all_on           - 全部打开
 *   all_off          - 全部关闭
 *   door_test        - 门禁控制测试
 */

#include "gateway/device/waveshare_relay.hpp"
#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <cstring>

using namespace gateway;

void printUsage(const char* progName) {
    std::cout << "\n========================================\n";
    std::cout << "  微雪 Modbus RTU Relay 测试工具\n";
    std::cout << "========================================\n\n";
    std::cout << "用法: " << progName << " <串口> <命令> [参数...]\n\n";
    std::cout << "串口:  /dev/ttyUSB0 或其他\n\n";
    std::cout << "命令:\n";
    std::cout << "  version          读取软件版本\n";
    std::cout << "  status           读取继电器状态\n";
    std::cout << "  di               读取数字量输入 (门磁)\n";
    std::cout << "  on <ch>          打开指定通道 (0-7)\n";
    std::cout << "  off <ch>         关闭指定通道\n";
    std::cout << "  flash <ch> <ms>  闪开 (门禁开锁)\n";
    std::cout << "  all_on           全部打开 (消防模式)\n";
    std::cout << "  all_off          全部关闭\n";
    std::cout << "  door_test        门禁控制器测试\n";
    std::cout << "\n示例:\n";
    std::cout << "  " << progName << " /dev/ttyUSB0 version\n";
    std::cout << "  " << progName << " /dev/ttyUSB0 flash 0 3000  # 通道0开锁3秒\n";
    std::cout << std::endl;
}

void printRelayStates(const std::vector<bool>& states) {
    std::cout << "\n继电器状态:\n";
    std::cout << "┌────┬────┬────┬────┬────┬────┬────┬────┐\n";
    std::cout << "│ CH0│ CH1│ CH2│ CH3│ CH4│ CH5│ CH6│ CH7│\n";
    std::cout << "├────┼────┼────┼────┼────┼────┼────┼────┤\n";
    std::cout << "│";
    for (size_t i = 0; i < states.size(); ++i) {
        std::cout << (states[i] ? " ON " : " OFF") << "│";
    }
    std::cout << "\n└────┴────┴────┴────┴────┴────┴────┴────┘\n";
}

void printDigitalInputs(const std::vector<bool>& states) {
    std::cout << "\n数字量输入 (门磁状态):\n";
    std::cout << "┌────┬────┬────┬────┬────┬────┬────┬────┐\n";
    std::cout << "│ DI0│ DI1│ DI2│ DI3│ DI4│ DI5│ DI6│ DI7│\n";
    std::cout << "├────┼────┼────┼────┼────┼────┼────┼────┤\n";
    std::cout << "│";
    for (size_t i = 0; i < states.size(); ++i) {
        std::cout << (states[i] ? " 开 " : " 关 ") << "│";
    }
    std::cout << "\n└────┴────┴────┴────┴────┴────┴────┴────┘\n";
    std::cout << "(开=门打开/有信号, 关=门关闭/无信号)\n";
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        printUsage(argv[0]);
        return 1;
    }
    
    std::string port = argv[1];
    std::string command = argv[2];
    
    // 初始化驱动
    WaveshareRelayConfig config;
    config.portName = port;
    config.baudRate = 9600;
    config.deviceAddress = 0x01;
    config.responseTimeoutMs = 1000;
    config.retryCount = 3;
    
    WaveshareRelayDriver driver;
    
    auto initResult = driver.initialize(config);
    if (!initResult.is_ok()) {
        std::cerr << "初始化失败: " << initResult.error().message() << std::endl;
        return 1;
    }
    
    auto connectResult = driver.connect();
    if (!connectResult.is_ok()) {
        std::cerr << "连接失败: " << connectResult.error().message() << std::endl;
        return 1;
    }
    
    std::cout << "✅ 已连接到 " << port << std::endl;
    
    // 处理命令
    if (command == "version") {
        auto result = driver.readSoftwareVersion();
        if (result.is_ok()) {
            std::cout << "软件版本: " << result.value() << std::endl;
        } else {
            std::cerr << "读取失败: " << result.error().message() << std::endl;
        }
    }
    else if (command == "status") {
        auto result = driver.readRelayStates();
        if (result.is_ok()) {
            printRelayStates(result.value());
        } else {
            std::cerr << "读取失败: " << result.error().message() << std::endl;
        }
    }
    else if (command == "di") {
        auto result = driver.readDigitalInputs();
        if (result.is_ok()) {
            printDigitalInputs(result.value());
        } else {
            std::cerr << "读取失败: " << result.error().message() << std::endl;
        }
    }
    else if (command == "on" && argc >= 4) {
        int ch = std::stoi(argv[3]);
        auto result = driver.setSingleRelay(ch, true);
        if (result.is_ok()) {
            std::cout << "✅ 通道 " << ch << " 已打开" << std::endl;
        } else {
            std::cerr << "操作失败: " << result.error().message() << std::endl;
        }
    }
    else if (command == "off" && argc >= 4) {
        int ch = std::stoi(argv[3]);
        auto result = driver.setSingleRelay(ch, false);
        if (result.is_ok()) {
            std::cout << "✅ 通道 " << ch << " 已关闭" << std::endl;
        } else {
            std::cerr << "操作失败: " << result.error().message() << std::endl;
        }
    }
    else if (command == "flash" && argc >= 5) {
        int ch = std::stoi(argv[3]);
        int ms = std::stoi(argv[4]);
        
        std::cout << "⏱️  闪开通道 " << ch << ", 延时 " << ms << "ms 后自动关闭..." << std::endl;
        
        auto result = driver.flashOpen(ch, ms);
        if (result.is_ok()) {
            std::cout << "✅ 闪开命令已发送 (硬件将在 " << ms << "ms 后自动关闭)" << std::endl;
        } else {
            std::cerr << "操作失败: " << result.error().message() << std::endl;
        }
    }
    else if (command == "all_on") {
        auto result = driver.openAll();
        if (result.is_ok()) {
            std::cout << "✅ 全部已打开 (消防模式)" << std::endl;
        } else {
            std::cerr << "操作失败: " << result.error().message() << std::endl;
        }
    }
    else if (command == "all_off") {
        auto result = driver.closeAll();
        if (result.is_ok()) {
            std::cout << "✅ 全部已关闭" << std::endl;
        } else {
            std::cerr << "操作失败: " << result.error().message() << std::endl;
        }
    }
    else if (command == "door_test") {
        std::cout << "\n========== 门禁控制器测试 ==========\n" << std::endl;
        
        // 使用门禁控制器
        WaveshareDoorController doorCtrl;
        WaveshareDoorController::Config doorConfig;
        doorConfig.relay = config;
        doorConfig.unlockDurationMs = 3000;  // 开锁3秒
        doorConfig.cooldownMs = 2000;        // 冷却2秒
        doorConfig.useHardwareTimer = true;
        
        // 设置回调
        doorCtrl.setUnlockCallback([](uint8_t ch, bool success, const std::string& msg) {
            std::cout << "[回调] 通道 " << (int)ch << ": " 
                      << (success ? "✅ " : "❌ ") << msg << std::endl;
        });
        
        auto initRes = doorCtrl.initialize(doorConfig);
        if (!initRes.is_ok()) {
            std::cerr << "初始化失败: " << initRes.error().message() << std::endl;
            return 1;
        }
        
        auto startRes = doorCtrl.start();
        if (!startRes.is_ok()) {
            std::cerr << "启动失败: " << startRes.error().message() << std::endl;
            return 1;
        }
        
        std::cout << "✅ 门禁控制器已启动\n" << std::endl;
        
        // 测试开锁
        std::cout << "测试1: 开锁通道0 (3秒后自动关闭)..." << std::endl;
        auto unlockRes = doorCtrl.unlock(0);
        if (!unlockRes.is_ok()) {
            std::cerr << "开锁失败: " << unlockRes.error().message() << std::endl;
        }
        
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        
        // 测试防抖动
        std::cout << "\n测试2: 立即再次开锁 (应被拒绝,冷却期)..." << std::endl;
        auto unlockRes2 = doorCtrl.unlock(0);
        if (!unlockRes2.is_ok()) {
            std::cout << "预期结果: " << unlockRes2.error().message() << std::endl;
        }
        
        std::cout << "\n等待冷却期结束 (2秒)..." << std::endl;
        std::this_thread::sleep_for(std::chrono::milliseconds(2500));
        
        // 测试再次开锁
        std::cout << "\n测试3: 冷却期后再次开锁..." << std::endl;
        auto unlockRes3 = doorCtrl.unlock(0, 2000);  // 自定义2秒
        if (!unlockRes3.is_ok()) {
            std::cerr << "开锁失败: " << unlockRes3.error().message() << std::endl;
        }
        
        std::cout << "\n测试完成!" << std::endl;
        
        doorCtrl.stop();
    }
    else {
        printUsage(argv[0]);
        return 1;
    }
    
    driver.disconnect();
    return 0;
}

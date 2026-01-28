/**
 * 智能楼宇物联网网关 - 主程序入口
 * 
 * 基于野火 RK3568 ARM Linux 平台
 * 
 * 功能特性:
 * - RS485 设备通信 (继电器、空调、窗帘)
 * - 以太网设备通信 (灯光开关、人脸门禁)
 * - 蓝牙设备通信 (智能门锁)
 * - 视频管理 (ONVIF/RTSP 摄像头)
 * - 场景联动 (自动化规则)
 * - Web 管理界面 (HTTP REST API)
 * - 实时推送 (WebSocket)
 * - 移动端接口 (MQTT)
 * - 边缘服务器对接
 */

#include "gateway/gateway_app.hpp"
#include <iostream>
#include <cstring>

void printUsage(const char* programName) {
    std::cout << "智能楼宇物联网网关 v1.0.0\n"
              << "\n"
              << "用法: " << programName << " [选项]\n"
              << "\n"
              << "选项:\n"
              << "  -c, --config <file>   指定配置文件路径 (默认: /etc/gateway/config.json)\n"
              << "  -h, --help            显示帮助信息\n"
              << "  -v, --version         显示版本信息\n"
              << "\n"
              << "示例:\n"
              << "  " << programName << "                           使用默认配置启动\n"
              << "  " << programName << " -c /path/to/config.json   使用指定配置文件启动\n"
              << "\n"
              << "服务端口:\n"
              << "  HTTP REST API:  8080   (Web管理界面 + REST接口)\n"
              << "  WebSocket:      8081   (实时状态推送)\n"
              << "  MQTT:           1883   (移动端/小程序接口)\n"
              << "  MQTT WebSocket: 9001   (浏览器MQTT)\n"
              << std::endl;
}

void printVersion() {
    std::cout << "智能楼宇物联网网关\n"
              << "版本: 1.0.0\n"
              << "平台: RK3568 ARM Linux\n"
              << "构建: " << __DATE__ << " " << __TIME__ << "\n"
              << std::endl;
}

int main(int argc, char* argv[]) {
    std::string configFile = "/etc/gateway/config.json";
    
    // 解析命令行参数
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0) {
            printUsage(argv[0]);
            return 0;
        }
        
        if (std::strcmp(argv[i], "-v") == 0 || std::strcmp(argv[i], "--version") == 0) {
            printVersion();
            return 0;
        }
        
        if ((std::strcmp(argv[i], "-c") == 0 || std::strcmp(argv[i], "--config") == 0) 
            && i + 1 < argc) {
            configFile = argv[++i];
        }
    }
    
    std::cout << "========================================\n"
              << "   智能楼宇物联网网关 v1.0.0\n"
              << "   Smart Building IoT Gateway\n"
              << "========================================\n"
              << std::endl;
    
    // 创建网关应用
    gateway::GatewayApp app;
    
    // 初始化
    std::cout << "[INFO] 正在初始化网关..." << std::endl;
    
    auto initResult = app.initialize(configFile);
    if (!initResult.is_ok()) {
        std::cerr << "[ERROR] 初始化失败: " << initResult.error().message() << std::endl;
        return 1;
    }
    
    // 启动服务
    std::cout << "[INFO] 正在启动服务..." << std::endl;
    
    auto startResult = app.start();
    if (!startResult.is_ok()) {
        std::cerr << "[ERROR] 启动失败: " << startResult.error().message() << std::endl;
        return 1;
    }
    
    auto config = app.getConfig();
    std::cout << "[INFO] 网关启动成功!\n"
              << "[INFO] 网关ID: " << config.gatewayId << "\n"
              << "[INFO] HTTP API: http://0.0.0.0:" << config.httpPort << "/api/v1\n"
              << "[INFO] Web管理: http://0.0.0.0:" << config.httpPort << "\n"
              << "[INFO] WebSocket: ws://0.0.0.0:" << config.wsPort << "\n"
              << "[INFO] MQTT: mqtt://0.0.0.0:" << config.mqttPort << "\n"
              << "[INFO] 按 Ctrl+C 停止服务\n"
              << std::endl;
    
    // 运行（阻塞直到收到停止信号）
    app.run();
    
    std::cout << "\n[INFO] 网关已停止" << std::endl;
    
    return 0;
}

cmake_minimum_required(VERSION 3.16)
project(iot_gateway_platform VERSION 1.0.0 LANGUAGES CXX)

# C++17 标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 编译选项
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_compile_options(-Wall -Wextra -Wpedantic)

# 输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# 包含目录
include_directories(${CMAKE_SOURCE_DIR}/include)

# 第三方库目录
set(THIRD_PARTY_DIR ${CMAKE_SOURCE_DIR}/libs)

# nlohmann/json (header-only)
set(JSON_INCLUDE_DIR ${THIRD_PARTY_DIR}/json/include)
if(NOT EXISTS ${JSON_INCLUDE_DIR}/nlohmann/json.hpp)
    message(STATUS "Downloading nlohmann/json...")
    file(DOWNLOAD
        "https://github.com/nlohmann/json/releases/download/v3.11.3/json.hpp"
        "${JSON_INCLUDE_DIR}/nlohmann/json.hpp"
        SHOW_PROGRESS
        STATUS DOWNLOAD_STATUS
    )
    list(GET DOWNLOAD_STATUS 0 STATUS_CODE)
    if(NOT STATUS_CODE EQUAL 0)
        message(FATAL_ERROR "Failed to download nlohmann/json")
    endif()
endif()
include_directories(${JSON_INCLUDE_DIR})

# RapidCheck (property-based testing) - using local header-only implementation
set(RAPIDCHECK_INCLUDE_DIR ${THIRD_PARTY_DIR}/rapidcheck/include)
include_directories(${RAPIDCHECK_INCLUDE_DIR})

# 启用测试
enable_testing()

# 核心库
add_library(gateway_core STATIC
    src/core/gateway_error.cpp
    src/core/logger.cpp
    src/template/schema_validator.cpp
    src/template/template_parser.cpp
    src/template/template_serializer.cpp
    src/template/template_manager.cpp
    src/edge/aggregator.cpp
    src/edge/alarm_manager.cpp
    src/edge/linkage_engine.cpp
    src/store/data_point_store.cpp
    src/protocol/protocol_driver.cpp
    src/protocol/modbus_rtu_driver.cpp
    src/protocol/modbus_tcp_driver.cpp
    src/protocol/mqtt_driver.cpp
    src/north/north_client.cpp
    src/north/data_cache.cpp
    src/cloud/cloud_bridge.cpp
    src/cloud/tuya_bridge.cpp
    src/cloud/xiaomi_bridge.cpp
    src/test/rs485_port_tester.cpp
    # Phase 1: 串口与设备驱动层
    src/serial/serial_port.cpp
    src/serial/usb_rs485_manager.cpp
    src/device/device_driver.cpp
    src/device/relay_controller.cpp
    src/device/ac_controller.cpp
    src/device/curtain_controller.cpp
    # 微雪继电器门禁专用驱动
    src/device/waveshare_relay.cpp
    # src/device/door_access_relay.cpp  # TODO: 需要适配 ModbusRtuDriver 接口
    # 生产级门禁控制器
    src/device/production_door_controller.cpp
    # Phase 2: 以太网设备
    src/device/light_controller.cpp
    src/device/face_access.cpp
    # Phase 3: 蓝牙模块
    src/bluetooth/bluetooth_driver.cpp
    src/device/smart_lock.cpp
    # Phase 4: 视频子系统
    src/video/camera_manager.cpp
    # Phase 5: 边缘联动与云端对接
    src/edge/scene_manager.cpp
    src/cloud/edge_server_client.cpp
    # Phase 6: API 服务层
    src/api/http_server.cpp
    src/api/websocket_server.cpp
    src/api/mqtt_broker.cpp
    src/api/api_routes.cpp
    src/api/relay_api.cpp
    src/api/production_api.cpp
    # 网关主程序
    src/gateway_app.cpp
)
target_include_directories(gateway_core PUBLIC 
    ${CMAKE_SOURCE_DIR}/include
    ${JSON_INCLUDE_DIR}
)
# 查找 OpenSSL
find_package(OpenSSL REQUIRED)

target_link_libraries(gateway_core PUBLIC pthread OpenSSL::SSL OpenSSL::Crypto)

# 网关主程序可执行文件
add_executable(gateway src/main.cpp)
target_link_libraries(gateway PRIVATE gateway_core)

# 测试 - 使用简单的测试框架
add_subdirectory(tests)

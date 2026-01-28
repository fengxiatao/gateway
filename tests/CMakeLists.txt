# 基础类型测试
add_executable(test_core
    test_result.cpp
    test_gateway_error.cpp
    test_main.cpp
)

target_link_libraries(test_core
    gateway_core
)

add_test(NAME test_core COMMAND test_core)

# 数据模型属性测试
add_executable(test_data_model_properties
    test_data_model_properties.cpp
)

target_link_libraries(test_data_model_properties
    gateway_core
)

add_test(NAME test_data_model_properties COMMAND test_data_model_properties)

# 模板解析器属性测试
add_executable(test_template_properties
    test_template_properties.cpp
)

target_link_libraries(test_template_properties
    gateway_core
)

add_test(NAME test_template_properties COMMAND test_template_properties)

# 边缘计算引擎属性测试
add_executable(test_edge_properties
    test_edge_properties.cpp
)

target_link_libraries(test_edge_properties
    gateway_core
)

add_test(NAME test_edge_properties COMMAND test_edge_properties)

# 数据点存储单元测试
add_executable(test_data_point_store
    test_data_point_store.cpp
)

target_link_libraries(test_data_point_store
    gateway_core
)

add_test(NAME test_data_point_store COMMAND test_data_point_store)

# 协议驱动单元测试
add_executable(test_protocol_driver
    test_protocol_driver.cpp
)

target_link_libraries(test_protocol_driver
    gateway_core
)

add_test(NAME test_protocol_driver COMMAND test_protocol_driver)

# 北向通信客户端单元测试
add_executable(test_north_client
    test_north_client.cpp
)

target_link_libraries(test_north_client
    gateway_core
)

add_test(NAME test_north_client COMMAND test_north_client)

# 数据缓存单元测试
add_executable(test_data_cache
    test_data_cache.cpp
)

target_link_libraries(test_data_cache
    gateway_core
)

add_test(NAME test_data_cache COMMAND test_data_cache)


# 云平台桥接单元测试
add_executable(test_cloud_bridge
    test_cloud_bridge.cpp
)

target_link_libraries(test_cloud_bridge
    gateway_core
)

add_test(NAME test_cloud_bridge COMMAND test_cloud_bridge)

# RS485端口测试程序
add_executable(test_rs485_ports
    test_rs485_ports.cpp
)

target_link_libraries(test_rs485_ports
    gateway_core
)

add_test(NAME test_rs485_ports COMMAND test_rs485_ports)

# RS485双端口对接测试
add_executable(test_rs485_loopback
    test_rs485_loopback.cpp
)

target_link_libraries(test_rs485_loopback
    pthread
)

# 微雪继电器测试程序
add_executable(test_waveshare_relay
    test_waveshare_relay.cpp
)

target_link_libraries(test_waveshare_relay
    gateway_core
)

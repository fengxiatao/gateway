#include "gateway/test/test_framework.hpp"
#include <sstream>
#include "gateway/core/gateway_error.hpp"

using namespace gateway;
using namespace gateway::test;

// ============================================================================
// ErrorCode 测试
// ============================================================================

TEST(ErrorCodeTest, ToString) {
    EXPECT_STREQ(error_code_to_string(ErrorCode::TemplateParseError), "TemplateParseError");
    EXPECT_STREQ(error_code_to_string(ErrorCode::TemplateValidationError), "TemplateValidationError");
    EXPECT_STREQ(error_code_to_string(ErrorCode::ProtocolError), "ProtocolError");
    EXPECT_STREQ(error_code_to_string(ErrorCode::DeviceOffline), "DeviceOffline");
    EXPECT_STREQ(error_code_to_string(ErrorCode::CloudPlatformError), "CloudPlatformError");
    EXPECT_STREQ(error_code_to_string(ErrorCode::DataParseError), "DataParseError");
    EXPECT_STREQ(error_code_to_string(ErrorCode::IoError), "IoError");
    EXPECT_STREQ(error_code_to_string(ErrorCode::ConfigError), "ConfigError");
    EXPECT_STREQ(error_code_to_string(ErrorCode::TimeoutError), "TimeoutError");
    EXPECT_STREQ(error_code_to_string(ErrorCode::AuthenticationError), "AuthenticationError");
    EXPECT_STREQ(error_code_to_string(ErrorCode::Unknown), "Unknown");
}

// ============================================================================
// GatewayError 工厂方法测试
// ============================================================================

TEST(GatewayErrorTest, TemplateParseError) {
    auto error = GatewayError::templateParseError("Invalid JSON", "line 10, column 5");
    
    EXPECT_EQ(error.code(), ErrorCode::TemplateParseError);
    EXPECT_EQ(error.message(), std::string("Invalid JSON"));
    EXPECT_TRUE(error.has_location());
    EXPECT_EQ(error.location().value(), std::string("line 10, column 5"));
}

TEST(GatewayErrorTest, TemplateParseErrorWithoutLocation) {
    auto error = GatewayError::templateParseError("Invalid JSON");
    
    EXPECT_EQ(error.code(), ErrorCode::TemplateParseError);
    EXPECT_EQ(error.message(), std::string("Invalid JSON"));
    EXPECT_FALSE(error.has_location());
}

TEST(GatewayErrorTest, TemplateValidationError) {
    auto error = GatewayError::templateValidationError("Missing required field 'id'", "/data_points/0");
    
    EXPECT_EQ(error.code(), ErrorCode::TemplateValidationError);
    EXPECT_EQ(error.message(), std::string("Missing required field 'id'"));
    EXPECT_TRUE(error.has_location());
    EXPECT_EQ(error.location().value(), std::string("/data_points/0"));
}

TEST(GatewayErrorTest, ProtocolError) {
    auto error = GatewayError::protocolError("ModbusRTU", "Connection timeout");
    
    EXPECT_EQ(error.code(), ErrorCode::ProtocolError);
    EXPECT_EQ(error.message(), std::string("ModbusRTU: Connection timeout"));
    EXPECT_FALSE(error.has_location());
}

TEST(GatewayErrorTest, DeviceOffline) {
    auto error = GatewayError::deviceOffline("device_001");
    
    EXPECT_EQ(error.code(), ErrorCode::DeviceOffline);
    EXPECT_EQ(error.message(), std::string("Device offline: device_001"));
}

TEST(GatewayErrorTest, CloudPlatformError) {
    auto error = GatewayError::cloudPlatformError("Tuya", "API rate limit exceeded");
    
    EXPECT_EQ(error.code(), ErrorCode::CloudPlatformError);
    EXPECT_EQ(error.message(), std::string("Tuya: API rate limit exceeded"));
}

TEST(GatewayErrorTest, DataParseError) {
    auto error = GatewayError::dataParseError("Invalid float value", "register 0x0010");
    
    EXPECT_EQ(error.code(), ErrorCode::DataParseError);
    EXPECT_EQ(error.message(), std::string("Invalid float value"));
    EXPECT_TRUE(error.has_location());
    EXPECT_EQ(error.location().value(), std::string("register 0x0010"));
}

TEST(GatewayErrorTest, IoError) {
    auto error = GatewayError::ioError("Failed to open /dev/ttyS7");
    
    EXPECT_EQ(error.code(), ErrorCode::IoError);
    EXPECT_EQ(error.message(), std::string("Failed to open /dev/ttyS7"));
}

TEST(GatewayErrorTest, ConfigError) {
    auto error = GatewayError::configError("Invalid baud rate: 0");
    
    EXPECT_EQ(error.code(), ErrorCode::ConfigError);
    EXPECT_EQ(error.message(), std::string("Invalid baud rate: 0"));
}

TEST(GatewayErrorTest, TimeoutError) {
    auto error = GatewayError::timeoutError("Read operation timed out after 5000ms");
    
    EXPECT_EQ(error.code(), ErrorCode::TimeoutError);
    EXPECT_EQ(error.message(), std::string("Read operation timed out after 5000ms"));
}

TEST(GatewayErrorTest, AuthenticationError) {
    auto error = GatewayError::authenticationError("Invalid credentials");
    
    EXPECT_EQ(error.code(), ErrorCode::AuthenticationError);
    EXPECT_EQ(error.message(), std::string("Invalid credentials"));
}

// ============================================================================
// GatewayError 格式化输出测试
// ============================================================================

TEST(GatewayErrorTest, ToStringWithLocation) {
    auto error = GatewayError::templateParseError("Invalid JSON", "line 10");
    
    std::string str = error.to_string();
    EXPECT_EQ(str, std::string("[TemplateParseError] Invalid JSON at line 10"));
}

TEST(GatewayErrorTest, ToStringWithoutLocation) {
    auto error = GatewayError::ioError("File not found");
    
    std::string str = error.to_string();
    EXPECT_EQ(str, std::string("[IoError] File not found"));
}

TEST(GatewayErrorTest, StreamOutput) {
    auto error = GatewayError::configError("Bad config");
    
    std::ostringstream oss;
    oss << error;
    EXPECT_EQ(oss.str(), std::string("[ConfigError] Bad config"));
}

// ============================================================================
// GatewayError 比较操作符测试
// ============================================================================

TEST(GatewayErrorTest, Equality) {
    auto error1 = GatewayError::configError("test");
    auto error2 = GatewayError::configError("test");
    
    EXPECT_TRUE(error1 == error2);
}

TEST(GatewayErrorTest, InequalityByCode) {
    auto error1 = GatewayError::configError("test");
    auto error2 = GatewayError::ioError("test");
    
    EXPECT_TRUE(error1 != error2);
}

TEST(GatewayErrorTest, InequalityByMessage) {
    auto error1 = GatewayError::configError("test1");
    auto error2 = GatewayError::configError("test2");
    
    EXPECT_TRUE(error1 != error2);
}

TEST(GatewayErrorTest, InequalityByLocation) {
    auto error1 = GatewayError::templateParseError("test", "loc1");
    auto error2 = GatewayError::templateParseError("test", "loc2");
    
    EXPECT_TRUE(error1 != error2);
}

// ============================================================================
// GatewayError 直接构造测试
// ============================================================================

TEST(GatewayErrorTest, DirectConstruction) {
    GatewayError error(ErrorCode::Unknown, "Unknown error occurred");
    
    EXPECT_EQ(error.code(), ErrorCode::Unknown);
    EXPECT_EQ(error.message(), std::string("Unknown error occurred"));
    EXPECT_FALSE(error.has_location());
}

TEST(GatewayErrorTest, DirectConstructionWithLocation) {
    GatewayError error(ErrorCode::DataParseError, "Parse failed", "byte 42");
    
    EXPECT_EQ(error.code(), ErrorCode::DataParseError);
    EXPECT_EQ(error.message(), std::string("Parse failed"));
    EXPECT_TRUE(error.has_location());
    EXPECT_EQ(error.location().value(), std::string("byte 42"));
}

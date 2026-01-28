#include "gateway/test/test_framework.hpp"
#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"

using namespace gateway;
using namespace gateway::test;

// 使用 GatewayError 作为错误类型的 Result 别名
template<typename T>
using GatewayResult = Result<T, GatewayError>;

// ============================================================================
// Result<T, E> 成功场景测试
// ============================================================================

TEST(ResultTest, OkCreation) {
    auto result = GatewayResult<int>::ok(42);
    
    EXPECT_TRUE(result.is_ok());
    EXPECT_FALSE(result.is_err());
    EXPECT_TRUE(static_cast<bool>(result));
    EXPECT_EQ(result.value(), 42);
}

TEST(ResultTest, OkWithString) {
    auto result = GatewayResult<std::string>::ok("hello");
    
    EXPECT_TRUE(result.is_ok());
    EXPECT_EQ(result.value(), std::string("hello"));
}

TEST(ResultTest, OkValueOr) {
    auto result = GatewayResult<int>::ok(42);
    
    EXPECT_EQ(result.value_or(0), 42);
}

// ============================================================================
// Result<T, E> 失败场景测试
// ============================================================================

TEST(ResultTest, ErrCreation) {
    auto result = GatewayResult<int>::err(
        GatewayError::configError("test error"));
    
    EXPECT_FALSE(result.is_ok());
    EXPECT_TRUE(result.is_err());
    EXPECT_FALSE(static_cast<bool>(result));
    EXPECT_EQ(result.error().code(), ErrorCode::ConfigError);
    EXPECT_EQ(result.error().message(), std::string("test error"));
}

TEST(ResultTest, ErrValueOr) {
    auto result = GatewayResult<int>::err(
        GatewayError::configError("test error"));
    
    EXPECT_EQ(result.value_or(100), 100);
}

TEST(ResultTest, ErrValueThrows) {
    auto result = GatewayResult<int>::err(
        GatewayError::configError("test error"));
    
    EXPECT_THROW(result.value(), std::runtime_error);
}

TEST(ResultTest, OkErrorThrows) {
    auto result = GatewayResult<int>::ok(42);
    
    EXPECT_THROW(result.error(), std::runtime_error);
}

// ============================================================================
// Result<T, E> map 操作测试
// ============================================================================

TEST(ResultTest, MapOnOk) {
    auto result = GatewayResult<int>::ok(21);
    auto mapped = result.map([](int x) { return x * 2; });
    
    EXPECT_TRUE(mapped.is_ok());
    EXPECT_EQ(mapped.value(), 42);
}

TEST(ResultTest, MapOnErr) {
    auto result = GatewayResult<int>::err(
        GatewayError::configError("test error"));
    auto mapped = result.map([](int x) { return x * 2; });
    
    EXPECT_TRUE(mapped.is_err());
    EXPECT_EQ(mapped.error().message(), std::string("test error"));
}

TEST(ResultTest, MapTypeConversion) {
    auto result = GatewayResult<int>::ok(42);
    auto mapped = result.map([](int x) { return std::to_string(x); });
    
    EXPECT_TRUE(mapped.is_ok());
    EXPECT_EQ(mapped.value(), std::string("42"));
}

// ============================================================================
// Result<T, E> and_then 操作测试
// ============================================================================

TEST(ResultTest, AndThenOnOk) {
    auto result = GatewayResult<int>::ok(21);
    auto chained = result.and_then([](int x) {
        return GatewayResult<int>::ok(x * 2);
    });
    
    EXPECT_TRUE(chained.is_ok());
    EXPECT_EQ(chained.value(), 42);
}

TEST(ResultTest, AndThenOnErr) {
    auto result = GatewayResult<int>::err(
        GatewayError::configError("first error"));
    auto chained = result.and_then([](int x) {
        return GatewayResult<int>::ok(x * 2);
    });
    
    EXPECT_TRUE(chained.is_err());
    EXPECT_EQ(chained.error().message(), std::string("first error"));
}

TEST(ResultTest, AndThenChainedFailure) {
    auto result = GatewayResult<int>::ok(21);
    auto chained = result.and_then([](int) {
        return GatewayResult<int>::err(
            GatewayError::configError("chained error"));
    });
    
    EXPECT_TRUE(chained.is_err());
    EXPECT_EQ(chained.error().message(), std::string("chained error"));
}

// ============================================================================
// Result<void, E> 测试
// ============================================================================

TEST(ResultVoidTest, OkCreation) {
    auto result = Result<void, GatewayError>::ok();
    
    EXPECT_TRUE(result.is_ok());
    EXPECT_FALSE(result.is_err());
    EXPECT_TRUE(static_cast<bool>(result));
}

TEST(ResultVoidTest, ErrCreation) {
    auto result = Result<void, GatewayError>::err(
        GatewayError::ioError("io failed"));
    
    EXPECT_FALSE(result.is_ok());
    EXPECT_TRUE(result.is_err());
    EXPECT_EQ(result.error().code(), ErrorCode::IoError);
}

TEST(ResultVoidTest, ValueOnOk) {
    auto result = Result<void, GatewayError>::ok();
    
    EXPECT_NO_THROW(result.value());
}

TEST(ResultVoidTest, ValueOnErrThrows) {
    auto result = Result<void, GatewayError>::err(
        GatewayError::ioError("io failed"));
    
    EXPECT_THROW(result.value(), std::runtime_error);
}

TEST(ResultVoidTest, MapToValue) {
    auto result = Result<void, GatewayError>::ok();
    auto mapped = result.map([]() { return 42; });
    
    EXPECT_TRUE(mapped.is_ok());
    EXPECT_EQ(mapped.value(), 42);
}

// ============================================================================
// 移动语义测试
// ============================================================================

TEST(ResultTest, MoveValue) {
    auto result = GatewayResult<std::string>::ok("hello");
    std::string moved = std::move(result).value();
    
    EXPECT_EQ(moved, std::string("hello"));
}

TEST(ResultTest, MoveError) {
    auto result = GatewayResult<int>::err(
        GatewayError::configError("test error"));
    GatewayError moved = std::move(result).error();
    
    EXPECT_EQ(moved.message(), std::string("test error"));
}

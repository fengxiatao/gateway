#pragma once

#include <iostream>
#include <string>
#include <vector>
#include <functional>
#include <sstream>
#include <cmath>

namespace gateway {
namespace test {

/**
 * @brief 简单的测试框架
 * 
 * 提供类似 Google Test 的基本功能
 */

struct TestResult {
    std::string name;
    bool passed;
    std::string message;
};

class TestRunner {
public:
    static TestRunner& instance() {
        static TestRunner runner;
        return runner;
    }

    void add_test(const std::string& suite, const std::string& name, std::function<void()> test) {
        tests_.push_back({suite + "." + name, test});
    }

    int run() {
        int passed = 0;
        int failed = 0;

        std::cout << "[==========] Running " << tests_.size() << " tests.\n";

        for (const auto& test : tests_) {
            current_test_ = test.name;
            current_failed_ = false;
            
            std::cout << "[ RUN      ] " << test.name << "\n";
            
            try {
                test.func();
            } catch (const std::exception& e) {
                current_failed_ = true;
                std::cout << "Exception: " << e.what() << "\n";
            } catch (...) {
                current_failed_ = true;
                std::cout << "Unknown exception\n";
            }

            if (current_failed_) {
                std::cout << "[  FAILED  ] " << test.name << "\n";
                failed++;
            } else {
                std::cout << "[       OK ] " << test.name << "\n";
                passed++;
            }
        }

        std::cout << "[==========] " << tests_.size() << " tests ran.\n";
        std::cout << "[  PASSED  ] " << passed << " tests.\n";
        if (failed > 0) {
            std::cout << "[  FAILED  ] " << failed << " tests.\n";
        }

        return failed > 0 ? 1 : 0;
    }

    void fail(const std::string& file, int line, const std::string& msg) {
        current_failed_ = true;
        std::cout << file << ":" << line << ": Failure\n" << msg << "\n";
    }

private:
    struct Test {
        std::string name;
        std::function<void()> func;
    };

    std::vector<Test> tests_;
    std::string current_test_;
    bool current_failed_ = false;
};

// 测试注册宏
#define TEST(suite, name) \
    void suite##_##name##_impl(); \
    namespace { \
        struct suite##_##name##_registrar { \
            suite##_##name##_registrar() { \
                gateway::test::TestRunner::instance().add_test(#suite, #name, suite##_##name##_impl); \
            } \
        } suite##_##name##_instance; \
    } \
    void suite##_##name##_impl()

// 断言宏
#define EXPECT_TRUE(expr) \
    do { \
        if (!(expr)) { \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, \
                "Expected: " #expr " to be true"); \
        } \
    } while(0)

#define EXPECT_FALSE(expr) \
    do { \
        if (expr) { \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, \
                "Expected: " #expr " to be false"); \
        } \
    } while(0)

#define EXPECT_EQ(a, b) \
    do { \
        auto _a = (a); \
        auto _b = (b); \
        if (!(_a == _b)) { \
            std::ostringstream oss; \
            oss << "Expected: " #a " == " #b "\n  Actual: " << _a << " vs " << _b; \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, oss.str()); \
        } \
    } while(0)

#define EXPECT_NE(a, b) \
    do { \
        auto _a = (a); \
        auto _b = (b); \
        if (_a == _b) { \
            std::ostringstream oss; \
            oss << "Expected: " #a " != " #b "\n  Actual: both are " << _a; \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, oss.str()); \
        } \
    } while(0)

#define EXPECT_STREQ(a, b) \
    do { \
        const char* _a = (a); \
        const char* _b = (b); \
        if (std::string(_a) != std::string(_b)) { \
            std::ostringstream oss; \
            oss << "Expected: " #a " == " #b "\n  Actual: \"" << _a << "\" vs \"" << _b << "\""; \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, oss.str()); \
        } \
    } while(0)

#define EXPECT_THROW(expr, exception_type) \
    do { \
        bool caught = false; \
        try { \
            expr; \
        } catch (const exception_type&) { \
            caught = true; \
        } catch (...) { \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, \
                "Expected: " #expr " throws " #exception_type "\n  Actual: different exception thrown"); \
        } \
        if (!caught) { \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, \
                "Expected: " #expr " throws " #exception_type "\n  Actual: no exception thrown"); \
        } \
    } while(0)

#define EXPECT_NO_THROW(expr) \
    do { \
        try { \
            expr; \
        } catch (const std::exception& e) { \
            std::ostringstream oss; \
            oss << "Expected: " #expr " does not throw\n  Actual: threw " << e.what(); \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, oss.str()); \
        } catch (...) { \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, \
                "Expected: " #expr " does not throw\n  Actual: threw unknown exception"); \
        } \
    } while(0)

#define EXPECT_DOUBLE_EQ(a, b) \
    do { \
        double _a = (a); \
        double _b = (b); \
        if (std::fabs(_a - _b) > 1e-9) { \
            std::ostringstream oss; \
            oss << "Expected: " #a " == " #b "\n  Actual: " << _a << " vs " << _b; \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, oss.str()); \
        } \
    } while(0)

#define EXPECT_LE(a, b) \
    do { \
        auto _a = (a); \
        auto _b = (b); \
        if (!(_a <= _b)) { \
            std::ostringstream oss; \
            oss << "Expected: " #a " <= " #b "\n  Actual: " << _a << " > " << _b; \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, oss.str()); \
        } \
    } while(0)

#define EXPECT_LT(a, b) \
    do { \
        auto _a = (a); \
        auto _b = (b); \
        if (!(_a < _b)) { \
            std::ostringstream oss; \
            oss << "Expected: " #a " < " #b "\n  Actual: " << _a << " >= " << _b; \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, oss.str()); \
        } \
    } while(0)

#define EXPECT_GE(a, b) \
    do { \
        auto _a = (a); \
        auto _b = (b); \
        if (!(_a >= _b)) { \
            std::ostringstream oss; \
            oss << "Expected: " #a " >= " #b "\n  Actual: " << _a << " < " << _b; \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, oss.str()); \
        } \
    } while(0)

#define EXPECT_GT(a, b) \
    do { \
        auto _a = (a); \
        auto _b = (b); \
        if (!(_a > _b)) { \
            std::ostringstream oss; \
            oss << "Expected: " #a " > " #b "\n  Actual: " << _a << " <= " << _b; \
            gateway::test::TestRunner::instance().fail(__FILE__, __LINE__, oss.str()); \
        } \
    } while(0)

// 主函数宏
#define RUN_ALL_TESTS() gateway::test::TestRunner::instance().run()

} // namespace test
} // namespace gateway

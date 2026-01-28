#pragma once

#include "gateway/model/rules.hpp"
#include "gateway/model/data_point.hpp"
#include "gateway/core/result.hpp"
#include "gateway/core/gateway_error.hpp"

#include <deque>
#include <chrono>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <functional>

namespace gateway {

/**
 * @brief 带时间戳的数据项
 */
struct TimestampedValue {
    double value;
    std::chrono::system_clock::time_point timestamp;
};

/**
 * @brief 滑动窗口数据缓存
 * 用于存储指定时间窗口内的数据点值
 */
class SlidingWindow {
public:
    explicit SlidingWindow(uint32_t windowSizeMs);
    
    // 支持移动构造和移动赋值
    SlidingWindow(SlidingWindow&& other) noexcept;
    SlidingWindow& operator=(SlidingWindow&& other) noexcept;
    
    // 禁用拷贝（因为有 mutex）
    SlidingWindow(const SlidingWindow&) = delete;
    SlidingWindow& operator=(const SlidingWindow&) = delete;
    
    /// 添加数据点
    void add(double value, std::chrono::system_clock::time_point timestamp = 
             std::chrono::system_clock::now());
    
    /// 清理过期数据
    void cleanup();
    
    /// 获取窗口内所有数据
    std::vector<double> getValues() const;
    
    /// 获取窗口内数据数量
    size_t size() const;
    
    /// 检查窗口是否为空
    bool empty() const;
    
    /// 清空窗口
    void clear();
    
    /// 获取窗口大小（毫秒）
    uint32_t windowSizeMs() const { return windowSizeMs_; }

private:
    uint32_t windowSizeMs_;
    std::deque<TimestampedValue> data_;
    mutable std::mutex mutex_;
};

/**
 * @brief 聚合计算结果
 */
struct AggregationResult {
    std::string ruleId;
    std::string targetPointId;
    double value;
    AggregationType type;
    std::chrono::system_clock::time_point timestamp;
    size_t sampleCount;
};

/**
 * @brief 数据聚合器
 * 实现平均值、最大值、最小值、求和、计数等聚合计算
 */
class DataAggregator {
public:
    DataAggregator() = default;
    
    // ========================================================================
    // 静态聚合计算函数
    // ========================================================================
    
    /// 计算平均值
    static Result<double, GatewayError> calculateAverage(const std::vector<double>& values);
    
    /// 计算最大值
    static Result<double, GatewayError> calculateMax(const std::vector<double>& values);
    
    /// 计算最小值
    static Result<double, GatewayError> calculateMin(const std::vector<double>& values);
    
    /// 计算求和
    static Result<double, GatewayError> calculateSum(const std::vector<double>& values);
    
    /// 计算计数
    static Result<double, GatewayError> calculateCount(const std::vector<double>& values);
    
    /// 根据聚合类型计算
    static Result<double, GatewayError> calculate(AggregationType type, const std::vector<double>& values);
    
    // ========================================================================
    // 规则管理
    // ========================================================================
    
    /// 添加聚合规则
    void addRule(const AggregationRule& rule);
    
    /// 移除聚合规则
    void removeRule(const std::string& ruleId);
    
    /// 获取聚合规则
    std::optional<AggregationRule> getRule(const std::string& ruleId) const;
    
    /// 获取所有规则
    std::vector<AggregationRule> getAllRules() const;
    
    // ========================================================================
    // 数据处理
    // ========================================================================
    
    /// 输入数据点值
    void inputValue(const std::string& pointId, double value,
                   std::chrono::system_clock::time_point timestamp = 
                   std::chrono::system_clock::now());
    
    /// 执行所有聚合计算
    std::vector<AggregationResult> executeAll();
    
    /// 执行指定规则的聚合计算
    Result<AggregationResult, GatewayError> execute(const std::string& ruleId);
    
    /// 设置结果回调
    using ResultCallback = std::function<void(const AggregationResult&)>;
    void setResultCallback(ResultCallback callback);

private:
    std::unordered_map<std::string, AggregationRule> rules_;
    std::unordered_map<std::string, SlidingWindow> windows_;  // pointId -> window
    ResultCallback resultCallback_;
    mutable std::mutex mutex_;
    
    SlidingWindow& getOrCreateWindow(const std::string& pointId, uint32_t windowSizeMs);
};

} // namespace gateway

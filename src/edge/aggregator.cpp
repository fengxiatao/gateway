#include "gateway/edge/aggregator.hpp"
#include <algorithm>
#include <numeric>
#include <cmath>
#include <limits>

namespace gateway {

// ============================================================================
// SlidingWindow 实现
// ============================================================================

SlidingWindow::SlidingWindow(uint32_t windowSizeMs)
    : windowSizeMs_(windowSizeMs) {}

SlidingWindow::SlidingWindow(SlidingWindow&& other) noexcept
    : windowSizeMs_(other.windowSizeMs_)
    , data_(std::move(other.data_)) {}

SlidingWindow& SlidingWindow::operator=(SlidingWindow&& other) noexcept {
    if (this != &other) {
        windowSizeMs_ = other.windowSizeMs_;
        data_ = std::move(other.data_);
    }
    return *this;
}

void SlidingWindow::add(double value, std::chrono::system_clock::time_point timestamp) {
    std::lock_guard<std::mutex> lock(mutex_);
    data_.push_back({value, timestamp});
    
    // 清理过期数据
    auto cutoff = timestamp - std::chrono::milliseconds(windowSizeMs_);
    while (!data_.empty() && data_.front().timestamp < cutoff) {
        data_.pop_front();
    }
}

void SlidingWindow::cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);
    auto now = std::chrono::system_clock::now();
    auto cutoff = now - std::chrono::milliseconds(windowSizeMs_);
    
    while (!data_.empty() && data_.front().timestamp < cutoff) {
        data_.pop_front();
    }
}

std::vector<double> SlidingWindow::getValues() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<double> values;
    values.reserve(data_.size());
    
    auto now = std::chrono::system_clock::now();
    auto cutoff = now - std::chrono::milliseconds(windowSizeMs_);
    
    for (const auto& item : data_) {
        if (item.timestamp >= cutoff) {
            values.push_back(item.value);
        }
    }
    return values;
}

size_t SlidingWindow::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.size();
}

bool SlidingWindow::empty() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.empty();
}

void SlidingWindow::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    data_.clear();
}

// ============================================================================
// DataAggregator 静态计算函数
// ============================================================================

Result<double, GatewayError> DataAggregator::calculateAverage(const std::vector<double>& values) {
    if (values.empty()) {
        return Result<double, GatewayError>::err(GatewayError::dataParseError(
            "Cannot calculate average of empty dataset", ""));
    }
    
    double sum = std::accumulate(values.begin(), values.end(), 0.0);
    return Result<double, GatewayError>::ok(sum / static_cast<double>(values.size()));
}

Result<double, GatewayError> DataAggregator::calculateMax(const std::vector<double>& values) {
    if (values.empty()) {
        return Result<double, GatewayError>::err(GatewayError::dataParseError(
            "Cannot calculate max of empty dataset", ""));
    }
    
    return Result<double, GatewayError>::ok(*std::max_element(values.begin(), values.end()));
}

Result<double, GatewayError> DataAggregator::calculateMin(const std::vector<double>& values) {
    if (values.empty()) {
        return Result<double, GatewayError>::err(GatewayError::dataParseError(
            "Cannot calculate min of empty dataset", ""));
    }
    
    return Result<double, GatewayError>::ok(*std::min_element(values.begin(), values.end()));
}

Result<double, GatewayError> DataAggregator::calculateSum(const std::vector<double>& values) {
    if (values.empty()) {
        return Result<double, GatewayError>::ok(0.0);
    }
    
    return Result<double, GatewayError>::ok(std::accumulate(values.begin(), values.end(), 0.0));
}

Result<double, GatewayError> DataAggregator::calculateCount(const std::vector<double>& values) {
    return Result<double, GatewayError>::ok(static_cast<double>(values.size()));
}

Result<double, GatewayError> DataAggregator::calculate(AggregationType type, const std::vector<double>& values) {
    switch (type) {
        case AggregationType::Average:
            return calculateAverage(values);
        case AggregationType::Max:
            return calculateMax(values);
        case AggregationType::Min:
            return calculateMin(values);
        case AggregationType::Sum:
            return calculateSum(values);
        case AggregationType::Count:
            return calculateCount(values);
        default:
            return Result<double, GatewayError>::err(GatewayError::configError(
                "Unknown aggregation type"));
    }
}

// ============================================================================
// DataAggregator 规则管理
// ============================================================================

void DataAggregator::addRule(const AggregationRule& rule) {
    std::lock_guard<std::mutex> lock(mutex_);
    rules_[rule.id] = rule;
    
    // 为源数据点创建滑动窗口
    getOrCreateWindow(rule.sourcePointId, rule.windowSizeMs);
}

void DataAggregator::removeRule(const std::string& ruleId) {
    std::lock_guard<std::mutex> lock(mutex_);
    rules_.erase(ruleId);
}

std::optional<AggregationRule> DataAggregator::getRule(const std::string& ruleId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = rules_.find(ruleId);
    if (it != rules_.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::vector<AggregationRule> DataAggregator::getAllRules() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<AggregationRule> result;
    result.reserve(rules_.size());
    for (const auto& [id, rule] : rules_) {
        result.push_back(rule);
    }
    return result;
}

// ============================================================================
// DataAggregator 数据处理
// ============================================================================

SlidingWindow& DataAggregator::getOrCreateWindow(const std::string& pointId, uint32_t windowSizeMs) {
    auto it = windows_.find(pointId);
    if (it == windows_.end()) {
        auto [newIt, inserted] = windows_.emplace(
            std::piecewise_construct,
            std::forward_as_tuple(pointId),
            std::forward_as_tuple(windowSizeMs)
        );
        return newIt->second;
    }
    return it->second;
}

void DataAggregator::inputValue(const std::string& pointId, double value,
                                std::chrono::system_clock::time_point timestamp) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    // 查找使用此数据点的所有规则
    for (const auto& [ruleId, rule] : rules_) {
        if (rule.sourcePointId == pointId) {
            auto& window = getOrCreateWindow(pointId, rule.windowSizeMs);
            window.add(value, timestamp);
        }
    }
}

std::vector<AggregationResult> DataAggregator::executeAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<AggregationResult> results;
    
    auto now = std::chrono::system_clock::now();
    
    for (const auto& [ruleId, rule] : rules_) {
        auto it = windows_.find(rule.sourcePointId);
        if (it == windows_.end()) {
            continue;
        }
        
        auto values = it->second.getValues();
        auto calcResult = calculate(rule.type, values);
        
        if (calcResult.is_ok()) {
            AggregationResult result;
            result.ruleId = ruleId;
            result.targetPointId = rule.targetPointId;
            result.value = calcResult.value();
            result.type = rule.type;
            result.timestamp = now;
            result.sampleCount = values.size();
            
            results.push_back(result);
            
            if (resultCallback_) {
                resultCallback_(result);
            }
        }
    }
    
    return results;
}

Result<AggregationResult, GatewayError> DataAggregator::execute(const std::string& ruleId) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto ruleIt = rules_.find(ruleId);
    if (ruleIt == rules_.end()) {
        return Result<AggregationResult, GatewayError>::err(GatewayError::configError(
            "Aggregation rule not found: " + ruleId));
    }
    
    const auto& rule = ruleIt->second;
    auto windowIt = windows_.find(rule.sourcePointId);
    if (windowIt == windows_.end()) {
        return Result<AggregationResult, GatewayError>::err(GatewayError::dataParseError(
            "No data available for point: " + rule.sourcePointId, ""));
    }
    
    auto values = windowIt->second.getValues();
    auto calcResult = calculate(rule.type, values);
    
    if (!calcResult.is_ok()) {
        return Result<AggregationResult, GatewayError>::err(calcResult.error());
    }
    
    AggregationResult result;
    result.ruleId = ruleId;
    result.targetPointId = rule.targetPointId;
    result.value = calcResult.value();
    result.type = rule.type;
    result.timestamp = std::chrono::system_clock::now();
    result.sampleCount = values.size();
    
    if (resultCallback_) {
        resultCallback_(result);
    }
    
    return Result<AggregationResult, GatewayError>::ok(result);
}

void DataAggregator::setResultCallback(ResultCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    resultCallback_ = std::move(callback);
}

} // namespace gateway

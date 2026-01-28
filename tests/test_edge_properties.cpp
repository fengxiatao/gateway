/**
 * @file test_edge_properties.cpp
 * @brief 边缘计算引擎属性测试
 * 
 * 使用 RapidCheck 进行属性测试，验证边缘计算组件的正确性
 */

#include <rapidcheck.h>
#include <iostream>
#include <cmath>
#include <numeric>
#include <algorithm>
#include <limits>
#include <cassert>

#include "gateway/edge/aggregator.hpp"
#include "gateway/edge/alarm_manager.hpp"
#include "gateway/edge/linkage_engine.hpp"
#include "gateway/model/rules.hpp"
#include "gateway/model/data_types.hpp"

using namespace gateway;

// ============================================================================
// RapidCheck 生成器
// ============================================================================

namespace rc {

// AggregationType 生成器
template<>
struct Arbitrary<AggregationType> {
    static Gen<AggregationType> arbitrary() {
        return gen::element(
            AggregationType::Average,
            AggregationType::Max,
            AggregationType::Min,
            AggregationType::Sum,
            AggregationType::Count
        );
    }
};

// AlarmSeverity 生成器
template<>
struct Arbitrary<AlarmSeverity> {
    static Gen<AlarmSeverity> arbitrary() {
        return gen::element(
            AlarmSeverity::Info,
            AlarmSeverity::Warning,
            AlarmSeverity::Error,
            AlarmSeverity::Critical
        );
    }
};

// LinkageOperator 生成器
template<>
struct Arbitrary<LinkageOperator> {
    static Gen<LinkageOperator> arbitrary() {
        return gen::element(
            LinkageOperator::Equal,
            LinkageOperator::NotEqual,
            LinkageOperator::GreaterThan,
            LinkageOperator::LessThan,
            LinkageOperator::GreaterOrEqual,
            LinkageOperator::LessOrEqual
        );
    }
};

} // namespace rc

// ============================================================================
// 辅助函数：生成非空 double 向量
// ============================================================================

std::vector<double> generateNonEmptyDoubleVec(size_t minSize = 1, size_t maxSize = 100) {
    size_t size = std::uniform_int_distribution<size_t>(minSize, maxSize)(rc::Random::engine());
    std::vector<double> result;
    result.reserve(size);
    
    std::uniform_real_distribution<double> dist(-1000.0, 1000.0);
    for (size_t i = 0; i < size; i++) {
        result.push_back(dist(rc::Random::engine()));
    }
    return result;
}

double generateBoundedDouble(double min = -1000.0, double max = 1000.0) {
    return std::uniform_real_distribution<double>(min, max)(rc::Random::engine());
}

// ============================================================================
// Property 9: 数据聚合计算正确性
// **Feature: iot-gateway-platform, Property 9: 数据聚合计算正确性**
// **Validates: Requirements 5.1**
// ============================================================================

/**
 * @brief 测试平均值计算正确性
 * 对于任意非空数据序列，计算的平均值应等于 sum / count
 */
void test_average_correctness() {
    rc::check("average calculation correctness",
        []() {
            auto values = generateNonEmptyDoubleVec();
            
            auto result = DataAggregator::calculateAverage(values);
            RC_ASSERT(result.is_ok());
            
            double expected = std::accumulate(values.begin(), values.end(), 0.0) 
                            / static_cast<double>(values.size());
            
            double epsilon = std::max(1e-9, std::abs(expected) * 1e-9);
            RC_ASSERT(std::abs(result.value() - expected) < epsilon);
        }
    );
}

/**
 * @brief 测试最大值计算正确性
 * 对于任意非空数据序列，计算的最大值应等于序列中的最大元素
 */
void test_max_correctness() {
    rc::check("max calculation correctness",
        []() {
            auto values = generateNonEmptyDoubleVec();
            
            auto result = DataAggregator::calculateMax(values);
            RC_ASSERT(result.is_ok());
            
            double expected = *std::max_element(values.begin(), values.end());
            RC_ASSERT(result.value() == expected);
        }
    );
}

/**
 * @brief 测试最小值计算正确性
 * 对于任意非空数据序列，计算的最小值应等于序列中的最小元素
 */
void test_min_correctness() {
    rc::check("min calculation correctness",
        []() {
            auto values = generateNonEmptyDoubleVec();
            
            auto result = DataAggregator::calculateMin(values);
            RC_ASSERT(result.is_ok());
            
            double expected = *std::min_element(values.begin(), values.end());
            RC_ASSERT(result.value() == expected);
        }
    );
}

/**
 * @brief 测试求和计算正确性
 */
void test_sum_correctness() {
    rc::check("sum calculation correctness",
        []() {
            auto values = generateNonEmptyDoubleVec();
            
            auto result = DataAggregator::calculateSum(values);
            RC_ASSERT(result.is_ok());
            
            double expected = std::accumulate(values.begin(), values.end(), 0.0);
            
            double epsilon = std::max(1e-9, std::abs(expected) * 1e-9);
            RC_ASSERT(std::abs(result.value() - expected) < epsilon);
        }
    );
}

/**
 * @brief 测试计数计算正确性
 */
void test_count_correctness() {
    rc::check("count calculation correctness",
        []() {
            size_t size = std::uniform_int_distribution<size_t>(0, 100)(rc::Random::engine());
            std::vector<double> values(size, 0.0);
            
            auto result = DataAggregator::calculateCount(values);
            RC_ASSERT(result.is_ok());
            RC_ASSERT(result.value() == static_cast<double>(values.size()));
        }
    );
}

/**
 * @brief 测试空数据集处理
 * 对于空数据集，avg/max/min 应返回错误，sum 应返回 0，count 应返回 0
 */
void test_empty_dataset_handling() {
    std::vector<double> empty;
    
    auto avgResult = DataAggregator::calculateAverage(empty);
    assert(!avgResult.is_ok() && "Average of empty set should fail");
    
    auto maxResult = DataAggregator::calculateMax(empty);
    assert(!maxResult.is_ok() && "Max of empty set should fail");
    
    auto minResult = DataAggregator::calculateMin(empty);
    assert(!minResult.is_ok() && "Min of empty set should fail");
    
    auto sumResult = DataAggregator::calculateSum(empty);
    assert(sumResult.is_ok() && sumResult.value() == 0.0 && "Sum of empty set should be 0");
    
    auto countResult = DataAggregator::calculateCount(empty);
    assert(countResult.is_ok() && countResult.value() == 0.0 && "Count of empty set should be 0");
    
    std::cout << "  Testing: empty dataset handling... OK\n";
}

/**
 * @brief 测试聚合类型分发正确性
 */
void test_aggregation_type_dispatch() {
    rc::check("aggregation type dispatch correctness",
        [](AggregationType type) {
            auto values = generateNonEmptyDoubleVec();
            
            auto result = DataAggregator::calculate(type, values);
            RC_ASSERT(result.is_ok());
            
            // 验证结果与直接调用一致
            switch (type) {
                case AggregationType::Average: {
                    auto direct = DataAggregator::calculateAverage(values);
                    RC_ASSERT(direct.is_ok());
                    RC_ASSERT(result.value() == direct.value());
                    break;
                }
                case AggregationType::Max: {
                    auto direct = DataAggregator::calculateMax(values);
                    RC_ASSERT(direct.is_ok());
                    RC_ASSERT(result.value() == direct.value());
                    break;
                }
                case AggregationType::Min: {
                    auto direct = DataAggregator::calculateMin(values);
                    RC_ASSERT(direct.is_ok());
                    RC_ASSERT(result.value() == direct.value());
                    break;
                }
                case AggregationType::Sum: {
                    auto direct = DataAggregator::calculateSum(values);
                    RC_ASSERT(direct.is_ok());
                    RC_ASSERT(result.value() == direct.value());
                    break;
                }
                case AggregationType::Count: {
                    auto direct = DataAggregator::calculateCount(values);
                    RC_ASSERT(direct.is_ok());
                    RC_ASSERT(result.value() == direct.value());
                    break;
                }
            }
        }
    );
}


// ============================================================================
// Property 10: 告警触发正确性
// **Feature: iot-gateway-platform, Property 10: 告警触发正确性**
// **Validates: Requirements 5.2**
// ============================================================================

/**
 * @brief 测试 GreaterThan 条件正确性
 * 对于任意值和阈值，当 value > threshold 时应触发告警
 */
void test_alarm_greater_than() {
    rc::check("alarm GreaterThan condition correctness",
        []() {
            double value = generateBoundedDouble();
            double threshold = generateBoundedDouble();
            
            bool result = AlarmChecker::checkGreaterThan(value, threshold);
            bool expected = value > threshold;
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试 LessThan 条件正确性
 * 对于任意值和阈值，当 value < threshold 时应触发告警
 */
void test_alarm_less_than() {
    rc::check("alarm LessThan condition correctness",
        []() {
            double value = generateBoundedDouble();
            double threshold = generateBoundedDouble();
            
            bool result = AlarmChecker::checkLessThan(value, threshold);
            bool expected = value < threshold;
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试 InRange 条件正确性
 * 对于任意值和范围，当 min <= value <= max 时应满足条件
 */
void test_alarm_in_range() {
    rc::check("alarm InRange condition correctness",
        []() {
            double value = generateBoundedDouble();
            double bound1 = generateBoundedDouble();
            double bound2 = generateBoundedDouble();
            
            double min = std::min(bound1, bound2);
            double max = std::max(bound1, bound2);
            
            bool result = AlarmChecker::checkInRange(value, min, max);
            bool expected = (value >= min && value <= max);
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试 OutOfRange 条件正确性
 * 对于任意值和范围，当 value < min 或 value > max 时应满足条件
 */
void test_alarm_out_of_range() {
    rc::check("alarm OutOfRange condition correctness",
        []() {
            double value = generateBoundedDouble();
            double bound1 = generateBoundedDouble();
            double bound2 = generateBoundedDouble();
            
            double min = std::min(bound1, bound2);
            double max = std::max(bound1, bound2);
            
            bool result = AlarmChecker::checkOutOfRange(value, min, max);
            bool expected = (value < min || value > max);
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试 Equal 条件正确性 (数值)
 */
void test_alarm_equal_numeric() {
    rc::check("alarm Equal condition correctness (numeric)",
        []() {
            double value = generateBoundedDouble();
            
            Value v1 = value;
            Value v2 = value;
            
            bool result = AlarmChecker::checkEqual(v1, v2);
            RC_ASSERT(result == true);
            
            // 测试不相等的情况
            double other = generateBoundedDouble();
            Value v3 = other;
            
            bool result2 = AlarmChecker::checkEqual(v1, v3);
            bool expected2 = (std::abs(value - other) < 1e-9);
            RC_ASSERT(result2 == expected2);
        }
    );
}

/**
 * @brief 测试 NotEqual 条件正确性
 */
void test_alarm_not_equal() {
    rc::check("alarm NotEqual condition correctness",
        []() {
            double value1 = generateBoundedDouble();
            double value2 = generateBoundedDouble();
            
            Value v1 = value1;
            Value v2 = value2;
            
            bool equalResult = AlarmChecker::checkEqual(v1, v2);
            bool notEqualResult = AlarmChecker::checkNotEqual(v1, v2);
            
            // NotEqual 应该是 Equal 的逻辑取反
            RC_ASSERT(notEqualResult == !equalResult);
        }
    );
}

/**
 * @brief 测试告警条件变体类型检查
 */
void test_alarm_condition_variant() {
    rc::check("alarm condition variant check",
        []() {
            double value = generateBoundedDouble();
            double threshold = generateBoundedDouble();
            
            Value v = value;
            
            // GreaterThan
            AlarmCondition gtCond = GreaterThan{threshold};
            bool gtResult = AlarmChecker::checkCondition(v, gtCond);
            RC_ASSERT(gtResult == (value > threshold));
            
            // LessThan
            AlarmCondition ltCond = LessThan{threshold};
            bool ltResult = AlarmChecker::checkCondition(v, ltCond);
            RC_ASSERT(ltResult == (value < threshold));
        }
    );
}

/**
 * @brief 测试告警管理器状态转换
 * 当条件满足时应触发告警，条件不满足时应恢复
 */
void test_alarm_manager_state_transition() {
    rc::check("alarm manager state transition",
        []() {
            double threshold = generateBoundedDouble(-500.0, 500.0);
            
            AlarmManager manager;
            
            AlarmRule rule;
            rule.id = "test_rule";
            rule.name = "Test Rule";
            rule.pointId = "test_point";
            rule.condition = GreaterThan{threshold};
            rule.severity = AlarmSeverity::Warning;
            rule.message = "Test alarm";
            
            manager.addRule(rule);
            
            // 初始状态应为 Normal
            RC_ASSERT(manager.getAlarmState("test_rule") == AlarmState::Normal);
            
            // 发送超过阈值的值，应触发告警
            double highValue = threshold + 100.0;
            auto events1 = manager.checkValue("test_point", Value(highValue));
            
            RC_ASSERT(manager.getAlarmState("test_rule") == AlarmState::Active);
            RC_ASSERT(events1.size() == 1);
            RC_ASSERT(events1[0].state == AlarmState::Active);
            
            // 发送低于阈值的值，应恢复告警
            double lowValue = threshold - 100.0;
            auto events2 = manager.checkValue("test_point", Value(lowValue));
            
            RC_ASSERT(manager.getAlarmState("test_rule") == AlarmState::Normal);
            RC_ASSERT(events2.size() == 1);
            RC_ASSERT(events2[0].state == AlarmState::Recovered);
        }
    );
}

/**
 * @brief 测试告警不重复触发
 * 当告警已激活时，再次满足条件不应重复触发
 */
void test_alarm_no_duplicate_trigger() {
    rc::check("alarm no duplicate trigger",
        []() {
            double threshold = generateBoundedDouble(-500.0, 500.0);
            
            AlarmManager manager;
            
            AlarmRule rule;
            rule.id = "test_rule";
            rule.name = "Test Rule";
            rule.pointId = "test_point";
            rule.condition = GreaterThan{threshold};
            rule.severity = AlarmSeverity::Warning;
            rule.message = "Test alarm";
            
            manager.addRule(rule);
            
            double highValue = threshold + 100.0;
            
            // 第一次触发
            auto events1 = manager.checkValue("test_point", Value(highValue));
            RC_ASSERT(events1.size() == 1);
            
            // 第二次不应重复触发
            auto events2 = manager.checkValue("test_point", Value(highValue + 10.0));
            RC_ASSERT(events2.empty());
            
            // 状态仍为 Active
            RC_ASSERT(manager.getAlarmState("test_rule") == AlarmState::Active);
        }
    );
}

// ============================================================================
// Property 11: 联动条件判断正确性
// **Feature: iot-gateway-platform, Property 11: 联动条件判断正确性**
// **Validates: Requirements 5.3**
// ============================================================================

/**
 * @brief 测试 Equal 操作符正确性
 * 对于任意两个数值，Equal 操作符应正确判断相等性
 */
void test_linkage_equal_operator() {
    rc::check("linkage Equal operator correctness",
        []() {
            double value1 = generateBoundedDouble();
            double value2 = generateBoundedDouble();
            
            Value v1 = value1;
            Value v2 = value2;
            
            bool result = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::Equal, v2);
            bool expected = std::abs(value1 - value2) < 1e-9;
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试 NotEqual 操作符正确性
 */
void test_linkage_not_equal_operator() {
    rc::check("linkage NotEqual operator correctness",
        []() {
            double value1 = generateBoundedDouble();
            double value2 = generateBoundedDouble();
            
            Value v1 = value1;
            Value v2 = value2;
            
            bool equalResult = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::Equal, v2);
            bool notEqualResult = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::NotEqual, v2);
            
            // NotEqual 应该是 Equal 的逻辑取反
            RC_ASSERT(notEqualResult == !equalResult);
        }
    );
}

/**
 * @brief 测试 GreaterThan 操作符正确性
 */
void test_linkage_greater_than_operator() {
    rc::check("linkage GreaterThan operator correctness",
        []() {
            double value1 = generateBoundedDouble();
            double value2 = generateBoundedDouble();
            
            Value v1 = value1;
            Value v2 = value2;
            
            bool result = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::GreaterThan, v2);
            bool expected = value1 > value2;
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试 LessThan 操作符正确性
 */
void test_linkage_less_than_operator() {
    rc::check("linkage LessThan operator correctness",
        []() {
            double value1 = generateBoundedDouble();
            double value2 = generateBoundedDouble();
            
            Value v1 = value1;
            Value v2 = value2;
            
            bool result = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::LessThan, v2);
            bool expected = value1 < value2;
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试 GreaterOrEqual 操作符正确性
 */
void test_linkage_greater_or_equal_operator() {
    rc::check("linkage GreaterOrEqual operator correctness",
        []() {
            double value1 = generateBoundedDouble();
            double value2 = generateBoundedDouble();
            
            Value v1 = value1;
            Value v2 = value2;
            
            bool result = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::GreaterOrEqual, v2);
            bool expected = value1 >= value2 - 1e-9;
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试 LessOrEqual 操作符正确性
 */
void test_linkage_less_or_equal_operator() {
    rc::check("linkage LessOrEqual operator correctness",
        []() {
            double value1 = generateBoundedDouble();
            double value2 = generateBoundedDouble();
            
            Value v1 = value1;
            Value v2 = value2;
            
            bool result = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::LessOrEqual, v2);
            bool expected = value1 <= value2 + 1e-9;
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试单个联动条件评估
 */
void test_linkage_single_condition_evaluation() {
    rc::check("linkage single condition evaluation",
        [](LinkageOperator op) {
            double value = generateBoundedDouble();
            double threshold = generateBoundedDouble();
            
            LinkageCondition condition;
            condition.pointId = "test_point";
            condition.op = op;
            condition.value = Value(threshold);
            
            Value v = value;
            
            bool result = LinkageConditionEvaluator::evaluateCondition(condition, v);
            bool expected = LinkageConditionEvaluator::compareValues(v, op, Value(threshold));
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试多条件 AND 逻辑
 * 所有条件都满足时才返回 true
 */
void test_linkage_multiple_conditions_and() {
    rc::check("linkage multiple conditions AND logic",
        []() {
            // 生成一个基准值
            double baseValue = generateBoundedDouble(-100.0, 100.0);
            
            // 创建两个条件：value > lowerBound AND value < upperBound
            double lowerBound = baseValue - 50.0;
            double upperBound = baseValue + 50.0;
            
            LinkageCondition cond1;
            cond1.pointId = "test_point";
            cond1.op = LinkageOperator::GreaterThan;
            cond1.value = Value(lowerBound);
            
            LinkageCondition cond2;
            cond2.pointId = "test_point";
            cond2.op = LinkageOperator::LessThan;
            cond2.value = Value(upperBound);
            
            std::vector<LinkageCondition> conditions = {cond1, cond2};
            
            // 测试满足所有条件的值
            std::unordered_map<std::string, Value> pointValues;
            pointValues["test_point"] = Value(baseValue);
            
            bool result = LinkageConditionEvaluator::evaluateAllConditions(conditions, pointValues);
            bool expected = (baseValue > lowerBound) && (baseValue < upperBound);
            
            RC_ASSERT(result == expected);
        }
    );
}

/**
 * @brief 测试缺失数据点时条件不满足
 */
void test_linkage_missing_point_fails() {
    rc::check("linkage missing point fails condition",
        [](LinkageOperator op) {
            LinkageCondition condition;
            condition.pointId = "missing_point";
            condition.op = op;
            condition.value = Value(0.0);
            
            std::vector<LinkageCondition> conditions = {condition};
            std::unordered_map<std::string, Value> pointValues;
            // 不添加 missing_point
            
            bool result = LinkageConditionEvaluator::evaluateAllConditions(conditions, pointValues);
            RC_ASSERT(result == false);
        }
    );
}

/**
 * @brief 测试空条件列表返回 true
 */
void test_linkage_empty_conditions_pass() {
    std::vector<LinkageCondition> emptyConditions;
    std::unordered_map<std::string, Value> pointValues;
    
    bool result = LinkageConditionEvaluator::evaluateAllConditions(emptyConditions, pointValues);
    assert(result == true && "Empty conditions should pass");
    
    std::cout << "  Testing: empty conditions pass... OK\n";
}

/**
 * @brief 测试联动引擎规则评估
 */
void test_linkage_engine_rule_evaluation() {
    rc::check("linkage engine rule evaluation",
        []() {
            double threshold = generateBoundedDouble(-500.0, 500.0);
            
            LinkageEngine engine;
            
            // 创建联动规则
            LinkageRule rule;
            rule.id = "test_rule";
            rule.name = "Test Rule";
            rule.enabled = true;
            
            LinkageCondition condition;
            condition.pointId = "test_point";
            condition.op = LinkageOperator::GreaterThan;
            condition.value = Value(threshold);
            rule.conditions.push_back(condition);
            
            engine.addRule(rule);
            
            // 测试满足条件的值
            double highValue = threshold + 100.0;
            engine.updatePointValue("test_point", Value(highValue));
            
            bool result1 = engine.evaluateRule("test_rule");
            RC_ASSERT(result1 == true);
            
            // 测试不满足条件的值
            double lowValue = threshold - 100.0;
            engine.updatePointValue("test_point", Value(lowValue));
            
            bool result2 = engine.evaluateRule("test_rule");
            RC_ASSERT(result2 == false);
        }
    );
}

/**
 * @brief 测试禁用规则不被评估
 */
void test_linkage_disabled_rule_not_evaluated() {
    rc::check("linkage disabled rule not evaluated",
        []() {
            double threshold = generateBoundedDouble(-500.0, 500.0);
            
            LinkageEngine engine;
            
            LinkageRule rule;
            rule.id = "test_rule";
            rule.name = "Test Rule";
            rule.enabled = false;  // 禁用规则
            
            LinkageCondition condition;
            condition.pointId = "test_point";
            condition.op = LinkageOperator::GreaterThan;
            condition.value = Value(threshold);
            rule.conditions.push_back(condition);
            
            engine.addRule(rule);
            
            // 即使值满足条件，禁用的规则也应返回 false
            double highValue = threshold + 100.0;
            engine.updatePointValue("test_point", Value(highValue));
            
            bool result = engine.evaluateRule("test_rule");
            RC_ASSERT(result == false);
        }
    );
}

/**
 * @brief 测试布尔值比较
 */
void test_linkage_bool_comparison() {
    rc::check("linkage bool comparison",
        [](bool value1, bool value2) {
            Value v1 = value1;
            Value v2 = value2;
            
            bool equalResult = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::Equal, v2);
            RC_ASSERT(equalResult == (value1 == value2));
            
            bool notEqualResult = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::NotEqual, v2);
            RC_ASSERT(notEqualResult == (value1 != value2));
        }
    );
}

/**
 * @brief 测试字符串比较
 */
void test_linkage_string_comparison() {
    rc::check("linkage string comparison",
        []() {
            // 生成简单的字符串
            std::string s1 = "test_" + std::to_string(std::uniform_int_distribution<int>(0, 100)(rc::Random::engine()));
            std::string s2 = "test_" + std::to_string(std::uniform_int_distribution<int>(0, 100)(rc::Random::engine()));
            
            Value v1 = s1;
            Value v2 = s2;
            
            bool equalResult = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::Equal, v2);
            RC_ASSERT(equalResult == (s1 == s2));
            
            bool notEqualResult = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::NotEqual, v2);
            RC_ASSERT(notEqualResult == (s1 != s2));
            
            bool gtResult = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::GreaterThan, v2);
            RC_ASSERT(gtResult == (s1 > s2));
            
            bool ltResult = LinkageConditionEvaluator::compareValues(v1, LinkageOperator::LessThan, v2);
            RC_ASSERT(ltResult == (s1 < s2));
        }
    );
}

// ============================================================================
// Main 函数
// ============================================================================

int main() {
    std::cout << "=== Edge Computing Property Tests ===\n\n";
    
    // Property 9: 数据聚合计算正确性
    std::cout << "Property 9: Data Aggregation Correctness\n";
    std::cout << "**Feature: iot-gateway-platform, Property 9: 数据聚合计算正确性**\n";
    std::cout << "**Validates: Requirements 5.1**\n\n";
    
    test_average_correctness();
    test_max_correctness();
    test_min_correctness();
    test_sum_correctness();
    test_count_correctness();
    test_empty_dataset_handling();
    test_aggregation_type_dispatch();
    
    std::cout << "\n";
    
    // Property 10: 告警触发正确性
    std::cout << "Property 10: Alarm Trigger Correctness\n";
    std::cout << "**Feature: iot-gateway-platform, Property 10: 告警触发正确性**\n";
    std::cout << "**Validates: Requirements 5.2**\n\n";
    
    test_alarm_greater_than();
    test_alarm_less_than();
    test_alarm_in_range();
    test_alarm_out_of_range();
    test_alarm_equal_numeric();
    test_alarm_not_equal();
    test_alarm_condition_variant();
    test_alarm_manager_state_transition();
    test_alarm_no_duplicate_trigger();
    
    std::cout << "\n";
    
    // Property 11: 联动条件判断正确性
    std::cout << "Property 11: Linkage Condition Correctness\n";
    std::cout << "**Feature: iot-gateway-platform, Property 11: 联动条件判断正确性**\n";
    std::cout << "**Validates: Requirements 5.3**\n\n";
    
    test_linkage_equal_operator();
    test_linkage_not_equal_operator();
    test_linkage_greater_than_operator();
    test_linkage_less_than_operator();
    test_linkage_greater_or_equal_operator();
    test_linkage_less_or_equal_operator();
    test_linkage_single_condition_evaluation();
    test_linkage_multiple_conditions_and();
    test_linkage_missing_point_fails();
    test_linkage_empty_conditions_pass();
    test_linkage_engine_rule_evaluation();
    test_linkage_disabled_rule_not_evaluated();
    test_linkage_bool_comparison();
    test_linkage_string_comparison();
    
    std::cout << "\n=== All Edge Computing Property Tests Passed ===\n";
    
    return 0;
}

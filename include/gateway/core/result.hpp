#pragma once

#include <variant>
#include <utility>
#include <type_traits>
#include <stdexcept>
#include <optional>

namespace gateway {

/**
 * @brief Result<T, E> 模板类，类似 std::expected (C++23)
 * 
 * 用于表示可能成功或失败的操作结果。
 * 成功时包含类型 T 的值，失败时包含类型 E 的错误。
 */
template<typename T, typename E>
class Result {
public:
    using value_type = T;
    using error_type = E;

    // 成功构造
    static Result ok(T value) {
        return Result(std::in_place_index<0>, std::move(value));
    }

    // 失败构造
    static Result err(E error) {
        return Result(std::in_place_index<1>, std::move(error));
    }

    // 检查是否成功
    [[nodiscard]] bool is_ok() const noexcept {
        return data_.index() == 0;
    }

    // 检查是否失败
    [[nodiscard]] bool is_err() const noexcept {
        return data_.index() == 1;
    }

    // 显式布尔转换
    explicit operator bool() const noexcept {
        return is_ok();
    }

    // 获取值（如果失败则抛出异常）
    T& value() & {
        if (is_err()) {
            throw std::runtime_error("Result does not contain a value");
        }
        return std::get<0>(data_);
    }

    const T& value() const& {
        if (is_err()) {
            throw std::runtime_error("Result does not contain a value");
        }
        return std::get<0>(data_);
    }

    T&& value() && {
        if (is_err()) {
            throw std::runtime_error("Result does not contain a value");
        }
        return std::get<0>(std::move(data_));
    }

    // 获取错误（如果成功则抛出异常）
    E& error() & {
        if (is_ok()) {
            throw std::runtime_error("Result does not contain an error");
        }
        return std::get<1>(data_);
    }

    const E& error() const& {
        if (is_ok()) {
            throw std::runtime_error("Result does not contain an error");
        }
        return std::get<1>(data_);
    }

    E&& error() && {
        if (is_ok()) {
            throw std::runtime_error("Result does not contain an error");
        }
        return std::get<1>(std::move(data_));
    }

    // 获取值或默认值
    T value_or(T default_value) const& {
        if (is_ok()) {
            return std::get<0>(data_);
        }
        return default_value;
    }

    T value_or(T default_value) && {
        if (is_ok()) {
            return std::get<0>(std::move(data_));
        }
        return default_value;
    }

    // map: 转换成功值
    template<typename F>
    auto map(F&& f) const& -> Result<std::invoke_result_t<F, const T&>, E> {
        using U = std::invoke_result_t<F, const T&>;
        if (is_ok()) {
            return Result<U, E>::ok(std::forward<F>(f)(std::get<0>(data_)));
        }
        return Result<U, E>::err(std::get<1>(data_));
    }

    template<typename F>
    auto map(F&& f) && -> Result<std::invoke_result_t<F, T&&>, E> {
        using U = std::invoke_result_t<F, T&&>;
        if (is_ok()) {
            return Result<U, E>::ok(std::forward<F>(f)(std::get<0>(std::move(data_))));
        }
        return Result<U, E>::err(std::get<1>(std::move(data_)));
    }

    // map_err: 转换错误值
    template<typename F>
    auto map_err(F&& f) const& -> Result<T, std::invoke_result_t<F, const E&>> {
        using U = std::invoke_result_t<F, const E&>;
        if (is_err()) {
            return Result<T, U>::err(std::forward<F>(f)(std::get<1>(data_)));
        }
        return Result<T, U>::ok(std::get<0>(data_));
    }

    // and_then: 链式操作
    template<typename F>
    auto and_then(F&& f) const& -> std::invoke_result_t<F, const T&> {
        using ResultType = std::invoke_result_t<F, const T&>;
        if (is_ok()) {
            return std::forward<F>(f)(std::get<0>(data_));
        }
        return ResultType::err(std::get<1>(data_));
    }

    template<typename F>
    auto and_then(F&& f) && -> std::invoke_result_t<F, T&&> {
        using ResultType = std::invoke_result_t<F, T&&>;
        if (is_ok()) {
            return std::forward<F>(f)(std::get<0>(std::move(data_)));
        }
        return ResultType::err(std::get<1>(std::move(data_)));
    }

private:
    template<size_t I, typename... Args>
    explicit Result(std::in_place_index_t<I> tag, Args&&... args)
        : data_(tag, std::forward<Args>(args)...) {}

    std::variant<T, E> data_;
};

// void 特化版本
template<typename E>
class Result<void, E> {
public:
    using value_type = void;
    using error_type = E;

    static Result ok() {
        return Result(true);
    }

    static Result err(E error) {
        return Result(std::move(error));
    }

    [[nodiscard]] bool is_ok() const noexcept {
        return is_ok_;
    }

    [[nodiscard]] bool is_err() const noexcept {
        return !is_ok_;
    }

    explicit operator bool() const noexcept {
        return is_ok_;
    }

    void value() const {
        if (is_err()) {
            throw std::runtime_error("Result does not contain a value");
        }
    }

    E& error() & {
        if (is_ok()) {
            throw std::runtime_error("Result does not contain an error");
        }
        return error_.value();
    }

    const E& error() const& {
        if (is_ok()) {
            throw std::runtime_error("Result does not contain an error");
        }
        return error_.value();
    }

    template<typename F>
    auto map(F&& f) const -> Result<std::invoke_result_t<F>, E> {
        using U = std::invoke_result_t<F>;
        if (is_ok()) {
            if constexpr (std::is_void_v<U>) {
                std::forward<F>(f)();
                return Result<void, E>::ok();
            } else {
                return Result<U, E>::ok(std::forward<F>(f)());
            }
        }
        return Result<U, E>::err(error_.value());
    }

private:
    explicit Result(bool ok) : is_ok_(ok), error_(std::nullopt) {}
    explicit Result(E error) : is_ok_(false), error_(std::move(error)) {}

    bool is_ok_;
    std::optional<E> error_;
};

} // namespace gateway

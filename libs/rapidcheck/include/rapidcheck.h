/**
 * @file rapidcheck.h
 * @brief Minimal RapidCheck-compatible property-based testing framework
 * 
 * This is a simplified implementation that provides the core functionality
 * needed for property-based testing without external dependencies.
 */

#pragma once

#include <functional>
#include <random>
#include <stdexcept>
#include <string>
#include <sstream>
#include <iostream>
#include <type_traits>
#include <optional>
#include <vector>
#include <tuple>
#include <cmath>
#include <limits>

namespace rc {

// Forward declarations
template<typename T>
class Gen;

// ============================================================================
// Random Engine
// ============================================================================

class Random {
public:
    static std::mt19937& engine() {
        static std::mt19937 eng(std::random_device{}());
        return eng;
    }
    
    static void seed(unsigned int s) {
        engine().seed(s);
    }
};

// ============================================================================
// Generator Implementation
// ============================================================================

template<typename T>
class Gen {
public:
    using GeneratorFunc = std::function<T()>;
    
    explicit Gen(GeneratorFunc func) : generator_(std::move(func)) {}
    
    T operator*() const {
        return generator_();
    }
    
    T generate() const {
        return generator_();
    }

private:
    GeneratorFunc generator_;
};

// ============================================================================
// Generator Combinators (gen namespace)
// ============================================================================

namespace gen {

// Generate arbitrary values for basic types
template<typename T>
Gen<T> arbitrary();

// Specializations for basic types
template<>
inline Gen<bool> arbitrary<bool>() {
    return Gen<bool>([]() {
        return std::uniform_int_distribution<int>(0, 1)(Random::engine()) == 1;
    });
}

template<>
inline Gen<int8_t> arbitrary<int8_t>() {
    return Gen<int8_t>([]() {
        return static_cast<int8_t>(std::uniform_int_distribution<int>(-128, 127)(Random::engine()));
    });
}

template<>
inline Gen<int16_t> arbitrary<int16_t>() {
    return Gen<int16_t>([]() {
        return static_cast<int16_t>(std::uniform_int_distribution<int>(-32768, 32767)(Random::engine()));
    });
}

template<>
inline Gen<int32_t> arbitrary<int32_t>() {
    return Gen<int32_t>([]() {
        return std::uniform_int_distribution<int32_t>(
            std::numeric_limits<int32_t>::min(),
            std::numeric_limits<int32_t>::max()
        )(Random::engine());
    });
}

template<>
inline Gen<int64_t> arbitrary<int64_t>() {
    return Gen<int64_t>([]() {
        return std::uniform_int_distribution<int64_t>(
            std::numeric_limits<int64_t>::min(),
            std::numeric_limits<int64_t>::max()
        )(Random::engine());
    });
}

template<>
inline Gen<uint8_t> arbitrary<uint8_t>() {
    return Gen<uint8_t>([]() {
        return static_cast<uint8_t>(std::uniform_int_distribution<int>(0, 255)(Random::engine()));
    });
}

template<>
inline Gen<uint16_t> arbitrary<uint16_t>() {
    return Gen<uint16_t>([]() {
        return static_cast<uint16_t>(std::uniform_int_distribution<int>(0, 65535)(Random::engine()));
    });
}

template<>
inline Gen<uint32_t> arbitrary<uint32_t>() {
    return Gen<uint32_t>([]() {
        return std::uniform_int_distribution<uint32_t>(
            0, std::numeric_limits<uint32_t>::max()
        )(Random::engine());
    });
}

template<>
inline Gen<uint64_t> arbitrary<uint64_t>() {
    return Gen<uint64_t>([]() {
        return std::uniform_int_distribution<uint64_t>(
            0, std::numeric_limits<uint64_t>::max()
        )(Random::engine());
    });
}

template<>
inline Gen<float> arbitrary<float>() {
    return Gen<float>([]() {
        // Generate a mix of normal floats and special values
        int choice = std::uniform_int_distribution<int>(0, 100)(Random::engine());
        if (choice < 2) {
            return std::numeric_limits<float>::infinity();
        } else if (choice < 4) {
            return -std::numeric_limits<float>::infinity();
        } else {
            return std::uniform_real_distribution<float>(-1e6f, 1e6f)(Random::engine());
        }
    });
}

template<>
inline Gen<double> arbitrary<double>() {
    return Gen<double>([]() {
        int choice = std::uniform_int_distribution<int>(0, 100)(Random::engine());
        if (choice < 2) {
            return std::numeric_limits<double>::infinity();
        } else if (choice < 4) {
            return -std::numeric_limits<double>::infinity();
        } else {
            return std::uniform_real_distribution<double>(-1e10, 1e10)(Random::engine());
        }
    });
}

// Generate value in range [min, max)
template<typename T>
Gen<T> inRange(T min, T max) {
    return Gen<T>([min, max]() {
        if constexpr (std::is_floating_point_v<T>) {
            return std::uniform_real_distribution<T>(min, max)(Random::engine());
        } else {
            return std::uniform_int_distribution<T>(min, max - 1)(Random::engine());
        }
    });
}

// Generate one of the given elements
template<typename T, typename... Args>
Gen<T> element(T first, Args... rest) {
    std::vector<T> elements = {first, rest...};
    return Gen<T>([elements]() {
        size_t idx = std::uniform_int_distribution<size_t>(0, elements.size() - 1)(Random::engine());
        return elements[idx];
    });
}

// Map a generator through a function
template<typename T, typename Func>
auto map(Gen<T> gen, Func func) -> Gen<decltype(func(std::declval<T>()))> {
    using ResultType = decltype(func(std::declval<T>()));
    return Gen<ResultType>([gen, func]() {
        return func(gen.generate());
    });
}

// Set a field in a struct builder
template<typename T, typename FieldType>
struct FieldSetter {
    FieldType T::*field;
    Gen<FieldType> gen;
    
    void apply(T& obj) const {
        obj.*field = gen.generate();
    }
};

template<typename T, typename FieldType>
FieldSetter<T, FieldType> set(FieldType T::*field, Gen<FieldType> gen) {
    return FieldSetter<T, FieldType>{field, gen};
}

// Build a struct with generators for each field
template<typename T, typename... Setters>
Gen<T> build(Setters... setters) {
    return Gen<T>([setters...]() {
        T value{};
        (setters.apply(value), ...);
        return value;
    });
}

} // namespace gen

// ============================================================================
// Arbitrary trait
// ============================================================================

template<typename T>
struct Arbitrary {
    static Gen<T> arbitrary() {
        return gen::arbitrary<T>();
    }
};

// ============================================================================
// Assertion Macros
// ============================================================================

class PropertyFailure : public std::runtime_error {
public:
    explicit PropertyFailure(const std::string& msg) : std::runtime_error(msg) {}
};

class DiscardException : public std::exception {
public:
    const char* what() const noexcept override { return "Discarded"; }
};

#define RC_ASSERT(expr) \
    do { \
        if (!(expr)) { \
            std::ostringstream oss; \
            oss << "Assertion failed: " #expr " at " << __FILE__ << ":" << __LINE__; \
            throw rc::PropertyFailure(oss.str()); \
        } \
    } while(0)

#define RC_PRE(expr) \
    do { \
        if (!(expr)) { \
            throw rc::DiscardException(); \
        } \
    } while(0)

// ============================================================================
// Function Traits for extracting lambda parameter types
// ============================================================================

template<typename T>
struct function_traits;

// For lambdas and functors
template<typename ClassType, typename ReturnType, typename... Args>
struct function_traits<ReturnType(ClassType::*)(Args...) const> {
    using return_type = ReturnType;
    using args_tuple = std::tuple<std::decay_t<Args>...>;
    static constexpr size_t arity = sizeof...(Args);
    
    template<size_t N>
    using arg_type = std::tuple_element_t<N, args_tuple>;
};

template<typename ClassType, typename ReturnType, typename... Args>
struct function_traits<ReturnType(ClassType::*)(Args...)> {
    using return_type = ReturnType;
    using args_tuple = std::tuple<std::decay_t<Args>...>;
    static constexpr size_t arity = sizeof...(Args);
    
    template<size_t N>
    using arg_type = std::tuple_element_t<N, args_tuple>;
};

// For function pointers
template<typename ReturnType, typename... Args>
struct function_traits<ReturnType(*)(Args...)> {
    using return_type = ReturnType;
    using args_tuple = std::tuple<std::decay_t<Args>...>;
    static constexpr size_t arity = sizeof...(Args);
    
    template<size_t N>
    using arg_type = std::tuple_element_t<N, args_tuple>;
};

// For lambdas - extract from operator()
template<typename T>
struct function_traits : function_traits<decltype(&T::operator())> {};

// ============================================================================
// Generate arbitrary values for types
// ============================================================================

template<typename T>
T generateArbitrary() {
    return Arbitrary<std::decay_t<T>>::arbitrary().generate();
}

// ============================================================================
// Property Checking with automatic argument generation
// ============================================================================

namespace detail {

template<typename Func, typename Tuple, size_t... Is>
void callWithGeneratedArgs(Func& func, std::index_sequence<Is...>) {
    func(generateArbitrary<std::tuple_element_t<Is, Tuple>>()...);
}

template<typename Func>
void invokeProperty(Func& func) {
    using traits = function_traits<Func>;
    constexpr size_t arity = traits::arity;
    
    if constexpr (arity == 0) {
        func();
    } else {
        using args_tuple = typename traits::args_tuple;
        callWithGeneratedArgs<Func, args_tuple>(func, std::make_index_sequence<arity>{});
    }
}

} // namespace detail

template<typename Func>
void check(const std::string& description, Func property, int numTests = 100) {
    std::cout << "  Testing: " << description << "... ";
    
    int discarded = 0;
    const int maxDiscards = numTests * 10;
    
    for (int i = 0; i < numTests; ) {
        try {
            detail::invokeProperty(property);
            ++i;
        } catch (const DiscardException&) {
            ++discarded;
            if (discarded > maxDiscards) {
                throw std::runtime_error("Too many discarded test cases");
            }
        } catch (const PropertyFailure& e) {
            std::cout << "FAILED\n";
            std::cout << "    Counterexample found after " << i << " tests\n";
            std::cout << "    " << e.what() << "\n";
            throw;
        }
    }
    
    std::cout << "OK (" << numTests << " tests";
    if (discarded > 0) {
        std::cout << ", " << discarded << " discarded";
    }
    std::cout << ")\n";
}

} // namespace rc

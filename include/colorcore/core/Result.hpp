#pragma once

#include "colorcore/core/Error.hpp"

#include <cassert>
#include <type_traits>
#include <utility>
#include <variant>

namespace colorcore::core {

template <typename T>
class [[nodiscard]] Result final {
public:
    static_assert(!std::is_reference_v<T>, "Result cannot store references");

    static Result success(T value)
    {
        return Result(std::move(value));
    }

    static Result failure(Error error)
    {
        return Result(std::move(error));
    }

    [[nodiscard]] bool hasValue() const noexcept
    {
        return std::holds_alternative<T>(storage_);
    }

    explicit operator bool() const noexcept
    {
        return hasValue();
    }

    [[nodiscard]] T& value() &
    {
        assert(hasValue());
        return std::get<T>(storage_);
    }

    [[nodiscard]] const T& value() const&
    {
        assert(hasValue());
        return std::get<T>(storage_);
    }

    [[nodiscard]] T&& value() &&
    {
        assert(hasValue());
        return std::move(std::get<T>(storage_));
    }

    [[nodiscard]] const Error& error() const&
    {
        assert(!hasValue());
        return std::get<Error>(storage_);
    }

    [[nodiscard]] Error&& error() &&
    {
        assert(!hasValue());
        return std::move(std::get<Error>(storage_));
    }

private:
    explicit Result(T value)
        : storage_(std::move(value))
    {
    }

    explicit Result(Error error)
        : storage_(std::move(error))
    {
    }

    std::variant<T, Error> storage_;
};

} // namespace colorcore::core

#pragma once

#include <iterator>
#include <type_traits>

namespace tad {
    template <typename T, typename = void>
    struct is_range_constructible : std::false_type {};
    template <typename T>
    struct is_range_constructible<T, std::void_t<
        decltype(std::begin(std::declval<T&>())),
        decltype(std::end(std::declval<T&>()))
    >> : std::is_constructible<T,
        decltype(std::begin(std::declval<T&>())),
        decltype(std::end(std::declval<T&>()))
    > {};
}

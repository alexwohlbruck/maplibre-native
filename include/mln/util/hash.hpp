#pragma once

#include <mln/util/ignore.hpp>

#include <cstdint>
#include <functional>
#include <type_traits>

namespace mln {
namespace util {

template <class T>
void hash_combine(std::size_t& seed, const T& v) noexcept {
    seed ^= std::hash<T>()(v) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
}

template <class... Args>
std::size_t hash(Args&&... args) noexcept {
    std::size_t seed = 0;
    ignore({(hash_combine(seed, args), 0)...});
    return seed;
}

namespace detail {
template <typename TIter>
using TIterVal = std::enable_if_t<std::is_integral_v<typename TIter::value_type>, typename TIter::value_type>;
} // namespace detail

/// SplitMix64's finaliser: spreads each value over the whole word, so sums of distinct values do not collide.
constexpr std::uint64_t mix64(std::uint64_t x) noexcept {
    x += 0x9e3779b97f4a7c15;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9;
    x = (x ^ (x >> 27)) * 0x94d049bb133111eb;
    return x ^ (x >> 31);
}

/// Generate a hash key from a collection of integer values which doesn't depend on their order.
template <typename TIter, typename TKey = detail::TIterVal<TIter>>
TKey order_independent_hash(std::remove_const_t<TIter> cur, const TIter end) noexcept {
    TKey sum = 0;
    for (; cur != end; ++cur) {
        sum += static_cast<TKey>(mix64(static_cast<std::uint64_t>(*cur)));
    }
    return sum;
}

} // namespace util
} // namespace mln

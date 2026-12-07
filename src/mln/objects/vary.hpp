#pragma once

#include <mln/util/feature.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mln {
namespace objects {

/// The web's `vary.ts`: deterministic variation from a feature's id, and its JavaScript string and number rules.

/// FNV-1a over the UTF-16 code units of `seed`, then MurmurHash3's finaliser, as a fraction of 2^32.
double hash(std::string_view seed, uint32_t salt);

struct Range {
    double min;
    double max;
};

inline double lerp(Range range, double t) {
    return range.min + (range.max - range.min) * t;
}

template <typename T>
const T& pick(const std::vector<T>& items, double t) {
    const auto index = static_cast<std::size_t>(t * static_cast<double>(items.size()));
    return items[std::min(items.size() - 1, index)];
}

/// JavaScript's `String(number)`.
std::string jsString(double);
/// JavaScript's `String(value)` of a property value; nullopt for a value that is not a string, number or boolean.
std::optional<std::string> jsString(const Value&);
/// JavaScript's `parseFloat(text)`: the leading decimal number, NaN when there is none.
double parseFloat(std::string_view text);

/// A tagged number when it parses (`parseFloat(String(value))`) and lies in [low, high]; the web's `tagged`.
std::optional<double> tagged(const std::optional<Value>&, double low, double high);

/// A small integer hash of a grid cell, 0-1, decorrelated by `salt` (the web's `cellHash`).
double cellHash(int32_t i, int32_t j, int32_t salt);

} // namespace objects
} // namespace mln

#include <mln/objects/vary.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace mln {
namespace objects {

namespace {

/// The UTF-16 code units of UTF-8 text, as JavaScript's `charCodeAt` walks a string.
std::vector<uint16_t> utf16(std::string_view text) {
    std::vector<uint16_t> out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i]);
        uint32_t code = c;
        std::size_t length = 1;
        if (c >= 0xF0 && i + 3 < text.size()) {
            code = ((c & 0x07u) << 18) | ((static_cast<unsigned char>(text[i + 1]) & 0x3Fu) << 12) |
                   ((static_cast<unsigned char>(text[i + 2]) & 0x3Fu) << 6) |
                   (static_cast<unsigned char>(text[i + 3]) & 0x3Fu);
            length = 4;
        } else if (c >= 0xE0 && i + 2 < text.size()) {
            code = ((c & 0x0Fu) << 12) | ((static_cast<unsigned char>(text[i + 1]) & 0x3Fu) << 6) |
                   (static_cast<unsigned char>(text[i + 2]) & 0x3Fu);
            length = 3;
        } else if (c >= 0xC0 && i + 1 < text.size()) {
            code = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3Fu);
            length = 2;
        }
        if (code > 0xFFFF) {
            code -= 0x10000;
            out.push_back(static_cast<uint16_t>(0xD800 + (code >> 10)));
            out.push_back(static_cast<uint16_t>(0xDC00 + (code & 0x3FF)));
        } else {
            out.push_back(static_cast<uint16_t>(code));
        }
        i += length;
    }
    return out;
}

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r';
}

} // namespace

double hash(std::string_view seed, uint32_t salt) {
    uint32_t h = 2166136261u ^ salt;
    for (const uint16_t unit : utf16(seed)) {
        h ^= unit;
        h *= 16777619u;
    }
    h ^= h >> 16;
    h *= 2246822507u;
    h ^= h >> 13;
    h *= 3266489909u;
    h ^= h >> 16;
    return static_cast<double>(h) / 4294967296.0;
}

double cellHash(int32_t i, int32_t j, int32_t salt) {
    const auto mul = [](int32_t a, uint32_t b) {
        return static_cast<uint32_t>(a) * b;
    };
    uint32_t h = mul(i, 374761393u) ^ mul(j, 668265263u) ^ mul(salt + 1, 2246822519u);
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<double>(h) / 4294967296.0;
}

std::string jsString(double value) {
    if (std::isnan(value)) return "NaN";
    if (value == 0) return "0";
    if (std::isinf(value)) return value < 0 ? "-Infinity" : "Infinity";
    const bool negative = value < 0;
    const double magnitude = std::fabs(value);
    // The shortest digits that round-trip, and their decimal exponent (ECMAScript Number::toString's k and n).
    // (`std::to_chars` for doubles needs iOS 16.3; the fewest `%e` digits that read back the same are the same digits.)
    char buffer[64];
    for (int precision = 0; precision <= 17; precision++) {
        std::snprintf(buffer, sizeof(buffer), "%.*e", precision, magnitude);
        if (std::strtod(buffer, nullptr) == magnitude) break;
    }
    const std::string scientific(buffer);
    const auto e = scientific.find('e');
    std::string digits;
    for (std::size_t i = 0; i < e; i++) {
        if (scientific[i] != '.') digits += scientific[i];
    }
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    const int exponent = std::atoi(scientific.c_str() + e + 1);
    const int k = static_cast<int>(digits.size());
    const int n = exponent + 1;
    std::string out;
    if (k <= n && n <= 21) {
        out = digits + std::string(static_cast<std::size_t>(n - k), '0');
    } else if (0 < n && n <= 21) {
        out = digits.substr(0, static_cast<std::size_t>(n)) + "." + digits.substr(static_cast<std::size_t>(n));
    } else if (-6 < n && n <= 0) {
        out = "0." + std::string(static_cast<std::size_t>(-n), '0') + digits;
    } else {
        const int shown = n - 1;
        out = digits.substr(0, 1);
        if (k > 1) out += "." + digits.substr(1);
        out += std::string("e") + (shown < 0 ? "-" : "+") + std::to_string(std::abs(shown));
    }
    return negative ? "-" + out : out;
}

std::optional<std::string> jsString(const Value& value) {
    return value.match([](const std::string& s) -> std::optional<std::string> { return s; },
                       [](bool b) -> std::optional<std::string> { return b ? "true" : "false"; },
                       [](uint64_t v) -> std::optional<std::string> { return jsString(static_cast<double>(v)); },
                       [](int64_t v) -> std::optional<std::string> { return jsString(static_cast<double>(v)); },
                       [](double v) -> std::optional<std::string> { return jsString(v); },
                       [](const auto&) -> std::optional<std::string> { return std::nullopt; });
}

double parseFloat(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size() && isSpace(text[i])) i++;
    const std::size_t start = i;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) i++;
    if (text.substr(i, 8) == "Infinity") {
        return text[start] == '-' ? -std::numeric_limits<double>::infinity()
                                  : std::numeric_limits<double>::infinity();
    }
    const std::size_t integerFrom = i;
    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) i++;
    bool digits = i > integerFrom;
    if (i < text.size() && text[i] == '.') {
        const std::size_t fractionFrom = ++i;
        while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) i++;
        digits = digits || i > fractionFrom;
        if (!digits) return std::numeric_limits<double>::quiet_NaN();
    }
    if (!digits) return std::numeric_limits<double>::quiet_NaN();
    if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
        std::size_t j = i + 1;
        if (j < text.size() && (text[j] == '+' || text[j] == '-')) j++;
        const std::size_t exponentFrom = j;
        while (j < text.size() && std::isdigit(static_cast<unsigned char>(text[j]))) j++;
        if (j > exponentFrom) i = j;
    }
    const std::string number(text.substr(start, i - start));
    return std::strtod(number.c_str(), nullptr);
}

std::optional<double> tagged(const std::optional<Value>& value, double low, double high) {
    if (!value) return std::nullopt;
    double n = value->match([](uint64_t v) { return static_cast<double>(v); },
                            [](int64_t v) { return static_cast<double>(v); },
                            [](double v) { return v; },
                            [](const std::string& s) { return parseFloat(s); },
                            [](const auto&) { return std::numeric_limits<double>::quiet_NaN(); });
    if (!std::isfinite(n) || n < low || n > high) return std::nullopt;
    return n;
}

} // namespace objects
} // namespace mln

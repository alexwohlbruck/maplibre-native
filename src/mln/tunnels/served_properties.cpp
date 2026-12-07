#include <mln/tunnels/served_properties.hpp>

#include <mln/tunnels/mesh.hpp>
#include <mln/util/string.hpp>

#include <cctype>
#include <cstdlib>
#include <limits>

namespace mln {
namespace tunnels {
namespace served {

namespace {

constexpr double nan = std::numeric_limits<double>::quiet_NaN();

} // namespace

std::vector<std::string_view> split(std::string_view s, char separator) {
    std::vector<std::string_view> out;
    for (std::size_t start = 0;;) {
        const auto end = s.find(separator, start);
        out.push_back(s.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));
        if (end == std::string_view::npos) return out;
        start = end + 1;
    }
}

/// JavaScript's `Number(text)`
double number(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\n\r\f\v");
    if (first == std::string_view::npos) return 0;
    const auto last = text.find_last_not_of(" \t\n\r\f\v");
    const std::string trimmed(text.substr(first, last - first + 1));
    const std::string_view unsigned_ = trimmed[0] == '+' || trimmed[0] == '-' ? std::string_view(trimmed).substr(1)
                                                                              : std::string_view(trimmed);
    if (unsigned_ == "Infinity")
        return trimmed[0] == '-' ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::infinity();
    if (unsigned_.empty() || !(std::isdigit(static_cast<unsigned char>(unsigned_[0])) || unsigned_[0] == '.')) {
        return nan;
    }
    char* end = nullptr;
    const double value = std::strtod(trimmed.c_str(), &end);
    return end == trimmed.c_str() + trimmed.size() ? value : nan;
}

/// JavaScript's `Number(value)`, NaN for a property that is missing
double number(const PropertyMap& props, const char* name) {
    const auto it = props.find(name);
    if (it == props.end()) return nan;
    return it->second.match([](const std::string& s) { return number(s); },
                            [](bool b) { return b ? 1.0 : 0.0; },
                            [](uint64_t n) { return static_cast<double>(n); },
                            [](int64_t n) { return static_cast<double>(n); },
                            [](double n) { return n; },
                            [](const NullValue&) { return 0.0; },
                            [](const auto&) { return nan; });
}

const std::string* text(const PropertyMap& props, const char* name) {
    const auto it = props.find(name);
    return it != props.end() && it->second.is<std::string>() ? &it->second.get<std::string>() : nullptr;
}

/// A profile served as decimetres joined by commas, in metres
std::vector<double> parseProfile(const std::string* text) {
    std::vector<double> out;
    if (!text || text->empty()) return out;
    for (const auto part : split(*text, ',')) out.push_back(number(part) / 10);
    return out;
}

/// A served line's exact samples: the first as lng,lat and each after as a step from the last, in 1e-7 degrees
std::vector<terrain::Point> parseLine(const std::string* text) {
    std::vector<terrain::Point> out;
    if (!text || text->empty()) return out;
    double x = 0, y = 0;
    for (const auto pair : split(*text, ';')) {
        const auto parts = split(pair, ',');
        x += number(parts[0]);
        y += parts.size() > 1 ? number(parts[1]) : nan;
        out.push_back(mercator(x / 1e7, y / 1e7));
    }
    return out;
}

std::string idOf(const PropertyMap& props) {
    const auto it = props.find("id");
    if (it == props.end()) return "undefined";
    return it->second.match([](const std::string& s) { return s; },
                            [](bool b) { return std::string(b ? "true" : "false"); },
                            [](uint64_t n) { return util::toString(n); },
                            [](int64_t n) { return util::toString(n); },
                            [](double n) { return util::toString(n); },
                            [](const NullValue&) { return std::string("null"); },
                            [](const auto&) { return std::string(); });
}

} // namespace served
} // namespace tunnels
} // namespace mln

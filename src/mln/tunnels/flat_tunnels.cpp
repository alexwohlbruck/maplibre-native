#include <mln/tunnels/flat_tunnels.hpp>

#include <mln/tunnels/tunnel_build.hpp>

#include <algorithm>
#include <array>

namespace mln {
namespace tunnels {

namespace {

using Array = std::vector<Value>;

/// The road network, and the layers that paint onto it
constexpr std::array<std::string_view, 2> networkSources{"transportation", "bicycle_ways"};

bool isString(const Value& v, std::string_view s) {
    return v.is<std::string>() && v.get<std::string>() == s;
}

/// `key` in a legacy filter, or read through `get` in an expression
bool isKey(const Value& operand, std::string_view key) {
    if (isString(operand, key)) return true;
    if (!operand.is<Array>()) return false;
    const auto& array = operand.get<Array>();
    return array.size() > 1 && isString(array[0], "get") && isString(array[1], key);
}

/// Whether a filter asserts `key == value`, rather than merely mentioning it: not under a negation
bool asserts(const Value& filter, std::string_view key, const Value& value) {
    if (!filter.is<Array>()) return false;
    const auto& parts = filter.get<Array>();
    if (parts.empty()) return false;
    if (isString(parts[0], "!")) return false;
    if (isString(parts[0], "==") && parts.size() > 2 && isKey(parts[1], key) && parts[2] == value) return true;
    return std::ranges::any_of(parts, [&](const Value& part) { return asserts(part, key, value); });
}

/// Whether any string in a value, as JSON writes it, holds `text`
bool mentions(const Value& v, std::string_view text, bool whole = false) {
    return v.match([&](const std::string& s) { return whole ? s == text : s.find(text) != std::string::npos; },
                   [&](const Array& array) {
                       return std::ranges::any_of(array,
                                                  [&](const Value& part) { return mentions(part, text, whole); });
                   },
                   [&](const PropertyMap& object) {
                       return std::ranges::any_of(object, [&](const auto& entry) {
                           return (whole ? entry.first == text : entry.first.find(text) != std::string::npos) ||
                                  mentions(entry.second, text, whole);
                       });
                   },
                   [](const auto&) { return false; });
}

Value get(const char* key) {
    return Array{std::string("get"), std::string(key)};
}

} // namespace

bool isFlatTunnel(const std::string& type, const std::string& sourceLayer, const Value& filter) {
    if (type != "line") return false;
    const bool network = std::ranges::find(networkSources, sourceLayer) != networkSources.end();
    const bool drawsTunnel = network &&
                             (asserts(filter, "brunnel", std::string("tunnel")) || asserts(filter, "tunnel", true));
    return drawsTunnel || (sourceLayer == "transportation" && !mentions(filter, "tunnel"));
}

bool elevatesLine(const std::string& type, const std::string& sourceLayer) {
    return type == "line" && (sourceLayer == "bicycle_ways" || sourceLayer == "ribbons");
}

Value mutedTunnelOpacity(const std::optional<Value>& opacity, const std::string& sourceLayer) {
    // A zoom curve cannot sit inside the step; a feature's own opacity can
    const Value was = opacity && !mentions(*opacity, "zoom", true) ? *opacity : Value(1.0);
    const Value underground = Array{
        std::string("<"), Array{std::string("to-number"), Array{std::string("coalesce"), get("layer"), 0.0}}, 0.0};
    const Value undergroundTunnel = Array{
        std::string("all"), Array{std::string("=="), get("brunnel"), std::string("tunnel")}, underground};
    const Value muted = sourceLayer == "transportation" ? Value(Array{std::string("case"), undergroundTunnel, 0.0, was})
                                                        : Value(0.0);
    return Array{std::string("step"), Array{std::string("zoom")}, was, minZoom, muted};
}

} // namespace tunnels
} // namespace mln

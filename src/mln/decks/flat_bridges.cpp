#include <mln/decks/flat_bridges.hpp>

#include <algorithm>
#include <cctype>

namespace mln {
namespace decks {

namespace {

bool containsBridge(std::string_view id) {
    constexpr std::string_view word = "bridge";
    return std::ranges::search(id, word, [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) == b;
           }).begin() != id.end();
}

} // namespace

bool isFlatBridge(std::string_view id, std::string_view type, std::string_view sourceLayer) {
    if (sourceLayer == "transportation") return (type == "line" || type == "fill") && containsBridge(id);
    return sourceLayer.starts_with("road_") && id.ends_with(" bridge");
}

bool isFlatBridgeLabel(std::string_view type, std::string_view sourceLayer) {
    return type == "symbol" && (sourceLayer == "transportation" || sourceLayer == "transportation_name");
}

} // namespace decks
} // namespace mln

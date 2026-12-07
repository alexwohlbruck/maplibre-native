#include <mln/decks/elevated_lines.hpp>

#include <mln/style/conversion_impl.hpp>
#include <mln/style/layer.hpp>
#include <mln/style/rapidjson_conversion.hpp>
#include <mln/style/style.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/rapidjson.hpp>

namespace mln {
namespace decks {

namespace {

constexpr const char* elevationProfile = R"(["coalesce", ["get", "elevation"], ""])";
/// A station's height: metres in the terrain's datum, or over the terrain after `~`; none stands on the ground.
constexpr const char* stationHeight =
    R"(["to-number", ["case", ["==", ["slice", ["coalesce", ["get", "elevation"], ""], 0, 1], "~"],)"
    R"( ["slice", ["coalesce", ["get", "elevation"], ""], 1], ["coalesce", ["get", "elevation"], ""]], 0])";
constexpr const char* stationAnchor =
    R"(["case", ["==", ["coalesce", ["get", "elevation"], ""], ""], "ground",)"
    R"( ["==", ["slice", ["coalesce", ["get", "elevation"], ""], 0, 1], "~"], "ground", "absolute"])";

void set(style::Layer& layer, const char* property, const char* json) {
    JSDocument document;
    if (json) document.Parse<0>(json);
    const JSValue* value = &document;
    if (const auto error = layer.setProperty(property, style::conversion::Convertible(value))) {
        Log::Warning(Event::Style, "Decks: " + layer.getID() + " " + property + ": " + error->message);
    }
}

} // namespace

bool elevatesLine(const LayerKind& layer) {
    return layer.type == "line" &&
           (layer.sourceLayer == "bicycle_ways" || layer.sourceLayer == "ribbons" || layer.routeBand);
}

bool holdsWidth(const LayerKind& layer) {
    return layer.type == "line" && layer.sourceLayer == "ribbons";
}

bool seesThrough(const LayerKind& layer) {
    return layer.id.ends_with("-ghost");
}

bool raisesSymbol(const LayerKind& layer) {
    return layer.type == "symbol" && layer.source == "portolan-stations";
}

LayerKind kindOf(const style::Layer& layer) {
    return {.id = layer.getID(),
            .type = layer.getTypeInfo()->type,
            .source = layer.getSourceID(),
            .sourceLayer = layer.getSourceLayer(),
            .routeBand = layer.getMetadata().routeBand};
}

void elevateLines(style::Style& style, bool active, std::set<std::string>& raised) {
    std::erase_if(raised, [&](const std::string& id) { return !style.getLayer(id); });
    for (auto* layer : style.getLayers()) {
        const auto kind = kindOf(*layer);
        const bool line = elevatesLine(kind);
        if (!line && !raisesSymbol(kind)) continue;
        const bool ours = raised.contains(layer->getID());
        if (active == ours) continue;
        if (line) {
            set(*layer, "line-elevation-profile", active ? elevationProfile : nullptr);
            if (seesThrough(kind)) set(*layer, "line-depth-occlusion-factor", active ? "0" : nullptr);
            if (holdsWidth(kind)) set(*layer, "line-pitch-alignment", active ? R"("viewport")" : nullptr);
        } else {
            set(*layer, "symbol-height-offset", active ? stationHeight : nullptr);
            set(*layer, "symbol-height-anchor", active ? stationAnchor : nullptr);
        }
        if (active)
            raised.insert(layer->getID());
        else
            raised.erase(layer->getID());
    }
}

} // namespace decks
} // namespace mln

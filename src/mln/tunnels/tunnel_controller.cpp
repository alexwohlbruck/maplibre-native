#include <mln/tunnels/tunnel_controller.hpp>

#include <mln/style/conversion/stringify.hpp>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include <mln/style/layer.hpp>
#include <mln/style/layers/tunnel_layer_impl.hpp>
#include <mln/style/rapidjson_conversion.hpp>
#include <mln/style/sources/vector_source.hpp>
#include <mln/style/style.hpp>
#include <mln/tunnels/cut_tile.hpp>
#include <mln/tunnels/flat_tunnels.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/rapidjson.hpp>
#include <mln/util/tileset.hpp>

#include <utility>

namespace mln {
namespace tunnels {

namespace {

constexpr const char* opacityProperty = "line-opacity";

Rgb rgb(const Color& color) {
    return {color.r, color.g, color.b};
}

TunnelColors colorsOf(const TunnelPalette& palette) {
    return {.surface = rgb(palette.surface), .concrete = rgb(palette.concrete), .parapet = rgb(palette.parapet)};
}

void setOpacity(style::Layer& layer, const std::optional<Value>& opacity) {
    JSDocument document;
    if (opacity) {
        rapidjson::StringBuffer buffer;
        rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
        style::conversion::stringify(writer, *opacity);
        document.Parse<0>(buffer.GetString());
    }
    const JSValue* value = &document;
    if (const auto error = layer.setProperty(opacityProperty, style::conversion::Convertible(value))) {
        Log::Warning(Event::Style, "Tunnels: " + layer.getID() + " " + error->message);
    }
}

} // namespace

void TunnelController::setOptions(std::optional<TunnelOptions> options_) {
    options = std::move(options_);
}

void TunnelController::styleLoading() {
    sourceURL.reset();
    muted.clear();
    checked.clear();
}

void TunnelController::apply(style::Style& style) {
    if (applying || !style.isLoaded()) return;
    // Its own changes to the style come back through the map's update
    applying = true;
    const struct Done {
        bool& applying;
        ~Done() { applying = false; }
    } done{applying};
    const bool active = options && options->objects && !options->tunnelCutsURL.empty() && style.getTerrain();
    auto* layer = style.getLayer(layerID);
    if (active && sourceURL && *sourceURL != options->tunnelCutsURL) {
        if (layer) style.removeLayer(layerID);
        style.removeSource(sourceID);
        layer = nullptr;
        sourceURL.reset();
    }
    if (active) {
        if (!style.getSource(sourceID)) {
            Tileset tileset{{options->tunnelCutsURL}, {0, cutZoom}};
            style.addSource(std::make_unique<style::VectorSource>(sourceID, std::move(tileset)));
            sourceURL = options->tunnelCutsURL;
        }
        if (!layer) {
            auto tunnels = std::make_unique<style::TunnelLayer>(layerID, sourceID);
            tunnels->setSourceLayer(cutsSourceLayer);
            tunnels->setMinZoom(minZoom);
            tunnels->setColors(colorsOf(options->palette));
            const auto& before = options->beforeLayerID;
            style.addLayer(std::move(tunnels), before && style.getLayer(*before) ? before : std::nullopt);
        } else if (layer->getTypeInfo() == style::TunnelLayerImpl::staticTypeInfo()) {
            static_cast<style::TunnelLayer*>(layer)->setColors(colorsOf(options->palette));
        }
        mute(style);
    } else {
        if (layer) style.removeLayer(layerID);
        if (sourceURL && style.getSource(sourceID)) style.removeSource(sourceID);
        sourceURL.reset();
        restore(style);
    }
}

void TunnelController::mute(style::Style& style) {
    // A layer that has left the style is judged afresh if it comes back
    std::erase_if(checked, [&](const std::string& id) { return !style.getLayer(id); });
    std::erase_if(muted, [&](const auto& entry) { return !style.getLayer(entry.first); });
    for (auto* layer : style.getLayers()) {
        const auto id = layer->getID();
        if (!checked.insert(id).second) continue;
        const std::string type = layer->getTypeInfo()->type;
        const auto sourceLayer = layer->getSourceLayer();
        // Drawn at their depth instead
        if (type != "line" || elevatesLine(type, sourceLayer)) continue;
        const auto& filter = layer->getFilter();
        if (!isFlatTunnel(type, sourceLayer, filter ? filter.serialize() : Value(NullValue()))) continue;
        const auto property = layer->getProperty(opacityProperty);
        const auto opacity = property.getKind() == style::StyleProperty::Kind::Undefined
                                 ? std::nullopt
                                 : std::optional(property.getValue());
        muted.emplace(id, opacity);
        setOpacity(*layer, mutedTunnelOpacity(opacity, sourceLayer));
    }
}

void TunnelController::restore(style::Style& style) {
    for (const auto& [id, opacity] : muted) {
        if (auto* layer = style.getLayer(id)) setOpacity(*layer, opacity);
    }
    muted.clear();
    checked.clear();
}

} // namespace tunnels
} // namespace mln

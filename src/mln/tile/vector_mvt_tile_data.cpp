#include <mln/tile/vector_mvt_tile_data.hpp>

#include <mln/util/constants.hpp>
#include <mln/util/instrumentation.hpp>
#include <mln/util/logging.hpp>

#if ANDROID
#include <mlt/decoder.hpp>
#endif

namespace mln {

VectorMVTTileFeature::VectorMVTTileFeature(const mapbox::vector_tile::layer& layer,
                                           const protozero::data_view& view,
                                           std::optional<std::string> promoteId_)
    : feature(view, layer),
      promoteId(std::move(promoteId_)) {}

FeatureType VectorMVTTileFeature::getType() const {
    switch (feature.getType()) {
        case mapbox::vector_tile::GeomType::POINT:
            return FeatureType::Point;
        case mapbox::vector_tile::GeomType::LINESTRING:
            return FeatureType::LineString;
        case mapbox::vector_tile::GeomType::POLYGON:
            return FeatureType::Polygon;
        default:
            return FeatureType::Unknown;
    }
}

std::optional<Value> VectorMVTTileFeature::getValue(const std::string& key) const {
    const auto value = feature.getValue(key);
    return value.is<NullValue>() ? std::nullopt : std::optional<Value>{std::move(value)};
}

const PropertyMap& VectorMVTTileFeature::getProperties() const {
    if (!properties) {
        properties = feature.getProperties();
    }
    return *properties;
}

FeatureIdentifier VectorMVTTileFeature::getID() const {
    if (!promoteId) return feature.getID();
    // A string or a number becomes the id, as in maplibre-gl-js; anything else leaves the feature without one
    const auto value = feature.getValue(*promoteId);
    return value.match([](const std::string& v) -> FeatureIdentifier { return v; },
                       [](uint64_t v) -> FeatureIdentifier { return v; },
                       [](int64_t v) -> FeatureIdentifier { return v; },
                       [](double v) -> FeatureIdentifier { return v; },
                       [](const auto&) -> FeatureIdentifier { return NullValue{}; });
}

const GeometryCollection& VectorMVTTileFeature::getGeometries() const {
    MLN_TRACE_FUNC();

    if (!lines) {
        const auto scale = static_cast<float>(util::EXTENT) / feature.getExtent();

        try {
            lines = fitToCoordinateRange(feature.getGeometries<GeometryCollection>(scale), getType());
        } catch (const std::runtime_error&) {
            // Past the int16 range: decode wider and bring it back into range.
            try {
                lines = fitToCoordinateRange(feature.getGeometries<WideGeometryCollection>(scale), getType());
            } catch (const std::runtime_error& ex) {
                Log::Error(Event::ParseTile, "Could not get geometries: " + std::string(ex.what()));
                lines = GeometryCollection();
            }
        }

        if (feature.getVersion() < 2 && feature.getType() == mapbox::vector_tile::GeomType::POLYGON) {
            lines = fixupPolygons(*lines);
        }
    }
    return *lines;
}

VectorMVTTileLayer::VectorMVTTileLayer(std::shared_ptr<const std::string> data_,
                                       const protozero::data_view& view,
                                       std::optional<std::string> promoteId_)
    : data(std::move(data_)),
      layer(view),
      promoteId(std::move(promoteId_)) {}

std::size_t VectorMVTTileLayer::featureCount() const {
    return layer.featureCount();
}

std::unique_ptr<GeometryTileFeature> VectorMVTTileLayer::getFeature(std::size_t i) const {
    return std::make_unique<VectorMVTTileFeature>(layer, layer.getFeature(i), promoteId);
}

std::string VectorMVTTileLayer::getName() const {
    return layer.getName();
}

VectorMVTTileData::VectorMVTTileData(std::shared_ptr<const std::string> data_, PromoteId promoteId_)
    : data(std::move(data_)),
      promoteId(std::move(promoteId_)) {}

std::unique_ptr<GeometryTileData> VectorMVTTileData::clone() const {
    return std::make_unique<VectorMVTTileData>(data, promoteId);
}

std::unique_ptr<GeometryTileLayer> VectorMVTTileData::getLayer(const std::string& name) const {
    MLN_TRACE_FUNC();

    if (!parsed) {
        // We're parsing this lazily so that we can construct VectorTileData
        // objects on the main thread without incurring the overhead of parsing
        // immediately.
        layers = mapbox::vector_tile::buffer(*data).getLayers();
        parsed = true;
    }

    auto it = layers.find(name);
    if (it != layers.end()) {
        std::optional<std::string> promoted;
        if (promoteId) {
            if (const auto byLayer = promoteId->find(name); byLayer != promoteId->end()) {
                promoted = byLayer->second;
            } else if (const auto all = promoteId->find(""); all != promoteId->end()) {
                promoted = all->second;
            }
        }
        return std::make_unique<VectorMVTTileLayer>(data, it->second, std::move(promoted));
    }
    return nullptr;
}

std::vector<std::string> VectorMVTTileData::layerNames() const {
    return mapbox::vector_tile::buffer(*data).layerNames();
}

} // namespace mln

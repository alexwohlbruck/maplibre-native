#include <mln/renderer/buckets/landmark_bucket.hpp>

#include <mln/objects/object_specs.hpp>

namespace mln {

std::shared_ptr<LandmarkBucket> LandmarkBucket::create(landmarks::LandmarkRole role,
                                                       const std::string& sourceLayer,
                                                       const GeometryTileData& data,
                                                       const CanonicalTileID& tile) {
    const auto layer = data.getLayer(sourceLayer);
    if (!layer) return nullptr;
    std::shared_ptr<LandmarkBucket> bucket(new LandmarkBucket());
    if (role == landmarks::LandmarkRole::Buildings) {
        bucket->data = data.clone();
        return bucket;
    }
    for (std::size_t i = 0; i < layer->featureCount(); i++) {
        const auto feature = layer->getFeature(i);
        if (feature->getType() != FeatureType::Point) continue;
        const objects::TileFeature f{*feature, tile};
        const auto& geometries = feature->getGeometries();
        if (geometries.empty() || geometries[0].empty()) continue;
        const auto [lng, lat] = f.lngLat(geometries[0][0]);
        if (auto landmark = landmarks::parseLandmark(*feature, lng, lat)) bucket->placements.push_back(std::move(*landmark));
    }
    return bucket->placements.empty() ? nullptr : bucket;
}

} // namespace mln

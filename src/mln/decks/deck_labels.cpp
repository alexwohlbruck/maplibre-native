#include <mln/decks/deck_labels.hpp>

#include <mln/decks/deck_surface_index.hpp>
#include <mln/decks/footprints.hpp>
#include <mln/tile/geometry_tile_data.hpp>
#include <mln/util/constants.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mln {
namespace decks {

namespace {

/// A deck box, in a tile's own units, with a margin.
struct TileBox {
    double minX, minY, maxX, maxY;
};

std::pair<std::vector<TileBox>, std::vector<Box>> tileBoxes(const std::vector<Box>& boxes, const CanonicalTileID& id) {
    const double scale = static_cast<double>(1 << id.z);
    const auto x = [&](double lng) {
        return ((lng + 180) / 360 * scale - id.x) * util::EXTENT;
    };
    const auto y = [&](double lat) {
        const double s = std::sin(lat * std::numbers::pi / 180);
        return ((0.5 - std::log((1 + s) / (1 - s)) / (4 * std::numbers::pi)) * scale - id.y) * util::EXTENT;
    };
    std::vector<TileBox> out;
    std::vector<Box> matched;
    for (const auto& box : boxes) {
        const auto& [west, south, east, north] = box;
        const double margin = 64;
        const double x0 = x(west), x1 = x(east), y0 = y(north), y1 = y(south);
        if (x1 < -margin || x0 > util::EXTENT + margin || y1 < -margin || y0 > util::EXTENT + margin) continue;
        out.push_back({x0 - margin, y0 - margin, x1 + margin, y1 + margin});
        matched.push_back(box);
    }
    return {std::move(out), std::move(matched)};
}

bool nearAny(const GeometryCollection& geometries, const std::vector<TileBox>& boxes) {
    for (const auto& ring : geometries) {
        if (ring.empty()) continue;
        int16_t minX = ring[0].x, minY = ring[0].y, maxX = ring[0].x, maxY = ring[0].y;
        for (const auto& p : ring) {
            minX = std::min(minX, p.x);
            minY = std::min(minY, p.y);
            maxX = std::max(maxX, p.x);
            maxY = std::max(maxY, p.y);
        }
        for (const auto& b : boxes) {
            if (minX <= b.maxX && maxX >= b.minX && minY <= b.maxY && maxY >= b.minY) return true;
        }
    }
    return false;
}

/// The tile's features near a deck, as lng/lat features; roads only where they are bridges.
std::vector<Feature> featuresNear(const GeometryTileData& data,
                                  const char* sourceLayer,
                                  const CanonicalTileID& id,
                                  const std::vector<TileBox>& boxes,
                                  bool bridgesOnly) {
    std::vector<Feature> out;
    const auto layer = data.getLayer(sourceLayer);
    if (!layer) return out;
    for (std::size_t i = 0; i < layer->featureCount(); i++) {
        const auto feature = layer->getFeature(i);
        if (feature->getType() != FeatureType::LineString) continue;
        if (bridgesOnly) {
            const auto brunnel = feature->getValue("brunnel");
            if (!brunnel || !brunnel->is<std::string>() || brunnel->get<std::string>() != "bridge") continue;
        }
        if (!nearAny(feature->getGeometries(), boxes)) continue;
        out.push_back(convertFeature(*feature, id));
    }
    return out;
}

} // namespace

std::optional<std::shared_ptr<const DeckLabels>> DeckLabelRaiser::update(
    const std::shared_ptr<const DeckSurfaceIndex>& now, const Tiles& tileData) {
    const bool surfacesChanged = now != surfaces;
    if (surfacesChanged) {
        surfaces = now;
        reach.reset();
        footprints.clear();
        if (surfaces) {
            std::vector<const Chain*> chains;
            for (const auto* stand : surfaces->stands()) chains.push_back(&stand->chain);
            footprints = deckFootprints(chains);
            if (!footprints.empty()) reach = deckReach(footprints);
        }
    }
    if (!reach) {
        tiles.clear();
        written.clear();
        writtenFootprints.clear();
        if (!reported) return std::nullopt;
        reported = false;
        return std::shared_ptr<const DeckLabels>();
    }

    const double exaggeration = surfaces->getExaggeration();
    const auto surfaceAt = [index = surfaces](double lng, double lat) {
        return index->surfaceAt(lng, lat);
    };
    std::map<CanonicalTileID, Read> next;
    for (const auto& [id, data] : tileData) {
        if (!data || next.contains(id)) continue;
        if (!surfacesChanged) {
            if (const auto it = tiles.find(id); it != tiles.end() && it->second.data == data) {
                next.emplace(id, it->second);
                continue;
            }
        }
        auto [boxes, matched] = tileBoxes(reach->boxes, id);
        if (const auto it = tiles.find(id); it != tiles.end() && it->second.data == data &&
                                            it->second.exaggeration == exaggeration && it->second.boxes == matched) {
            next.emplace(id, it->second);
            continue;
        }
        auto labels = std::make_shared<RaisedLabels>();
        if (!boxes.empty()) {
            const auto roads = featuresNear(*data, "transportation", id, boxes, true);
            const auto names = featuresNear(*data, "transportation_name", id, boxes, false);
            if (!roads.empty() || !names.empty()) *labels = raisedTileLabels(roads, names, *reach, surfaceAt);
        }
        next.emplace(
            id, Read{.data = data, .exaggeration = exaggeration, .boxes = std::move(matched), .labels = std::move(labels)});
    }
    tiles = std::move(next);

    // Most tiles raise nothing, and one of those coming or going leaves the labels as they are
    std::vector<const RaisedLabels*> raised;
    for (const auto& [id, read] : tiles) {
        if (!read.labels->transportation.empty() || !read.labels->transportationName.empty()) {
            raised.push_back(read.labels.get());
        }
    }
    if (reported && raised == written && footprints == writtenFootprints) return std::nullopt;
    written = raised;
    writtenFootprints = footprints;
    reported = true;

    auto labels = std::make_shared<DeckLabels>();
    std::vector<Feature> stretches;
    for (const auto* tile : raised) {
        labels->transportation.insert(
            labels->transportation.end(), tile->transportation.begin(), tile->transportation.end());
        labels->transportationName.insert(
            labels->transportationName.end(), tile->transportationName.begin(), tile->transportationName.end());
    }
    stretches.insert(stretches.end(), labels->transportation.begin(), labels->transportation.end());
    stretches.insert(stretches.end(), labels->transportationName.begin(), labels->transportationName.end());
    labels->clip = footprints;
    const auto under = stretchFootprints(stretches);
    labels->clip.insert(labels->clip.end(), under.begin(), under.end());
    return std::shared_ptr<const DeckLabels>(std::move(labels));
}

} // namespace decks
} // namespace mln

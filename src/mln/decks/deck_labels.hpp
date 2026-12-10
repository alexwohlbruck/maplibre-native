#pragma once

#include <mln/decks/bridge_labels.hpp>
#include <mln/tile/tile_id.hpp>

#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace mln {

class GeometryTileData;

namespace decks {

class DeckSurfaceIndex;

/// The basemap's road names and one-way arrows over the decks drawn, each stretch with the deck's heights along it
/// (the web's `bridge-labels.service.ts`), and the ground the flat labels are left out of.
struct DeckLabels {
    std::vector<Feature> transportation;
    std::vector<Feature> transportationName;
    mapbox::geometry::multi_polygon<double> clip;
};

/// Reads each label source tile's raised labels once per deck version, on the render thread.
class DeckLabelRaiser {
public:
    using Tiles = std::vector<std::pair<CanonicalTileID, const GeometryTileData*>>;

    /// The labels to draw when they changed: null while there are no decks; nullopt when nothing changed.
    std::optional<std::shared_ptr<const DeckLabels>> update(const std::shared_ptr<const DeckSurfaceIndex>&,
                                                            const Tiles&);

private:
    struct Read {
        const GeometryTileData* data;
        double exaggeration = 0;
        std::vector<Box> boxes;
        std::shared_ptr<const RaisedLabels> labels;
    };

    std::shared_ptr<const DeckSurfaceIndex> surfaces;
    mapbox::geometry::multi_polygon<double> footprints;
    std::optional<DeckReach> reach;
    std::map<CanonicalTileID, Read> tiles;
    std::vector<const RaisedLabels*> written;
    mapbox::geometry::multi_polygon<double> writtenFootprints;
    bool reported = false;
};

} // namespace decks
} // namespace mln

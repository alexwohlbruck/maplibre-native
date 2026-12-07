#pragma once

#include <mln/objects/gather.hpp>
#include <mln/objects/object_instance.hpp>
#include <mln/objects/planting.hpp>
#include <mln/tile/geometry_tile_data.hpp>
#include <mln/tile/tile_id.hpp>

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace mln {
namespace objects {

/// One object a tile places, and the spec that placed it.
struct Placement {
    ObjectInstance instance;
    uint8_t spec = 0;
    /// `<source-layer>:<feature.id ?? props.id>`: a feature the web reads once, from the first tile that holds it.
    /// Empty for a spec that keeps every tile's piece, or a feature without an id.
    std::string key;
};

/// One feature of a tile, with what a spec reads off it.
struct TileFeature {
    const GeometryTileFeature& feature;
    const CanonicalTileID& tile;

    std::optional<Value> value(const std::string& key) const { return feature.getValue(key); }
    std::optional<std::string> string(const std::string& key) const;
    /// `props.id ?? feature.id`, as JavaScript writes it, or nullopt with neither.
    std::optional<std::string> seed() const;
    /// `feature.id ?? props.id`, the web layer's key for reading a feature once.
    std::optional<std::string> key() const;
    /// Longitude and latitude of a tile point, as the web's `toGeoJSON` works them out.
    std::array<double, 2> lngLat(const GeometryCoordinate&) const;
    /// The feature's point, when it is a single point inside the tile.
    std::optional<std::array<double, 2>> point() const;
};

/// The web's `ObjectSourceSpec`, for what a tile alone decides: which source-layer it reads, from what zoom, how
/// many it may draw nearest the view's centre, and how a tile's features become instances.
/// How an instance meets a bridge deck: stands on one it runs `Along`, as a wire does, or at a `Point` on one; or keeps
/// `Clear` of decks, as a wall drawn under one is the bridge's own.
enum class DeckMeeting : uint8_t {
    None,
    Along,
    Point,
    Clear
};

struct ObjectSpec {
    std::string_view name;
    ObjectSource source;
    std::string_view sourceLayer;
    float minzoom;
    std::optional<std::size_t> budget;
    /// How a tile's features become instances, on the tile worker; null for a spec placed over every drawn tile at
    /// once (`gatherSpecs`), which applies its own budget.
    void (*place)(const TileFeature&, std::vector<ObjectInstance>&);
    /// False when one feature arrives as several tile pieces that must all be kept.
    bool distinct = true;
    /// Whether a newly placed object grows in, as a plant does, rather than appearing whole.
    bool grows = false;
    /// How its instances meet the decks; null for none.
    DeckMeeting (*deck)(const ObjectInstance&) = nullptr;
};

/// The order the web reads a source's tiles in (GL JS's `compareTileId`): the zoom each is drawn at first, lowest
/// first, then south to north and east to west.
bool webTileOrder(uint8_t zoomA, const CanonicalTileID& a, uint8_t zoomB, const CanonicalTileID& b);

/// Every spec, in the web's `OBJECT_SPECS` order.
const std::vector<ObjectSpec>& objectSpecs();

/// What the specs placed over every drawn tile keep from one gather to the next.
struct GatherMemory {
    PlantingMemory forest;
    PlantingMemory areas;
    /// The ground kept clear of, built from the tiles `exclusionsTiles` names (Gather::cache)
    std::string exclusionsTiles;
    std::optional<Exclusions> open, built;
};

/// Everything the specs without a tile placement place over the drawn tiles of every source: woods, planted areas,
/// solar arrays and lines. `hasModel` says which models the pack holds.
std::vector<Placement> gatherSpecs(const Gather&, GatherMemory&, const std::function<bool(const std::string&)>& hasModel);

/// Whether a spec of this source places anything at this zoom.
bool anySpecAt(ObjectSource, double zoom);

enum class TreeFamily : uint8_t { Broadleaf, Conifer, Pine, Palm, FanPalm, DatePalm, Blossom };
TreeFamily treeFamilyOf(const std::string& genus,
                        const std::string& species,
                        const std::string& taxon,
                        const std::string& leafType);
const std::vector<std::string>& treeModels(TreeFamily);

/// Everything a tile of `source` places, for each spec that reads it.
std::vector<Placement> placeTile(ObjectSource, const GeometryTileData&, const CanonicalTileID&);

// The kinds, exported for their tests.
std::optional<double> bearingOf(const std::optional<Value>&);
std::optional<ObjectInstance> furnitureInstance(const TileFeature&, double lng, double lat);
std::optional<ObjectInstance> treeInstance(const TileFeature&, double lng, double lat, std::string_view seedSuffix);
std::optional<ObjectInstance> sportPropInstance(const TileFeature&, double lng, double lat);
std::optional<ObjectInstance> fixtureInstance(const TileFeature&, double lng, double lat);
std::vector<std::array<double, 2>> walkLine(const std::vector<std::array<double, 2>>& coordinates,
                                            double spacingMetres = 9,
                                            std::size_t limit = 400);

} // namespace objects
} // namespace mln

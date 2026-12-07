#pragma once

#include <memory>
#include <optional>
#include <string>

namespace mln {

/// How the map draws 3D objects (`Map::setObjects`): street furniture, trees, sport props and signals, as the web
/// app's `ObjectLayer` draws them.
struct ObjectOptions {
    /// The model pack the web app serves (`web/public/models/objects.<hash>.pack`), as bytes. The apps bundle it.
    std::shared_ptr<const std::string> models;
    /// Barrelman's detail bundle: trees, tree rows, sport props, signals and crossings.
    std::string detailSourceID = "detail";
    /// Barrelman's street furniture.
    std::string furnitureSourceID = "furniture";
    /// The layer the objects are drawn under. Empty or missing: the style's `parchment:object-anchor` metadata, or the
    /// first symbol layer without it.
    std::string beforeLayerID;
    /// The night map's colours instead of the day's.
    bool dark = false;
    /// Whether the plants follow the year; off, each holds its signature look (summer, cherries in blossom).
    bool seasons = false;
    /// Where the plants' year stands, 0-1 from January 1st in the north (the web's `yearAt(day, latitude)`). Read only
    /// with `seasons` on.
    double year = 182.0 / 365;
    /// Below 1 the objects draw see-through and write no depth.
    float opacity = 1;

    bool operator==(const ObjectOptions&) const = default;
};

} // namespace mln

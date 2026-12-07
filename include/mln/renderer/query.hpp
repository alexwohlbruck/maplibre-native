#pragma once

#include <mln/style/filter.hpp>
#include <mln/util/geo.hpp>

#include <string>
#include <vector>
#include <optional>

namespace mln {

/**
 * Options for query rendered features.
 */
class RenderedQueryOptions {
public:
    RenderedQueryOptions(std::optional<std::vector<std::string>> layerIDs_ = std::nullopt,
                         std::optional<style::Filter> filter_ = std::nullopt)
        : layerIDs(std::move(layerIDs_)),
          filter(std::move(filter_)) {}

    /** layerIDs to include in the query */
    std::optional<std::vector<std::string>> layerIDs;

    std::optional<style::Filter> filter;
};

/**
 * Options for query source features
 */
class SourceQueryOptions {
public:
    SourceQueryOptions(std::optional<std::vector<std::string>> sourceLayers_ = std::nullopt,
                       std::optional<style::Filter> filter_ = std::nullopt,
                       std::optional<LatLngBounds> bounds_ = std::nullopt)
        : sourceLayers(std::move(sourceLayers_)),
          filter(std::move(filter_)),
          bounds(std::move(bounds_)) {}

    /// Required for VectorSource, ignored for GeoJSONSource
    std::optional<std::vector<std::string>> sourceLayers;

    std::optional<style::Filter> filter;

    /// Only the tiles over this area, and of them only the features whose geometry's bounding box meets it, are read:
    /// a query around a point costs a few tiles' features, not the whole source's.
    std::optional<LatLngBounds> bounds;
};

} // namespace mln

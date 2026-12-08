#pragma once

#include <mln/util/geojson.hpp>

#include <cstdint>

namespace mln {
namespace util {

/// A 64-bit hash of everything in the GeoJSON: geometry, ids and properties, with properties in any order. Equal data
/// gives equal hashes, so a source can skip data identical to what it holds.
uint64_t hashGeoJSON(const GeoJSON&);

} // namespace util
} // namespace mln

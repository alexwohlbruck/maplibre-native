#pragma once

#include <mln/util/geometry.hpp>

#include <functional>
#include <optional>

namespace mln {

/// Tile-local point (0..EXTENT) -> terrain elevation in metres (exaggeration applied).
using SymbolElevationFn = std::function<float(const Point<float>&)>;

/// Where a symbol stands: `offset` metres (`symbol-height-offset`) over the terrain when `ground`
/// (`symbol-height-anchor: ground`), over sea level otherwise.
struct SymbolHeight {
    float offset = 0.0f;
    bool ground = true;
};

/// The elevation a symbol is drawn at, for projecting it on the CPU as its vertex shader does.
class SymbolElevation {
public:
    SymbolElevation(const SymbolElevationFn* terrain, SymbolHeight height) {
        if (height.offset == 0.0f) {
            fn = height.ground ? terrain : nullptr;
        } else if (height.ground && terrain) {
            lifted = [terrain, offset = height.offset](const Point<float>& p) {
                return (*terrain)(p) + offset;
            };
            fn = &*lifted;
        } else {
            lifted = [offset = height.offset](const Point<float>&) {
                return offset;
            };
            fn = &*lifted;
        }
    }
    SymbolElevation(const SymbolElevation&) = delete;
    SymbolElevation& operator=(const SymbolElevation&) = delete;

    /// Null when the symbol is drawn at sea level.
    const SymbolElevationFn* get() const { return fn; }

private:
    std::optional<SymbolElevationFn> lifted;
    const SymbolElevationFn* fn = nullptr;
};

} // namespace mln

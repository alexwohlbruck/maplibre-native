#pragma once

#include <mln/map/objects.hpp>

#include <memory>
#include <optional>
#include <set>
#include <string>

namespace mln {

namespace objects {
class ModelLibrary;
} // namespace objects

namespace style {
class Style;
} // namespace style

/// Keeps an object layer in the style for each source that carries objects while objects are on, and mutes their flat
/// stand-ins (the web's `applyObjectLayer`). Runs on the map thread.
class ObjectsController {
public:
    static constexpr const char* detailLayerID = "parchment-objects-detail";
    static constexpr const char* furnitureLayerID = "parchment-objects-furniture";

    /// Reads the model pack when it changes; throws `std::runtime_error` when it cannot, leaving the objects off.
    void setOptions(std::optional<ObjectOptions>);
    const std::optional<ObjectOptions>& getOptions() const { return options; }

    /// Adds, updates or removes the layers and mutes or unmutes the flat stand-ins to match.
    void sync(style::Style&);

private:
    std::optional<ObjectOptions> options;
    std::shared_ptr<const objects::ModelLibrary> library;
    std::set<std::string> muted;
    bool syncing = false;
};

} // namespace mln

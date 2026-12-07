#pragma once

#include <mln/map/landmarks.hpp>

#include <memory>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mln {

namespace landmarks {
struct LandmarkScene;
} // namespace landmarks

namespace style {
class Style;
} // namespace style

/// Keeps the landmark layers in the style while landmarks are on (the web's `applyLandmarks`): one drawing the
/// placements, and one on each building source, read for the buildings a model covers. Runs on the map thread.
class LandmarksController {
public:
    static constexpr const char* layerID = "parchment-landmarks";
    static constexpr const char* buildingsLayerPrefix = "parchment-landmarks-buildings-";

    void setOptions(std::optional<LandmarkOptions>);
    const std::optional<LandmarkOptions>& getOptions() const { return options; }

    /// Adds, updates or removes the layers to match.
    void sync(style::Style&);

    const std::vector<std::string>& getCredits() const { return credits; }
    /// Returns whether they changed.
    bool setCredits(const std::vector<std::string>&);

private:
    std::optional<LandmarkOptions> options;
    std::shared_ptr<const LandmarkOptions> resolved;
    std::shared_ptr<landmarks::LandmarkScene> scene;
    std::vector<std::string> present;
    std::vector<std::string> credits;
    bool syncing = false;
    /// The style's revision the last sync left it at; unset once the options change
    std::optional<uint64_t> syncedRevision;
};

} // namespace mln

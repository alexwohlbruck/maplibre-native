#pragma once

#include <mln/objects/glb.hpp>

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace mln {
namespace objects {

/// The suffix the model build puts on every cheap variant.
inline constexpr std::string_view farSuffix = "-far";

/// The model a far variant stands in for; any other name is its own.
std::string_view nearOf(std::string_view model);

/// One model, parsed, with what the layer works out from its vertices once (the web's `ModelBuffers`).
struct Model {
    GlbModel glb;
    /// Whether this model is a solid, and so safe to draw with back faces culled.
    bool cullable = false;
    /// The widest horizontal extent, the extent along x, and the height, in model units.
    float width = 0;
    float length = 0;
    float height = 0;
    struct Part {
        /// Model-space y bounds and occlusion strength (`crownOcclusion`).
        std::array<float, 3> occlusion{0, 1, 0};
        /// Flutter amplitude, held x and run (`flutterOf`); amplitude 0 for a rigid part.
        std::array<float, 3> flutter{0, 0, 1};
    };
    std::vector<Part> parts;
};

/// Every model of the app's model pack (`objects.<hash>.pack`, the web's `public/models`), parsed.
class ModelLibrary {
public:
    /// Throws `std::runtime_error` when the pack or a model in it cannot be read.
    explicit ModelLibrary(std::shared_ptr<const std::string> pack);

    const Model* find(std::string_view name) const;
    bool has(std::string_view name) const { return find(name) != nullptr; }
    std::size_t size() const { return models.size(); }
    const std::shared_ptr<const std::string>& getPack() const { return pack; }

private:
    std::shared_ptr<const std::string> pack;
    std::unordered_map<std::string, Model> models;
};

/// Roles light passes through, left out of the shadows.
bool isSheer(std::string_view role);

/// Metres an object must stand to close in the ground round it.
inline constexpr double occludingHeight = 2.5;

} // namespace objects
} // namespace mln

#include <mln/objects/models.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>

namespace mln {
namespace objects {

namespace {

/// Models that are not solids (`models.json` false): culling them would open holes.
bool isSolid(std::string_view name) {
    static const std::set<std::string_view, std::less<>> open{
        "catenary-wires", "escalator", "pole-conductor", "power-busbar", "power-conductor", "stairs"};
    const auto near = nearOf(name);
    return !open.contains(near) && !near.ends_with("-bare");
}

const std::set<std::string_view, std::less<>>& canopy() {
    static const std::set<std::string_view, std::less<>> roles{
        "foliage", "needles", "frond", "shrub", "twigs", "blossom"};
    return roles;
}

constexpr float crownOcclusion = 0.18f;

/// Roles that flutter in the wind, by amplitude as a share of the model's height.
float flutterAmplitude(std::string_view role) {
    return role == "pennant" ? 0.035f : 0.0f;
}

} // namespace

std::string_view nearOf(std::string_view model) {
    return model.ends_with(farSuffix) ? model.substr(0, model.size() - farSuffix.size()) : model;
}

bool isSheer(std::string_view role) {
    return role == "twigs";
}

ModelLibrary::ModelLibrary(std::shared_ptr<const std::string> pack_)
    : pack(std::move(pack_)) {
    if (!pack) throw std::runtime_error("no model pack");
    for (const auto& [name, bytes] : unpackModels(*pack)) {
        Model model;
        try {
            model.glb = parseGlb(bytes);
        } catch (const std::exception& e) {
            throw std::runtime_error(name + ": " + e.what());
        }
        model.cullable = isSolid(name);
        const bool far = name.ends_with(farSuffix);
        for (const auto& p : model.glb.primitives) {
            float low = std::numeric_limits<float>::infinity(), high = -low;
            float minX = low, maxX = high;
            for (std::size_t i = 0; i + 2 < p.position.size(); i += 3) {
                const float x = p.position[i], y = p.position[i + 1], z = p.position[i + 2];
                model.width = std::max({model.width, 2 * std::abs(x), 2 * std::abs(z)});
                model.length = std::max(model.length, 2 * std::abs(x));
                model.height = std::max(model.height, y);
                low = std::min(low, y);
                high = std::max(high, y);
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
            }
            Model::Part part;
            if (canopy().contains(p.material)) part.occlusion = {low, high, crownOcclusion};
            if (const float amplitude = far ? 0 : flutterAmplitude(p.material); amplitude > 0) {
                part.flutter = {amplitude, minX, std::max(maxX - minX, 1e-4f)};
            }
            model.parts.push_back(part);
        }
        models.emplace(name, std::move(model));
    }
}

const Model* ModelLibrary::find(std::string_view name) const {
    const auto it = models.find(std::string(name));
    return it == models.end() ? nullptr : &it->second;
}

} // namespace objects
} // namespace mln

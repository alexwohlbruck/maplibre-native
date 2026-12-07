#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace mln {
namespace objects {

/// One triangle primitive of a model, in the model's own space (node transforms applied).
struct GlbPrimitive {
    std::vector<float> position; // xyz per vertex
    std::vector<float> normal;   // xyz per vertex; zero where the file has none
    std::vector<uint32_t> index;
    /// The material's name, which is how a role travels (`bark`, `foliage`, ...)
    std::string material;
    std::array<float, 4> color{1, 1, 1, 1};
};

struct GlbModel {
    std::vector<GlbPrimitive> primitives;
    std::array<float, 3> min{};
    std::array<float, 3> max{};
};

/// The web's `parseGlb` for static models: node transforms, `POSITION` and `NORMAL` as vec3, indices, and a material
/// name and base colour per primitive. Throws `std::runtime_error` with the web's messages on anything else.
GlbModel parseGlb(std::string_view bytes);

/// The web's `unpackModels`: a pack's files by name, each a view into `pack`.
std::map<std::string, std::string_view> unpackModels(std::string_view pack);

} // namespace objects
} // namespace mln

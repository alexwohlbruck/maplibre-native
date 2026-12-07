#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace mln {
namespace objects {

using GlbMatrix = std::array<double, 16>;

/// A base-colour texture's image, as the file holds it.
struct GlbImage {
    std::string bytes;
    std::string mimeType;
};

/// One triangle primitive of a model, in the model's own space (node transforms applied), or in its moving node's
/// space when it moves (`node`).
struct GlbPrimitive {
    std::vector<float> position; // xyz per vertex
    std::vector<float> normal;   // xyz per vertex; zero where the file has none
    std::vector<uint32_t> index;
    /// `TEXCOORD_0`, uv per vertex; empty without
    std::vector<float> uv;
    /// `_FLOODLIGHT`, a float per vertex; empty without
    std::vector<float> floodlight;
    std::optional<GlbImage> image;
    /// The material's name, which is how a role travels (`bark`, `foliage`, `window`, ...)
    std::string material;
    std::array<float, 4> color{1, 1, 1, 1};
    std::string alphaMode = "OPAQUE";
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    /// The moving node it is drawn with, or -1
    int node = -1;
};

/// The first clip's rigid node motion (the web's `readAnimation`).
struct GlbAnimation {
    enum class Path { Translation, Rotation, Scale };
    struct Node {
        int parent = -1;
        std::optional<GlbMatrix> matrix;
        std::array<double, 3> translation{0, 0, 0};
        std::array<double, 4> rotation{0, 0, 0, 1};
        std::array<double, 3> scale{1, 1, 1};
    };
    struct Channel {
        int node = 0;
        Path path = Path::Translation;
        bool step = false;
        std::vector<float> times;
        std::vector<float> values;
    };
    double duration = 0;
    std::vector<Node> nodes;
    std::vector<Channel> channels;
    std::set<int> joints;
};

struct GlbModel {
    std::vector<GlbPrimitive> primitives;
    std::array<float, 3> min{};
    std::array<float, 3> max{};
    std::optional<GlbAnimation> animation;
};

/// The web's `parseGlb`: node transforms, `POSITION` and `NORMAL` as vec3, indices, a material name, base colour,
/// alpha and sidedness per primitive, `TEXCOORD_0`, `_FLOODLIGHT` and an embedded base-colour image. With
/// `animation`, the first clip's rigid node motion, its moving primitives left in their node's frame. Throws
/// `std::runtime_error` with the web's messages on anything else.
GlbModel parseGlb(std::string_view bytes, bool animation = false);

/// The web's `poseGlb`: every moving node's matrix to the model's space `seconds` into the clip, looped; column-major.
std::map<int, std::array<float, 16>> poseGlb(const GlbAnimation&, double seconds);

/// The web's `unpackModels`: a pack's files by name, each a view into `pack`.
std::map<std::string, std::string_view> unpackModels(std::string_view pack);

} // namespace objects
} // namespace mln

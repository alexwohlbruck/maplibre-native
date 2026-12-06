#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mln {
namespace decks {

/// Mercator x, y.
using Point = std::array<double, 2>;

struct Bounds {
    double minX;
    double minY;
    double maxX;
    double maxY;
};

enum class WayKind : uint8_t {
    Road,
    Rail,
    Path
};

/// A run of bridge ways solved as one deck (the web's `Chain`).
struct Chain {
    std::vector<Point> points;
    int32_t layer;
    double width;
    WayKind kind;
    std::optional<double> zoom;
    std::optional<Bounds> tile;
    std::optional<std::string> road;
    std::array<bool, 2> grounded;
    std::array<double, 2> edges;
    std::optional<std::array<std::vector<double>, 2>> sides;
    std::optional<std::array<double, 4>> caps;
};

/// A drawn segment of a deck's top: four corners as mercator x, y and metres up.
using Top = std::array<std::array<double, 3>, 4>;

/// A solved deck as things are laid on it (the web's `DeckSurface`).
struct DeckSurface {
    std::vector<Point> points;
    std::vector<double> z;
    std::vector<double> d;
    double width;
    std::optional<Bounds> bounds;
    std::optional<std::vector<double>> bias;
    std::optional<std::vector<double>> low;
    std::optional<std::vector<double>> ground;
    std::optional<std::vector<double>> lift;
    std::optional<WayKind> kind;
    std::optional<std::array<std::vector<Point>, 2>> edges;
    std::optional<std::vector<Top>> tops;
    bool sidewalks;
    bool roofed;
};

struct Stand {
    Chain chain;
    DeckSurface surface;
};

/// A way near a deck, and its half width in metres.
struct UnderWay {
    std::vector<Point> points;
    double half;
    Bounds bounds;
};

/// Index offsets where a mesh's paint, rails and routes begin.
struct MeshRanges {
    uint32_t paintFrom;
    uint32_t railsFrom;
    uint32_t routesFrom;
};

/// One vertex as the deck shader reads it, whatever version the mesh was baked in.
struct DeckVertex {
    std::array<float, 3> position;
    /// x, y, z read normalised (byte / 127); w is 0.
    std::array<int8_t, 4> normal;
    /// Palette slots: the colour at street zoom, below it, then two unused.
    std::array<uint8_t, 4> slots;
    /// Metres the vertex is drawn toward the eye.
    float bias;
    /// For a painted line's vertex, the way out from the line's middle (mercator units a metre) and its half width.
    std::array<float, 3> spread;
    /// Metres per unit of terrain exaggeration past 1 the vertex rises; 0 in an unlifted mesh.
    float lift;
};
static_assert(sizeof(DeckVertex) == 40);

struct DeckMesh {
    uint32_t version;
    Point origin;
    MeshRanges ranges;
    /// False for version 1, which has no lift stream and is drawn exaggerated as a whole.
    bool lifted;
    std::vector<DeckVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Stand> stands;
    std::vector<UnderWay> under;
    std::vector<UnderWay> tracks;
};

/// Whether a name is a content-addressed mesh file: 64 lowercase hex digits and `.brm`.
bool isMeshFile(std::string_view);

/// Decodes a `BRM1` mesh, versions 1 to 3. Throws `std::runtime_error` on anything malformed.
DeckMesh decodeMesh(std::span<const uint8_t>);

/// Bytes the mesh takes once uploaded.
std::size_t gpuBytes(const DeckMesh&);

} // namespace decks
} // namespace mln

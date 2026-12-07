#pragma once

#include <mln/map/landmarks.hpp>
#include <mln/objects/glb.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mln {
class GeometryTileFeature;

namespace landmarks {

using RGB = std::array<float, 3>;

/// A landmark with windows stands among the extrusions; anything else (a ride, a bridge, a statue) keeps more of its own
/// paint.
enum class Kind { Building, Other };

/// How a landmark joins one flavor of the map (the web's `LandmarkFlavor`).
struct Flavor {
    std::vector<RGB> palette;
    std::array<float, 2> harmony; // by kind
    float harmonyFloor;
    float harmonyNeutral;
    std::array<float, 2> lift;
    std::array<float, 2> tone;
    /// The facades' glass rgb and mix, window light rgb and glow, night and lit scale (the web's `FACADE_FLAVOR`).
    RGB glass;
    float glassMix;
    RGB windowLight;
    float windowGlow;
    float night;
    float litScale;
    LandmarkSurfaces surfaces;
};

/// The web's `landmarkFlavor(flavor)`, with the app's surfaces when it hands them over.
Flavor flavorOf(bool dark, const std::optional<LandmarkSurfaces>& surfaces = std::nullopt);

/// The default surfaces of a flavor (the web's `basemapSurfaces`).
LandmarkSurfaces defaultSurfaces(bool dark);

/// The palette colour a landmark with this 0-1 seed is pulled toward.
const RGB& paletteFor(const Flavor&, double seed);

/// A 0-1 value stable per landmark (FNV-1a of the id, the web's `seedOf`).
double seedOf(std::string_view id);

/// How the draw shader treats a material (the web's `ROLE`).
enum Role : int {
    Plain = 0,
    Window = 1,
    Lamp = 2,
    Wire = 3,
    FineWire = 4,
    Neon = 5,
    Foliage = 6,
    Bark = 7,
    Grass = 8,
    Path = 9,
    PathCasing = 10
};

bool isWindow(std::string_view material);
bool isLamp(std::string_view material);
bool isNeon(std::string_view material);
bool isWire(std::string_view material);
bool isFineWire(std::string_view material);
/// Whether objects stand on a material: a model's lawns and walkways.
bool isStandable(std::string_view material);
int materialRole(std::string_view material);
/// The map's colour for a material it paints, or the model's own.
RGB materialColor(std::string_view material, const RGB& own, const LandmarkSurfaces&);

struct Emission {
    RGB glow;
    float intensity;
};
std::optional<Emission> materialEmission(std::string_view material, bool night);

/// Floodlit stone at night (the web's `FLOODLIGHT`), the pooled light at a lit door and a lit sign's glow.
inline constexpr float floodlightStrength = 0.75f, floodlightRoof = 0.5f, floodlightRelief = 0.35f;
RGB floodlightColor();
RGB entranceGlowColor();
inline constexpr float entranceGlowOpacity = 0.45f;
inline constexpr float neonGain = 1.3f, neonLift = 0.04f, neonEdge = 0.7f;

/// More than any real building has doors.
inline constexpr std::size_t maxEntrances = 32;

/// One placement (the web's `Landmark`).
struct Landmark {
    std::string id;
    std::string name;
    std::string model;
    double lng = 0, lat = 0;
    double bearing = 0;
    double scale = 1;
    double elevation = 0;
    double minzoom = 14;
    struct Detail {
        std::string model;
        double zoom;
    };
    std::optional<Detail> detail;
    std::vector<std::array<float, 3>> entrances;
    std::vector<std::string> replaces;
    std::optional<std::string> attribution;
};

/// A placement off a tile feature, at a lng/lat, or nothing when it is not one that can be drawn.
std::optional<Landmark> parseLandmark(const GeometryTileFeature&, double lng, double lat);
bool isModelName(std::string_view);

/// The credits to show for the landmarks drawn: each once, sorted, as the web's `report` lists them.
std::vector<std::string> creditList(const std::vector<const Landmark*>& drawn);

/// What a building piece's verdict depends on (the web's `placementKey`).
std::string placementKey(const Landmark&);

/// A model's plan extent, in its own metres: glTF x east, z south.
struct Footprint {
    double minX, maxX, minZ, maxZ;
};

/// What a model covers in plan (the web's `landmark-coverage.ts`).
struct Coverage {
    Footprint bounds;
    double cell;
    int cols, rows;
    std::vector<int32_t> sums;
};

Coverage planCoverage(const objects::GlbModel&, const std::map<int, std::array<float, 16>>* pose);
bool coveredNear(const Coverage&, double x, double z, double tol);

using Ring = std::vector<std::array<double, 2>>;
/// Whether a building lies wholly on what a landmark model covers in plan.
bool insideFootprint(const Landmark&, const Coverage&, const std::vector<Ring>& rings);

std::array<double, 2> lngLatToModel(const Landmark&, double lng, double lat);
std::array<double, 2> modelToLngLat(const Landmark&, double x, double z);

/// Samples per side of the grid the ground under a landmark is read on.
inline constexpr int groundGridSize = 7;
std::vector<std::array<double, 2>> groundGrid(const Landmark&, const Footprint&);

/// Primitives drawn together (the web's `PrimitiveBatch`).
inline constexpr std::size_t maxBatchMaterials = 16;
struct Batch {
    std::vector<const objects::GlbPrimitive*> primitives;
    std::vector<float> position;
    std::vector<float> normal;
    std::vector<float> uv; // empty unless a single primitive with one
    std::vector<uint32_t> index;
    std::vector<float> material;
    std::vector<float> floodlight; // empty when nothing in the batch is
    float opacity = 1;
};
float opacityOf(const objects::GlbPrimitive&);
std::vector<Batch> batchPrimitives(const std::vector<objects::GlbPrimitive>&);

/// The web's `landmark-ground.ts`.
using Contact = std::array<double, 3>;
struct ModelGround {
    bool follows = false;
    double offset = 0;
    bool operator==(const ModelGround&) const = default;
};
std::vector<Contact> groundContacts(const std::vector<objects::GlbPrimitive>&, const Footprint&);
ModelGround modelGround(const std::vector<Contact>&, const std::vector<double>& raw, double scale);
struct Grounded {
    double lowest;
    double offset;
    std::vector<float> ground;
};
Grounded groundModel(const std::vector<double>& heights,
                     double exaggeration,
                     const ModelGround&,
                     double scale,
                     double sink,
                     const std::vector<double>& raw = {},
                     const std::vector<double>& under = {});
inline constexpr double groundSinkMetres = 0.3;
double groundSink(const ModelGround&, bool terrain);
struct ElevationGround {
    double groundAt;
    double floor;
};
ElevationGround elevationGround(double elevation, double scale, bool terrain);

/// The ground a model lays down, for objects to stand on (the web's `landmark-surfaces.ts`).
struct StandingSurface {
    double minX, minZ, cell;
    int cols, rows;
    std::vector<float> triangles;
    std::vector<std::vector<uint32_t>> cells;
};
std::optional<StandingSurface> standingSurface(const std::vector<objects::GlbPrimitive>&);
std::optional<double> surfaceHeight(const StandingSurface&, double x, double z);

/// The lawns and walkways the drawn landmarks lay down, for objects to stand on (the web's `LandmarkLayer.standOn`).
/// Published by the drawing landmark layer each time it changes, read by the object layers.
struct GroundSurfaces {
    struct Entry {
        Landmark landmark;
        /// The model's origin, in the terrain's metres
        double origin = 0;
        std::shared_ptr<const StandingSurface> surface;
    };
    std::vector<Entry> entries;
    /// Changes whenever what `standOn` answers does
    std::string key;

    /// The highest lawn or walkway over a point, in the terrain's metres, or nullopt
    std::optional<double> standOn(double lng, double lat) const;
};

/// A lit sign's glow (the web's `neon-halos.ts`).
struct Halo {
    std::array<double, 3> centre, u, v, color;
    double margin;
    double strength;
    bool billboard;
};
inline constexpr std::size_t haloFloats = 15;
inline constexpr float neonHaloOpacity = 0.2f;
std::vector<Halo> neonHalos(const std::vector<objects::GlbPrimitive>&);
std::vector<float> packHalos(const std::vector<Halo>&);
std::array<std::array<double, 3>, 3> principalAxes(std::array<std::array<double, 3>, 3> matrix);

/// The light a landmark throws at night (the web's `landmark-lights.ts`), as `light_pools::poolFloats` per pool in
/// model space: a pool on the ground under each lamp on a post and each lit sign, and a glow round each bulb.
std::vector<float> landmarkPools(const std::vector<objects::GlbPrimitive>&, const std::vector<Halo>&);
std::vector<float> landmarkGlows(const std::vector<objects::GlbPrimitive>&);

/// Landmarks taller than this are floodlit at their crown at night, over this share of their height.
inline constexpr double crownMinHeight = 120;
inline constexpr double crownShare = 0.08;
/// Metres from a door's glow's centre to where it fades out.
inline constexpr float glowRadius = 2.5f;

} // namespace landmarks
} // namespace mln

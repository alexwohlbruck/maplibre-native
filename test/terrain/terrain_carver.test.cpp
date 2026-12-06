#include <mln/test/float_elevation.hpp>
#include <mln/test/util.hpp>

#include <mln/geometry/dem_data.hpp>
#include <mln/terrain/terrain_carver.hpp>

using namespace mln::terrain;
using mln::CanonicalTileID;
using mln::DEMData;
using mln::PremultipliedImage;
using mln::Tileset;
using mln::test::FloatElevation;

namespace {

constexpr Bounds world{.minX = 0, .minY = 0, .maxX = 1, .maxY = 1};

/// A carving over `bounds` that writes `metres` at pixel (0, 0), recording the order it ran in
class Writes final : public Carving {
public:
    Writes(double metres_, std::vector<double>& log_, Bounds bounds_ = world)
        : Carving(bounds_),
          metres(metres_),
          log(log_) {}

    bool carve(Elevation& tile, const CanonicalTileID&) const override {
        log.push_back(metres);
        tile.set(0, 0, metres);
        return true;
    }

private:
    const double metres;
    std::vector<double>& log;
};

CarvingPtr writes(double metres, std::vector<double>& log, Bounds bounds = world) {
    return std::make_shared<const Writes>(metres, log, bounds);
}

FloatElevation tile() {
    return {4, 2, [](int32_t, int32_t) {
                return 20.0;
            }};
}

} // namespace

TEST(TerrainCarver, CarvesEveryOwnersShapesLowestRankFirst) {
    TerrainCarver carver;
    std::vector<double> log;
    carver.set("tunnels", {{"cut", writes(5, log)}}, {.rank = 1, .focus = false, .widens = false});
    carver.set("landmarks", {{"fill", writes(15, log)}}, {});
    auto ground = tile();
    EXPECT_TRUE(carver.getCarvings()->carve(ground, {14, 1, 1}));
    EXPECT_EQ(log, (std::vector<double>{15, 5}));
    EXPECT_EQ(carver.size(), 2u);
}

TEST(TerrainCarver, KeepsOneOwnersShapesWhenAnothersChangeOrGo) {
    TerrainCarver carver;
    std::vector<double> log;
    const Bounds there{.minX = 0.5, .minY = 0.5, .maxX = 0.6, .maxY = 0.6};
    carver.set("tunnels", {{"cut", writes(5, log)}}, {.rank = 1, .focus = false, .widens = false});
    carver.set("landmarks", {{"fill", writes(15, log, there)}}, {});
    const auto before = carver.getCarvings();
    carver.clear("landmarks");
    EXPECT_EQ(carver.size(), 1u);
    // Only the ground under what went is parsed afresh, so the rest keeps its carving
    EXPECT_EQ(carver.getCarvings()->changedSince(before.get()), std::vector<Bounds>{there});
    auto ground = tile();
    carver.getCarvings()->carve(ground, {14, 1, 1});
    EXPECT_EQ(log, (std::vector<double>{5}));
}

TEST(TerrainCarver, AWidenedShapeChangesOnlyTheGroundItSpans) {
    TerrainCarver carver;
    std::vector<double> log;
    const Bounds small{.minX = 0.2, .minY = 0.2, .maxX = 0.4, .maxY = 0.4};
    const Bounds large{.minX = 0.1, .minY = 0.1, .maxX = 0.5, .maxY = 0.5};
    const TerrainCarver::Options widens{.rank = 0, .focus = false, .widens = true};
    carver.set("indoor", {{"small", writes(1, log, small)}}, widens);
    const auto before = carver.getCarvings();
    carver.set("indoor", {{"large", writes(1, log, large)}}, widens);
    for (const auto& changed : carver.getCarvings()->changedSince(before.get())) EXPECT_TRUE(large.covers(changed));
    carver.set("indoor", {}, widens);
    EXPECT_TRUE(carver.getCarvings()->empty());
}

TEST(TerrainCarver, TheSameKeysAgainChangeNothing) {
    TerrainCarver carver;
    std::vector<double> log;
    int changes = 0;
    carver.setChangeCallback([&] { changes++; });
    carver.set("landmarks", {{"fill", writes(15, log)}}, {});
    const auto first = carver.getCarvings();
    carver.set("landmarks", {{"fill", writes(16, log)}}, {});
    EXPECT_EQ(carver.getCarvings(), first);
    EXPECT_EQ(changes, 1);
    carver.clear("nobody");
    EXPECT_EQ(changes, 1);
}

TEST(TerrainCarver, AsksForFinerTerrainOnlyForTheOwnersThatWantItUnderEach) {
    TerrainCarver carver;
    std::vector<double> log;
    const Bounds there{.minX = 0.5, .minY = 0.5, .maxX = 0.6, .maxY = 0.6};
    carver.set("landmarks", {{"fill", writes(15, log)}}, {});
    EXPECT_TRUE(carver.getCarvings()->getFocusAreas().empty());
    carver.set("tunnels", {{"cut", writes(5, log, there)}}, {.rank = 1, .focus = true, .widens = false});
    EXPECT_EQ(carver.getCarvings()->getFocusAreas(), std::vector<Bounds>{there});
    EXPECT_TRUE(carver.getCarvings()->focuses({4, 8, 8}));
    EXPECT_FALSE(carver.getCarvings()->focuses({4, 1, 1}));
    carver.clear("tunnels");
    EXPECT_TRUE(carver.getCarvings()->getFocusAreas().empty());
}

TEST(TerrainCarver, CarvesOnlyTheCarvingsThatReachATile) {
    TerrainCarver carver;
    std::vector<double> log;
    carver.set("tunnels",
               {{"west", writes(5, log, {.minX = 0.1, .minY = 0.1, .maxX = 0.2, .maxY = 0.2})},
                {"east", writes(6, log, {.minX = 0.8, .minY = 0.1, .maxX = 0.9, .maxY = 0.2})}},
               {});
    auto ground = tile();
    EXPECT_TRUE(carver.getCarvings()->carve(ground, {2, 3, 0}));
    EXPECT_EQ(log, (std::vector<double>{6}));
    EXPECT_FALSE(carver.getCarvings()->carve(ground, {2, 1, 3}));
}

TEST(TerrainCarver, ReadsAndWritesMetresThroughTheTilesOwnEncoding) {
    for (const auto encoding : {Tileset::RasterEncoding::Terrarium, Tileset::RasterEncoding::Mapbox}) {
        PremultipliedImage image({4, 4});
        DEMData dem(image, encoding);
        const auto revision = dem.getContentRevision();
        TerrainCarver carver;
        std::vector<double> seen;
        class Reads final : public Carving {
        public:
            explicit Reads(std::vector<double>& seen_)
                : Carving(world),
                  seen(seen_) {}
            bool carve(Elevation& t, const CanonicalTileID&) const override {
                t.set(1, 1, 7.25);
                seen.push_back(t.get(1, 1));
                t.set(-2, -2, 900);
                return true;
            }

        private:
            std::vector<double>& seen;
        };
        carver.set("landmarks", {{"fill", std::make_shared<const Reads>(seen)}}, {});
        EXPECT_TRUE(carver.getCarvings()->carve(dem, {14, 1, 1}));
        ASSERT_EQ(seen.size(), 1u);
        EXPECT_NEAR(seen[0], 7.25, encoding == Tileset::RasterEncoding::Mapbox ? 0.06 : 1e-6);
        EXPECT_NE(dem.getContentRevision(), revision);
        EXPECT_EQ(dem.getMaxElevation(), 7) << "the range widens for a pixel inside the tile";
        EXPECT_NEAR(dem.getElevation(-2, -2), 900, 0.05) << "the border is carved too";
    }
}

TEST(TerrainCarver, EveryDEMStartsWithItsOwnContentRevision) {
    PremultipliedImage image({4, 4});
    const DEMData a(image, Tileset::RasterEncoding::Terrarium);
    const DEMData b(image, Tileset::RasterEncoding::Terrarium);
    EXPECT_NE(a.getContentRevision(), b.getContentRevision());
}

TEST(TerrainCarver, GainingFocusChangesTheGroundUnderTheCarving) {
    TerrainCarver carver;
    std::vector<double> log;
    const Bounds there{.minX = 0.5, .minY = 0.5, .maxX = 0.6, .maxY = 0.6};
    const auto cut = writes(5, log, there);
    carver.set("tunnels", {{"cut", cut}}, {});
    const auto before = carver.getCarvings();
    carver.set("tunnels", {{"focused cut", cut}}, {.rank = 0, .focus = true, .widens = false});
    EXPECT_EQ(carver.getCarvings()->changedSince(before.get()), (std::vector<Bounds>{there, there}));
}

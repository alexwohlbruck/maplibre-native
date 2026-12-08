#include <mln/test/util.hpp>

#include <mln/objects/lines.hpp>
#include <mln/objects/planting.hpp>
#include <mln/tile/geojson_tile_data.hpp>

using namespace mln;
using namespace mln::objects;

// Expected values are the web app's own (`forest.ts`, `areas.ts`, `planting.ts`, `solar.ts`, `lines.ts`), run with bun.

namespace {

bool hasCrown(const std::string&) {
    return true;
}

} // namespace

TEST(ObjectPlanting, ForestTreesMatchTheWeb) {
    const auto tree = forestTree(-73.99, 40.726, 123456, 234567, {}, std::nullopt, std::string("mixed"), hasCrown);
    EXPECT_EQ(tree.model, "tree-broadleaf-d");
    EXPECT_NEAR(tree.height, 18.38808122673072, 1e-9);
    EXPECT_NEAR(tree.spread, 26.49525292475082, 1e-9);
    EXPECT_NEAR(tree.heading, 5.190425673697475, 1e-9);
    EXPECT_NEAR(tree.shade, 0.9029345744848251, 1e-12);
    EXPECT_NEAR(tree.tint, 0.4114647360984236, 1e-12);

    const auto pine = forestTree(
        -73.99, 40.726, 123457, 234567, {.sparse = true, .level = 1.5}, std::string("Pinus"), std::nullopt, hasCrown);
    EXPECT_EQ(pine.model, "tree-pine-a");
    EXPECT_NEAR(pine.height, 47.224277548207134, 1e-9);
    EXPECT_NEAR(pine.spread, 96.81802330686321, 1e-9);
}

TEST(ObjectPlanting, AreasMatchTheWeb) {
    const auto box = areaObject("shrubbery", -73.99, 40.726, 1000, 2000, std::string("box"));
    ASSERT_TRUE(box);
    EXPECT_EQ(box->model, "shrub-box");
    EXPECT_EQ(box->height, 1);
    EXPECT_EQ(box->spread, 1.5);
    EXPECT_EQ(box->heading, 0);

    const auto scrub = areaObject("scrub", -73.99, 40.726, 1001, 2000, std::nullopt);
    ASSERT_TRUE(scrub);
    EXPECT_EQ(scrub->model, "shrub-b");
    EXPECT_NEAR(scrub->height, 1.4985092513263225, 1e-12);
    EXPECT_NEAR(scrub->spread, 2.212213520756636, 1e-12);

    EXPECT_FALSE(areaObject("solar", -73.99, 40.726, 0, 0, std::nullopt));
}

TEST(ObjectPlanting, PlantMatchesTheWeb) {
    const double m = mercatorMetre;
    const double x0 = mercX(-73.99), y0 = 0.37;
    const Ring ring{{x0, y0}, {x0 + 200 * m, y0}, {x0 + 200 * m, y0 + 150 * m}, {x0, y0 + 150 * m}, {x0, y0}};
    const auto points = plant({ring}, {x0 - 1, y0 - 1, x0 + 1, y0 + 1}, nullptr, {13, 13, 0.8});
    ASSERT_EQ(points.size(), 169u);
    EXPECT_EQ(std::ranges::count_if(points, [](const auto& p) { return p.interior; }), 77);
    EXPECT_NEAR(points[0].lng, -73.98996907324471, 1e-11);
    EXPECT_NEAR(points[0].lat, 42.32469934024081, 1e-11);
    EXPECT_EQ(points[0].i, 907767);
    EXPECT_EQ(points[0].j, 1140597);

    EXPECT_TRUE(keeps(1024, 2048, 2.3));
    EXPECT_TRUE(keeps(1025, 2048, 0.4));
    EXPECT_EQ(latticeLevel(1024, 2048), 10);
    EXPECT_NEAR(falloff(3, 10), 2.7369655941662066, 1e-12);
}

TEST(ObjectPlanting, SolarRowsMatchTheWeb) {
    const Ring ring{{mercX(-73.99), mercY(40.726)},
                    {mercX(-73.988), mercY(40.726)},
                    {mercX(-73.988), mercY(40.727)},
                    {mercX(-73.99), mercY(40.727)},
                    {mercX(-73.99), mercY(40.726)}};
    const auto rows = solarRows({{ring}}, {0, 0, 1, 1}, nullptr);
    ASSERT_EQ(rows.size(), 180u);
    EXPECT_NEAR(rows[0].lng, -73.98989191516243, 1e-10);
    EXPECT_NEAR(rows[0].lat, 40.726966679153634, 1e-10);
    EXPECT_NEAR(rows[0].length, 16.701938237603624, 1e-8);
}

TEST(ObjectLines, PlacementsMatchTheWeb) {
    const std::vector<std::vector<LngLat>> line{{{-73.992, 40.7278}, {-73.987, 40.7278}, {-73.985, 40.729}}};

    const auto catenary = placeLine("catenary", line, std::nullopt);
    ASSERT_EQ(catenary.size(), 45u);
    EXPECT_EQ(catenary[0].model, "catenary-wires");
    EXPECT_NEAR(catenary[0].lng, -73.99188636363637, 1e-12);
    EXPECT_NEAR(*catenary[0].length, 19.15127645261339, 1e-9);
    EXPECT_EQ(catenary.back().model, "catenary-mast");
    EXPECT_NEAR(catenary.back().lng, -73.98503522583472, 1e-11);
    EXPECT_NEAR(catenary.back().lat, 40.72897886449916, 1e-11);
    EXPECT_NEAR(catenary.back().bearing, 51.62943422050387, 1e-9);

    const auto fence = placeLine("fence", line, std::nullopt);
    ASSERT_EQ(fence.size(), 36u);
    std::vector<double> posts;
    for (const auto& p : fence) {
        if (!p.length) posts.push_back(p.bearing);
    }
    ASSERT_EQ(posts.size(), 3u);
    EXPECT_NEAR(posts[1], 70.81471711025193, 1e-9);

    const auto wall = lineInstance("wall", Value(std::string("2.4")), placeLine("wall", line, std::nullopt)[0]);
    EXPECT_EQ(wall.height, 2.4);
    EXPECT_EQ(wall.spread, 1);
    EXPECT_NEAR(*wall.length, 19.15127645261339, 1e-9);
    EXPECT_NEAR(wall.heading, 0, 1e-12);
    EXPECT_NEAR(wall.shade, 1.019405829673633, 1e-12);
}

namespace {

std::shared_ptr<const GeometryTileData> squareTile() {
    mapbox::feature::feature_collection<int16_t> features;
    features.emplace_back(mapbox::geometry::polygon<int16_t>{{{0, 0}, {100, 0}, {100, 100}, {0, 100}, {0, 0}}});
    features.emplace_back(mapbox::geometry::polygon<int16_t>{{{200, 200}, {300, 200}, {300, 300}, {200, 300}, {200, 200}}});
    return std::make_shared<GeoJSONTileData>(std::move(features));
}

} // namespace

// A gather over a new set of drawn tiles takes the features of the tiles drawn before from the last cache, with the
// geometry they read, and reads only the new tiles.
TEST(ObjectGather, TilesStillDrawnKeepTheirFeaturesAcrossCaches) {
    const auto a = squareTile(), b = squareTile(), c = squareTile();
    const CanonicalTileID ia{16, 1, 1}, ib{16, 2, 1}, ic{16, 3, 1};
    const auto gatherOver = [](std::vector<GatherTile> tiles, std::shared_ptr<FeatureCache> cache) {
        return Gather{.tiles = {{ObjectSource::Basemap, std::move(tiles)}}, .view = {}, .cache = std::move(cache), .read = nullptr};
    };
    auto first = std::make_shared<FeatureCache>();
    const auto before = gatherOver({{ia, 16, a}, {ib, 16, b}}, first);
    const auto& read = before.features(ObjectSource::Basemap, "landcover");
    ASSERT_EQ(read.size(), 4u);
    const auto* rings = &read[0].polygons();

    auto second = std::make_shared<FeatureCache>();
    second->previous = first;
    const auto after = gatherOver({{ia, 16, a}, {ic, 16, c}}, second);
    const auto& kept = after.features(ObjectSource::Basemap, "landcover");
    ASSERT_EQ(kept.size(), 4u);
    EXPECT_EQ(&kept[0].polygons(), rings) << "tile a's first feature keeps the polygons it read";
    EXPECT_EQ(kept[0].tile, ia);
    EXPECT_EQ(kept[2].tile, ic);
    EXPECT_FALSE(kept[2].polygonsRead) << "tile c is read afresh";

    // New data at a tile already drawn is read again
    const auto a2 = squareTile();
    auto third = std::make_shared<FeatureCache>();
    third->previous = second;
    const auto updated = gatherOver({{ia, 16, a2}}, third);
    EXPECT_FALSE(updated.features(ObjectSource::Basemap, "landcover")[0].polygonsRead);
}

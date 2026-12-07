#include <mln/test/util.hpp>

#include <mln/tile/feature_area_index.hpp>
#include <mln/tile/geojson_tile_data.hpp>

using namespace mln;

namespace {

mapbox::feature::feature<int16_t> point(int16_t x, int16_t y) {
    return {mapbox::geometry::point<int16_t>{x, y}};
}

mapbox::feature::feature<int16_t> line(std::initializer_list<mapbox::geometry::point<int16_t>> points) {
    return {mapbox::geometry::line_string<int16_t>(points)};
}

} // namespace

// The features whose bounding box meets the area, in layer order, whichever cells they reach into
TEST(FeatureAreaIndex, FindsWhatMeetsTheAreaInLayerOrder) {
    const GeoJSONTileData data(mapbox::feature::feature_collection<int16_t>{
        point(100, 100),
        line({{0, 4000}, {8191, 4000}}),
        point(4100, 4100),
        point(-50, 300),
        point(8300, 8300),
    });
    const FeatureAreaIndex index(*data.getLayer({}));

    EXPECT_EQ((std::vector<std::size_t>{0}), index.query({50, 50, 150, 150}));
    EXPECT_EQ((std::vector<std::size_t>{1, 2}), index.query({4000, 3900, 4200, 4200}));
    EXPECT_EQ((std::vector<std::size_t>{1}), index.query({7000, 3990, 7010, 4010})) << "a line meets far from its ends";
    EXPECT_EQ((std::vector<std::size_t>{3}), index.query({-100, 250, -10, 350})) << "in the tile's buffer";
    EXPECT_EQ((std::vector<std::size_t>{4}), index.query({8250, 8250, 8400, 8400}));
    EXPECT_TRUE(index.query({2000, 2000, 2100, 2100}).empty());
    EXPECT_EQ((std::vector<std::size_t>{0, 1, 2, 3, 4}), index.query({-200, -200, 9000, 9000}));
}

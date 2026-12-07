#include <mln/test/util.hpp>

#include <mln/decks/deck_geometry.hpp>
#include <mln/terrain/road_beds.hpp>

using namespace mln::terrain;
using mln::PropertyMap;
using mln::decks::mercator;

namespace {

const std::vector<Point> line{mercator(-74, 40.7), mercator(-73.999, 40.7)};

} // namespace

TEST(RoadBeds, FillsTheCarriagewayUpToItsFloorComingDownJustPastItsEdge) {
    const auto fill = bedCarving({.key = "bed:1:0", .points = line, .floor = {17, 18}, .half = 5});
    EXPECT_TRUE(fill.fill);
    const Point middle{(line[0][0] + line[1][0]) / 2, line[0][1]};
    const auto off = [&](double m) {
        return Point{middle[0], middle[1] + m / metresPerUnit(middle[1])};
    };
    ASSERT_TRUE(carvedAt(fill, off(4)));
    EXPECT_NEAR(*carvedAt(fill, off(4)), 17.5, 1e-5);
    ASSERT_TRUE(carvedAt(fill, off(5.25)));
    EXPECT_NEAR(*carvedAt(fill, off(5.25)), 17.25, 1e-5);
    EXPECT_FALSE(carvedAt(fill, off(6)));
}

TEST(RoadBeds, ParsesAServedBedAndRejectsOneThatDoesNotHoldTogether) {
    PropertyMap props{{"kind", std::string("bed")},
                      {"id", uint64_t(7)},
                      {"line", std::string("-740000000,407000000;10000,0")},
                      {"floor", std::string("170,180")},
                      {"left_edge", 5.0}};
    const auto bed = parseBed(props);
    ASSERT_TRUE(bed);
    EXPECT_EQ(bed->key, "7");
    ASSERT_EQ(bed->points.size(), 2u);
    EXPECT_NEAR(bed->points[0][0], line[0][0], 1e-12);
    EXPECT_NEAR(bed->points[1][0], line[1][0], 1e-12);
    EXPECT_NEAR(bed->points[1][1], line[1][1], 1e-12);
    EXPECT_EQ(bed->floor, (std::vector<double>{17, 18}));
    EXPECT_EQ(bed->half, 5);

    auto cut = props;
    cut["kind"] = std::string("road");
    EXPECT_FALSE(parseBed(cut));
    auto short_ = props;
    short_["floor"] = std::string("170");
    EXPECT_FALSE(parseBed(short_));
    auto narrow = props;
    narrow["left_edge"] = 0.0;
    EXPECT_FALSE(parseBed(narrow));
}

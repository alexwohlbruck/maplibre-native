#include <mln/test/util.hpp>

#include <mln/renderer/buckets/fill_extrusion_bucket.hpp>
#include <mln/shaders/layer_ubo.hpp>
#include <mln/util/constants.hpp>

#include <mln/test/stub_geometry_tile_feature.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <memory>

using namespace mln;

namespace {

// A polygon with one closed ring, as the tile worker hands it to the bucket.
GeometryCollection closedSquare(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    GeometryCollection polygon;
    polygon.push_back({{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}});
    return polygon;
}

std::unique_ptr<FillExtrusionBucket> buildBucket(
    GeometryCollection geometry, style::FillExtrusionGroundType ground = style::FillExtrusionGroundType::Footprint) {
    FillExtrusionBucket::PossiblyEvaluatedLayoutProperties layout;
    layout.get<style::FillExtrusionGround>() = ground;
    auto bucket = std::make_unique<FillExtrusionBucket>(
        layout, std::map<std::string, Immutable<style::LayerProperties>>{}, 17.0f, 1);
    StubGeometryTileFeature feature{FeatureType::Polygon, std::move(geometry)};
    bucket->addFeature(feature, feature.getGeometries(), {}, {}, 0, CanonicalTileID{17, 0, 0});
    return bucket;
}

std::array<int16_t, 2> centroidOf(const FillExtrusionBucket& bucket, std::size_t i) {
    const auto& vertex = bucket.vertices.at(i);
#if MLN_USE_FILL_EXTRUSION_INSTANCING
    return {vertex.a3[0], vertex.a3[1]};
#else
    return {vertex.a4[0], vertex.a4[1]};
#endif
}

// A square ring that runs the other way round, so that it is a hole in a polygon whose outer ring is a
// closedSquare.
GeometryCoordinates closedHole(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    return {{x0, y0}, {x0, y1}, {x1, y1}, {x1, y0}, {x0, y0}};
}

// The number of walls the bucket draws, given the number of ring vertices it was given. A wall takes four
// vertices of its own, except with instancing, where every ring vertex is one wall that is either drawn or
// marked as discarded.
std::size_t wallCount(const FillExtrusionBucket& bucket, [[maybe_unused]] std::size_t ringVertices) {
#if MLN_USE_FILL_EXTRUSION_INSTANCING
    std::size_t walls = 0;
    for (std::size_t i = 0; i < bucket.vertices.elements(); ++i) {
        // The last vertex of a ring has no wall, and is marked as discarded too.
        if ((bucket.vertices.at(i).a2[0] & 1) == 0) ++walls;
    }
    return walls;
#else
    return (bucket.vertices.elements() - ringVertices) / 4;
#endif
}

} // namespace

// Every vertex of a polygon carries its terrain anchor (fill_extrusion::terrainAnchor): the centre of its bounds on
// the 8-unit grid, with the reach of its half extents (500: 2^6 grid cells) in the low bits.
TEST(FillExtrusionBucket, VerticesCarryTheTerrainAnchor) {
    const auto bucket = buildBucket(closedSquare(0, 0, 1000, 1000));

    ASSERT_GT(bucket->vertices.elements(), 0u);
    for (std::size_t i = 0; i < bucket->vertices.elements(); ++i) {
        EXPECT_EQ((std::array<int16_t, 2>{496 + 6, 496 + 6}), centroidOf(*bucket, i)) << "vertex " << i;
    }
}

TEST(FillExtrusionBucket, StandingAtTheCenterCarriesNoReach) {
    const auto bucket = buildBucket(closedSquare(0, 0, 1000, 1000), style::FillExtrusionGroundType::Center);

    ASSERT_GT(bucket->vertices.elements(), 0u);
    EXPECT_EQ((std::array<int16_t, 2>{496, 496}), centroidOf(*bucket, 0));
}

// A polygon is drawn by the one tile that holds the centre of its bounds, so its pieces in other tiles' buffers are
// not drawn twice.
TEST(FillExtrusionBucket, PolygonIsDrawnByTheTileHoldingItsCentre) {
    const auto extent = static_cast<int16_t>(util::EXTENT);
    EXPECT_EQ(0u, buildBucket(closedSquare(1000, extent + 100, 2000, extent + 2048))->vertices.elements());
    EXPECT_EQ(0u, buildBucket(closedSquare(1000, -2048, 2000, -100))->vertices.elements());
    EXPECT_EQ(0u, buildBucket(closedSquare(1000, extent - 100, 2000, extent + 2048))->vertices.elements());
    EXPECT_GT(buildBucket(closedSquare(1000, extent - 2048, 2000, extent + 100))->vertices.elements(), 0u);
    EXPECT_GT(buildBucket(closedSquare(1000, 1000, 2000, 2000))->vertices.elements(), 0u);
}

// Each vertex takes its polygon's lowest and highest ground; a layer standing at the anchor has its highest ground
// one clearance under its lowest, so nothing raises its roofs.
TEST(FillExtrusionBucket, GroundIsReadPerPolygon) {
    const auto slope = [](double x, double y) {
        return static_cast<float>(x + 2 * y);
    };
    const auto bucket = buildBucket(closedSquare(0, 0, 1000, 1000));
    EXPECT_TRUE(bucket->updateGround(slope));
    const auto& ground = *bucket->sharedGround;
    ASSERT_EQ(bucket->vertices.elements(), ground.elements());
    // Reach 8 * 2^6 = 512 around (496, 496)
    for (std::size_t i = 0; i < ground.elements(); ++i) {
        EXPECT_EQ((std::array<float, 2>{-16.0f - 32.0f, 1008.0f + 2016.0f}), ground.at(i).a1) << "vertex " << i;
    }

    const auto level = buildBucket(closedSquare(0, 0, 1000, 1000), style::FillExtrusionGroundType::Center);
    level->updateGround(slope);
    EXPECT_EQ((std::array<float, 2>{1488.0f, 1488.0f - 2.0f}), level->sharedGround->at(0).a1);
}

// The ground is written again, and the bucket's ground revision moves, only when a polygon's ground moved by a
// centimetre or more.
TEST(FillExtrusionBucket, GroundIsRewrittenOnlyWhereItMoved) {
    const auto bucket = buildBucket(closedSquare(0, 0, 1000, 1000));
    EXPECT_TRUE(bucket->updateGround([](double, double) { return 100.0f; }));
    const auto revision = bucket->groundRevision;
    EXPECT_FALSE(bucket->updateGround([](double, double) { return 100.005f; }));
    EXPECT_EQ(revision, bucket->groundRevision);
    EXPECT_EQ(100.0f, bucket->sharedGround->at(0).a1[0]);
    EXPECT_TRUE(bucket->updateGround([](double, double) { return 100.02f; }));
    EXPECT_EQ(revision + 1, bucket->groundRevision);
    EXPECT_EQ(100.02f, bucket->sharedGround->at(0).a1[0]);
}

// A hole that lies wholly outside the tile is in the buffer: it has no walls.
TEST(FillExtrusionBucket, NoWallsOnAHoleWhollyOutsideTheTile) {
    auto polygon = closedSquare(1000, 1000, 9000, 9000);
    polygon.push_back(closedHole(8300, 3000, 8600, 3300));
    // Only the four walls of the outer ring.
    EXPECT_EQ(4u, wallCount(*buildBucket(std::move(polygon)), 10));

    // The same hole inside the tile has its four walls.
    auto inside = closedSquare(1000, 1000, 9000, 9000);
    inside.push_back(closedHole(3000, 3000, 3300, 3300));
    EXPECT_EQ(8u, wallCount(*buildBucket(std::move(inside)), 10));
}

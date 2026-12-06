#include <mln/test/util.hpp>

#include <mln/tunnels/portal_mesh.hpp>

#include <cmath>
#include <numbers>

using namespace mln::tunnels;
using mln::PropertyMap;
using mln::Value;
namespace terrain = mln::terrain;

namespace {

// About a metre in mercator units at New York's latitude
constexpr double M = 1 / 30400000.0;
constexpr double originY = 0.3761;
constexpr double originX = 0.2944;

/// A point `east` and `north` metres from the origin
Point at(double east, double north = 0) {
    return {originX + east * M, originY - north * M};
}

/// A line with points added so no segment is longer than `step` metres (the web's `densify`)
std::vector<Point> densify(const std::vector<Point>& points, double step) {
    std::vector<Point> out{points[0]};
    for (std::size_t i = 1; i < points.size(); i++) {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        const double metres = std::hypot(b[0] - a[0], b[1] - a[1]) * terrain::metresPerUnit((a[1] + b[1]) / 2);
        const int n = std::max(1, static_cast<int>(std::ceil(metres / step)));
        for (int k = 1; k <= n; k++) out.push_back({a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n});
    }
    return out;
}

struct Fixture {
    std::vector<Point> points;
    std::size_t portal;
    Cut cut;
};

/// A portal at the origin, its road running out east and its bore 40 m in to the west: dug 2.4 m below flat ground
/// at 10 m, climbing back to it at a road's grade
Fixture portalFixture() {
    const auto outside = densify({at(120), at(0)}, 3);
    auto points = outside;
    const auto inside = densify({at(0), at(-40)}, 3);
    points.insert(points.end(), inside.begin() + 1, inside.end());
    const std::size_t portal = outside.size() - 1;
    const auto d = along(points);
    std::vector<double> floor;
    for (std::size_t i = 0; i < points.size(); i++) {
        floor.push_back(i > portal ? 7.6 : std::min(10.0, 7.6 + 0.06 * (d[portal] - d[i])));
    }
    const std::size_t open = portal - 15;
    std::vector<double> wall;
    for (std::size_t i = 0; i < points.size(); i++) {
        wall.push_back(i > portal ? floor[i] + 5.4 : i <= open ? floor[i] : std::max(10.0, floor[i]));
    }
    return {points,
            portal,
            Cut{.floor = floor, .walls = {wall, wall}, .open = open, .crown = 13, .headroom = 4.6, .base = 7.6}};
}

PropertyMap props() {
    return {
        {"id", std::string("road:1,2")},
        {"kind", std::string("road")},
        {"at", uint64_t{2}},
        {"open", uint64_t{1}},
        {"left_edge", 3.5},
        {"right_edge", uint64_t{4}},
        {"line", std::string("-808340000,352250000;-1000,0;-1000,0;-1000,0")},
        {"floor", std::string("2000,1990,1980,1980")},
        {"wall_left", std::string("2000,2010,2034,2034")},
        {"wall_right", std::string("2000,2012,2034,2034")},
        {"crown", 203.4},
        {"headroom", 4.6},
        {"base", uint64_t{198}},
        {"piers", std::string("-5,5")},
        {"face", std::string("0.6,0.8")},
    };
}

PropertyMap with(PropertyMap p, const std::string& key, const Value& v) {
    p[key] = v;
    return p;
}

PropertyMap without(PropertyMap p, const std::string& key) {
    p.erase(key);
    return p;
}

const PortalColors colors{.surface = {1, 0, 0}, .concrete = {0, 1, 0}, .parapet = {0, 0, 1}, .bore = {1, 1, 0}};

struct Built {
    PortalMesh out;
    Fixture fixture;
};

Built build(std::optional<Point> face = std::nullopt,
            std::array<double, 2> edges = {4, 4},
            std::vector<std::array<double, 2>> piers = {}) {
    Built built{{}, portalFixture()};
    const auto& f = built.fixture;
    portalMesh(f.points, f.portal, edges, f.cut, {0, 0}, colors, built.out, face, piers);
    return built;
}

/// How far each corner of the mouth lies off the line through the portal along `dir`, in metres
double offLine(const PortalMesh& out, const Point& p, const Point& dir) {
    double off = 0;
    for (std::size_t i = 0; i < out.mouth.position.size(); i += 3) {
        off = std::max(
            off, std::abs((out.mouth.position[i] - p[0]) * dir[1] - (out.mouth.position[i + 1] - p[1]) * dir[0]) / M);
    }
    return off;
}

struct Vertex {
    Vertex3 p;
    Vertex3 n;
};

/// Each vertex of a colour, with its position and normal
std::vector<Vertex> vertices(const Mesh& m, const Rgb& color) {
    std::vector<Vertex> found;
    for (std::size_t i = 0; i < m.color.size(); i += 3) {
        if (m.color[i] == color[0] && m.color[i + 1] == color[1] && m.color[i + 2] == color[2]) {
            found.push_back({{m.position[i], m.position[i + 1], m.position[i + 2]},
                             {m.normal[i], m.normal[i + 1], m.normal[i + 2]}});
        }
    }
    return found;
}

} // namespace

TEST(TunnelParseCut, ReadsAServedCut) {
    const auto cut = parseCut(props());
    ASSERT_TRUE(cut);
    ASSERT_EQ(4u, cut->points.size());
    EXPECT_LT(cut->points[1][0], cut->points[0][0]);
    EXPECT_EQ((std::vector<double>{200, 199, 198, 198}), cut->cut.floor);
    EXPECT_NEAR(201.2, cut->cut.walls[1][1], 0.05);
    EXPECT_EQ((std::vector<std::array<double, 2>>{{-0.5, 0.5}}), cut->piers);
    EXPECT_EQ((Point{0.6, 0.8}), *cut->face);
    EXPECT_EQ((std::array<double, 2>{3.5, 4}), cut->edges);
}

TEST(TunnelParseCut, LeavesOutACutThatDoesNotHoldTogether) {
    EXPECT_FALSE(parseCut(with(props(), "floor", std::string("2000,1990"))));
    EXPECT_FALSE(parseCut(with(props(), "open", uint64_t{2})));
    EXPECT_FALSE(parseCut(with(props(), "kind", std::string("canal"))));
}

TEST(TunnelParseCut, TakesNoPiersOrFaceWhereNoneAreServed) {
    const auto cut = parseCut(without(without(props(), "piers"), "face"));
    ASSERT_TRUE(cut);
    EXPECT_TRUE(cut->piers.empty());
    EXPECT_FALSE(cut->face);
}

TEST(TunnelPortalMesh, TheWallsFaceTheRoad) {
    const auto [out, fixture] = build();
    // The road runs along originY, so each wall faces back across it
    std::vector<Vertex> walls;
    for (const auto& v : vertices(out.walls, colors.concrete)) {
        if (std::abs(v.n[2]) < 0.01 && std::abs(v.n[1]) > 0.9) walls.push_back(v);
    }
    ASSERT_FALSE(walls.empty());
    for (const auto& v : walls) {
        EXPECT_EQ(std::signbit(v.n[1]), !std::signbit(v.p[1] - originY));
    }
}

TEST(TunnelPortalMesh, TheHeadwallRunsAlongAWallMappedALittleAskewAcrossTheBore) {
    const double angle = 80 * std::numbers::pi / 180;
    const Point face{std::cos(angle), std::sin(angle)};
    const auto [out, fixture] = build(face, {1, 1});
    EXPECT_LT(offLine(out, fixture.points[fixture.portal], face), 0.01);
}

TEST(TunnelPortalMesh, StandsSquareWhenTheMappedWallIsTooFarAskew) {
    const double angle = std::numbers::pi / 4;
    const auto [out, fixture] = build(Point{std::cos(angle), std::sin(angle)});
    EXPECT_LT(offLine(out, fixture.points[fixture.portal], {0, 1}), 0.01);
}

TEST(TunnelPortalMesh, TheMouthStandsAcrossTheRoadFromTheFloorToTheBoresRoof) {
    const auto [out, fixture] = build();
    double top = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < out.mouth.position.size(); i += 3) {
        EXPECT_LT(std::abs(out.mouth.position[i] - fixture.points[fixture.portal][0]), 0.01 * M);
        top = std::max(top, out.mouth.position[i + 2] * terrain::metresPerUnit(originY));
    }
    EXPECT_NEAR(fixture.cut.floor[fixture.portal] + fixture.cut.headroom, top, 0.05);
}

TEST(TunnelPortalMesh, APierSplitsTheMouthInTwoAndStandsInTheHeadwall) {
    const auto [out, fixture] = build(std::nullopt, {8, 8}, {{-0.5, 0.5}});
    // North of the road is its left; each mouth corner lies outside the pier
    for (std::size_t i = 1; i < out.mouth.position.size(); i += 3) {
        EXPECT_GE(std::abs((originY - out.mouth.position[i]) / M), 0.49);
    }
    EXPECT_EQ(4u, out.mouth.position.size() / 9);
    std::size_t pier = 0;
    for (const auto& v : vertices(out.walls, colors.concrete)) {
        if (std::abs((originY - v.p[1]) / M) <= 0.51) pier++;
    }
    EXPECT_GT(pier, 0u);
}

#include "deck_surface_fixture.hpp"

#include <mln/decks/route_overlay.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>

using namespace mln::decks;
using namespace mln::decks::fixture;

namespace {

const Point origin{0.25, 0.4};
const double scale = 1 / metresPerUnit(origin[1]);

Point at(double x, double y = 0) {
    return {origin[0] + x * scale, origin[1] + y * scale};
}

const DeckSurface deck = testSurface({at(0), at(100)}, {10, 10});
const std::vector<const DeckSurface*> surfaces{&deck};

/// Metres east of the deck's start.
double measure(double lng, double, double) {
    return (lng - unmercator(at(0))[0]) / 360 / scale;
}

RouteLine route(std::vector<Point> points) {
    return {.points = std::move(points), .measure = {}, .offset = 0, .rides = {}};
}

RouteLine measuredRoute(std::vector<Point> points) {
    RouteLine line = route(std::move(points));
    line.measure = measure;
    return line;
}

} // namespace

TEST(RouteOverlay, ClipsALongNavigationRouteToTheLoadedBridgeBeforeDensifyingIt) {
    std::vector<RouteVertex> mesh;
    routeOverlay(mesh, {route({at(-1'000'000), at(1'000'000)})}, surfaces, origin);
    EXPECT_GT(mesh.size(), 0u);
    EXPECT_LT(mesh.size() * 3, 2000u);
    for (const auto& v : mesh) {
        for (const float c : v.position) EXPECT_TRUE(std::isfinite(c));
    }
    std::vector<RouteVertex> absent;
    routeOverlay(absent, {route({at(1000), at(1100)})}, surfaces, origin);
    EXPECT_TRUE(absent.empty());
}

TEST(RouteOverlay, CarriesEachVertexsMetresAlongAMeasuredRouteAndMinusOneAlongAnUnmeasuredOne) {
    std::vector<RouteVertex> measuredMesh;
    routeOverlay(measuredMesh, {measuredRoute({at(10), at(90)})}, surfaces, origin);
    ASSERT_FALSE(measuredMesh.empty());
    const auto [low, high] = std::minmax_element(
        measuredMesh.begin(), measuredMesh.end(), [](const auto& a, const auto& b) { return a.along < b.along; });
    EXPECT_NEAR(low->along, 10, 0.5);
    EXPECT_NEAR(high->along, 90, 0.5);

    std::vector<RouteVertex> plain;
    routeOverlay(plain, {route({at(10), at(90)})}, surfaces, origin);
    ASSERT_FALSE(plain.empty());
    EXPECT_TRUE(std::all_of(plain.begin(), plain.end(), [](const auto& v) { return v.along == -1; }));
}

TEST(RouteOverlay, ARouteCrossingUnderOrOverADeckIsNotLaidOnIt) {
    std::vector<RouteVertex> mesh;
    RouteLine line = route({at(50, -60), at(50, 60)});
    line.measure = [](double, double, double) {
        return 0.0;
    };
    const auto laid = routeOverlay(mesh, {line}, surfaces, origin);
    EXPECT_TRUE(mesh.empty());
    ASSERT_EQ(laid.size(), 1u);
    EXPECT_TRUE(laid[0].empty());
}

TEST(RouteOverlay, AMeasuredRouteReportsTheStretchItWasLaidOver) {
    std::vector<RouteVertex> mesh;
    const auto laid = routeOverlay(mesh, {measuredRoute({at(10), at(90)})}, surfaces, origin);
    ASSERT_EQ(laid.size(), 1u);
    ASSERT_FALSE(laid[0].empty());
    EXPECT_NEAR(laid[0][0][0], 10, 0.5);
    EXPECT_NEAR(laid[0][0][1], 90, 0.5);
}

TEST(RouteOverlay, ARouteDrawnAgainstItsMeasureReportsTheWholeStretchItWasLaidOver) {
    std::vector<RouteVertex> mesh;
    const auto laid = routeOverlay(mesh, {measuredRoute({at(90), at(10)})}, surfaces, origin);
    ASSERT_EQ(laid.size(), 1u);
    ASSERT_FALSE(laid[0].empty());
    EXPECT_NEAR(laid[0][0][0], 10, 0.5);
    EXPECT_NEAR(laid[0][0][1], 90, 0.5);
}

TEST(RouteOverlay, ARouteRidesTheDeckOnlyWhereItMay) {
    std::vector<RouteVertex> mesh;
    RouteLine line = measuredRoute({at(10), at(90)});
    line.rides = [](double s) {
        return s < 50;
    };
    const auto spans = routeOverlay(mesh, {line}, surfaces, origin)[0];
    ASSERT_EQ(spans.size(), 1u);
    EXPECT_LE(spans[0][1], 50);
}

TEST(RouteOverlay, TheRouteIsLaidBesideItsLineByItsOffsetToTheRightOfTravel) {
    std::vector<RouteVertex> mesh;
    RouteLine line = route({at(10), at(90)});
    line.offset = 2;
    routeOverlay(mesh, {line}, surfaces, origin);
    ASSERT_FALSE(mesh.empty());
    const double sum = std::accumulate(
        mesh.begin(), mesh.end(), 0.0, [](double total, const auto& v) { return total + v.position[1]; });
    EXPECT_NEAR(sum / static_cast<double>(mesh.size()) / scale, 2, 0.05);
}

TEST(RouteOverlay, EachCornerLiesOnTheDrawnTopUnderIt) {
    DeckSurface tilted = testSurface({at(0), at(100)}, {10, 10});
    // The left edge 0.6 m higher than the right: 5 cm a metre across the deck
    for (auto& top : *tilted.tops) {
        top[0][2] += 0.3;
        top[3][2] += 0.3;
        top[1][2] -= 0.3;
        top[2][2] -= 0.3;
    }
    std::vector<RouteVertex> mesh;
    routeOverlay(mesh, {route({at(10), at(90)})}, {&tilted}, origin);
    ASSERT_FALSE(mesh.empty());
    for (const auto& v : mesh) {
        const double across = v.position[1] / scale;
        const double lift = v.slots[0] == 16 ? 0.06 : 0.08;
        EXPECT_NEAR(v.position[2] / scale, 10 + 0.05 * across + lift, 1e-3) << across;
    }
}

TEST(RouteOverlay, MatchesTheWebMeshAndSpansForMeasuredRoutes) {
    const mln::JSDocument golden = readGolden("route_overlay.json");
    const Point goldenOrigin = readPoint(golden["origin"]);
    const double start = golden["start"].GetDouble();
    const double goldenScale = golden["scale"].GetDouble();
    std::vector<DeckSurface> decks;
    for (const auto& s : golden["surfaces"].GetArray()) decks.push_back(readSurface(s));
    std::vector<const DeckSurface*> pointers;
    for (const auto& d : decks) pointers.push_back(&d);

    std::vector<RouteLine> lines;
    for (const auto& l : golden["lines"].GetArray()) {
        RouteLine line = route(readPoints(l["points"]));
        line.offset = l["offset"].GetDouble();
        if (l["measured"].GetBool()) {
            line.measure = [=](double lng, double, double) {
                return (lng - start) / 360 / goldenScale;
            };
        }
        if (!l["ridesBelow"].IsNull()) {
            line.rides = [below = l["ridesBelow"].GetDouble()](double s) {
                return s < below;
            };
        }
        lines.push_back(std::move(line));
    }

    std::vector<RouteVertex> mesh;
    const auto laid = routeOverlay(mesh, lines, pointers, goldenOrigin);

    const auto& spans = golden["spans"];
    ASSERT_EQ(laid.size(), spans.Size());
    for (rapidjson::SizeType l = 0; l < spans.Size(); l++) {
        ASSERT_EQ(laid[l].size(), spans[l].Size()) << l;
        for (rapidjson::SizeType k = 0; k < spans[l].Size(); k++) {
            EXPECT_TRUE(close(laid[l][k][0], spans[l][k][0].GetDouble())) << l << ":" << k;
            EXPECT_TRUE(close(laid[l][k][1], spans[l][k][1].GetDouble())) << l << ":" << k;
        }
    }

    const auto& expected = golden["mesh"];
    ASSERT_EQ(mesh.size() * 3, expected["position"].Size());
    for (rapidjson::SizeType i = 0; i < mesh.size(); i++) {
        const RouteVertex& v = mesh[i];
        SCOPED_TRACE(i);
        for (rapidjson::SizeType c = 0; c < 3; c++) {
            EXPECT_TRUE(close(v.position[c], expected["position"][i * 3 + c].GetDouble())) << c;
            EXPECT_TRUE(close(v.spread[c], expected["spread"][i * 3 + c].GetDouble())) << c;
        }
        const auto material = static_cast<uint8_t>(expected["color"][i * 3].GetInt());
        EXPECT_EQ(v.slots, (std::array<uint8_t, 4>{material, material, 0, 0}));
        EXPECT_EQ(v.normal, (std::array<int8_t, 4>{0, 0, 127, 0}));
        EXPECT_TRUE(close(v.along, expected["color"][i * 3 + 1].GetDouble()));
        EXPECT_TRUE(close(v.bias, expected["bias"][i].GetDouble()));
        EXPECT_TRUE(close(v.lift, expected["lift"][i].GetDouble()));
    }
}

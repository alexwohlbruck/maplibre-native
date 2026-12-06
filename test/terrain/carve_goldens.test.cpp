#include <mln/test/float_elevation.hpp>
#include <mln/test/util.hpp>

#include <mln/terrain/footprint_carve.hpp>
#include <mln/terrain/pad.hpp>
#include <mln/util/io.hpp>
#include <mln/util/rapidjson.hpp>

#include <cmath>
#include <map>

using namespace mln::terrain;
using mln::CanonicalTileID;
using mln::JSDocument;
using mln::JSValue;
namespace util = mln::util;
using mln::test::FloatElevation;

namespace {

// test/fixtures/terrain_carving/carve_tile.json is the web's carveTile and carvePads (parchment
// web/src/lib/map-terrain) run on the same sample tile: every pixel they changed, and its height after
const JSDocument& goldens() {
    static const JSDocument* const document = [] {
        auto* parsed = new JSDocument();
        parsed->Parse<0>(util::read_file("test/fixtures/terrain_carving/carve_tile.json").c_str());
        return parsed;
    }();
    return *document;
}

std::vector<double> numbers(const JSValue& array) {
    std::vector<double> out;
    for (const auto& value : array.GetArray()) out.push_back(value.GetDouble());
    return out;
}

std::vector<Point> points(const JSValue& array) {
    std::vector<Point> out;
    for (const auto& p : array.GetArray()) out.push_back({p[0].GetDouble(), p[1].GetDouble()});
    return out;
}

Sides sides(const JSValue& array) {
    return {array[0].GetDouble(), array[1].GetDouble()};
}

Footprint footprintOf(const JSValue& f) {
    return footprint(points(f["points"]),
                     numbers(f["floor"]),
                     {numbers(f["top"][0]), numbers(f["top"][1])},
                     sides(f["inner"]),
                     sides(f["shoulder"]),
                     sides(f["outer"]),
                     f["fill"].GetBool());
}

FloatElevation sampleTile() {
    return {64, 2, [](int32_t x, int32_t y) {
                return 30 + 0.15 * x - 0.08 * y + 3 * std::sin(x / 7.0) * std::cos(y / 5.0);
            }};
}

const JSValue& goldenCase(const std::string& name) {
    for (const auto& c : goldens()["cases"].GetArray()) {
        if (name == c["name"].GetString()) return c;
    }
    throw std::runtime_error("no golden case " + name);
}

void expectGolden(const std::string& name, const std::function<bool(Elevation&, const CanonicalTileID&)>& carve) {
    const auto& tileJSON = goldens()["tile"];
    const CanonicalTileID id(
        static_cast<uint8_t>(tileJSON["z"].GetInt()), tileJSON["x"].GetUint(), tileJSON["y"].GetUint());
    auto tile = sampleTile();
    const auto before = tile.data;
    const auto& golden = goldenCase(name);
    EXPECT_EQ(carve(tile, id), golden["changed"].GetBool()) << name;

    std::map<std::pair<int32_t, int32_t>, double> expected;
    for (const auto& pixel : golden["pixels"].GetArray()) {
        expected[{pixel[0].GetInt(), pixel[1].GetInt()}] = pixel[2].GetDouble();
    }
    size_t changed = 0;
    for (int32_t y = -2; y < 66; y++) {
        for (int32_t x = -2; x < 66; x++) {
            const size_t i = tile.index(x, y);
            const auto found = expected.find({x, y});
            if (tile.data[i] == before[i]) {
                EXPECT_EQ(found, expected.end()) << name << ": pixel " << x << ", " << y << " left alone";
                continue;
            }
            changed++;
            ASSERT_NE(found, expected.end()) << name << ": pixel " << x << ", " << y << " changed";
            EXPECT_NEAR(tile.data[i], found->second, 1e-3) << name << ": pixel " << x << ", " << y;
        }
    }
    EXPECT_EQ(changed, expected.size()) << name;
}

} // namespace

TEST(CarveGoldens, CutMatchesTheWeb) {
    const auto cut = footprintOf(goldens()["footprints"]["cut"]);
    expectGolden("cut",
                 [&](Elevation& tile, const CanonicalTileID& id) { return carveTile(tile, id, std::span(&cut, 1)); });
}

TEST(CarveGoldens, FillMatchesTheWeb) {
    const auto fill = footprintOf(goldens()["footprints"]["fill"]);
    expectGolden("fill",
                 [&](Elevation& tile, const CanonicalTileID& id) { return carveTile(tile, id, std::span(&fill, 1)); });
}

TEST(CarveGoldens, FillThenCutMatchesTheWeb) {
    const std::vector<Footprint> both{footprintOf(goldens()["footprints"]["fill"]),
                                      footprintOf(goldens()["footprints"]["cut"])};
    expectGolden("cut-and-fill", [&](Elevation& tile, const CanonicalTileID& id) { return carveTile(tile, id, both); });
}

TEST(CarveGoldens, PadMatchesTheWeb) {
    const auto& json = goldens()["pad"];
    const auto venue = pad(points(json["ring"]), json["height"].GetDouble(), json["edge"].GetDouble());
    EXPECT_NEAR(venue.reach, json["reach"].GetDouble(), 1e-9);
    expectGolden("pad",
                 [&](Elevation& tile, const CanonicalTileID& id) { return carvePads(tile, id, std::span(&venue, 1)); });
}

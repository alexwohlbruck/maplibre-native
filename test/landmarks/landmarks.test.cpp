#include <mln/test/util.hpp>
#include <mln/test/stub_geometry_tile_feature.hpp>

#include <mln/landmarks/landmarks.hpp>
#include <mln/util/io.hpp>
#include <mln/util/rapidjson.hpp>

#include <cmath>
#include <filesystem>

using namespace mln;
using namespace mln::landmarks;

namespace {

// The web app's own landmark code run on the render tests' models (scripts/parchment/landmark-web-values.ts).
const JSDocument& webValues() {
    static const auto document = [] {
        auto parsed = std::make_unique<JSDocument>();
        parsed->Parse<0>(util::read_file("test/fixtures/landmarks/web-values.json").c_str());
        return parsed;
    }();
    return *document;
}

objects::GlbModel modelOf(const std::string& file) {
    return objects::parseGlb(util::read_file("metrics/integration/models/landmarks/" + file), true);
}

Landmark placed(const std::string& file) {
    Landmark l;
    l.id = file;
    l.model = file;
    l.lng = -73.98;
    l.lat = 40.75;
    l.bearing = 29;
    l.scale = 1;
    return l;
}

std::vector<Ring> square(double half) {
    const double k = std::cos(40.75 * M_PI / 180) * 111320;
    Ring ring;
    for (const auto& [dx, dy] : std::vector<std::array<double, 2>>{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}}) {
        ring.push_back({-73.98 + dx * half / k, 40.75 + dy * half / 110574});
    }
    return {ring};
}

} // namespace

TEST(Landmark, ParsesAPlacementAsBarrelmanWritesIt) {
    const StubGeometryTileFeature feature{PropertyMap{
        {"id", std::string("nyc-chrysler")},
        {"name", std::string("Chrysler Building")},
        {"model", std::string("chrysler-building-low.e68a3b5bf6c1.glb")},
        {"bearing", 29.0},
        {"scale", 1.0},
        {"elevation", -4.5},
        {"minzoom", 13.0},
        {"detail", std::string("chrysler-building-detail.0123456789ab.glb")},
        {"detailzoom", 17.0},
        {"entrances", std::string("[[1,0,2],[3,0,\"x\"],[5,0,6]]")},
        {"replaces", std::string("way/1 node/2 bogus relation/3")},
        {"attribution", std::string("  CC-BY someone ")},
    }};
    const auto l = parseLandmark(feature, -73.97, 40.75);
    ASSERT_TRUE(l);
    EXPECT_EQ("nyc-chrysler", l->id);
    EXPECT_EQ(-4.5, l->elevation);
    EXPECT_EQ(13, l->minzoom);
    ASSERT_TRUE(l->detail);
    EXPECT_EQ(17, l->detail->zoom);
    EXPECT_EQ(2u, l->entrances.size());
    EXPECT_EQ((std::vector<std::string>{"way/1", "node/2", "relation/3"}), l->replaces);
    EXPECT_EQ("CC-BY someone", *l->attribution);

    // A model name that is not a content-addressed file is not drawn: it becomes part of a URL.
    const StubGeometryTileFeature unsafe{PropertyMap{{"id", std::string("x")}, {"model", std::string("../x.glb")}}};
    EXPECT_FALSE(parseLandmark(unsafe, 0, 0));
    // A detail model without its zoom is left out, and the low model kept.
    const StubGeometryTileFeature noZoom{PropertyMap{{"id", std::string("x")},
                                                     {"model", std::string("a.0123456789ab.glb")},
                                                     {"detail", std::string("b.0123456789ab.glb")}}};
    const auto low = parseLandmark(noZoom, 0, 0);
    ASSERT_TRUE(low);
    EXPECT_FALSE(low->detail);
    EXPECT_EQ(14, low->minzoom);
}

TEST(Landmark, RolesAndEmissions) {
    EXPECT_EQ(Window, materialRole("window-2"));
    EXPECT_EQ(Plain, materialRole("glass"));
    EXPECT_EQ(Lamp, materialRole("lamp"));
    EXPECT_EQ(Neon, materialRole("neon-coke-red"));
    EXPECT_EQ(FineWire, materialRole("wire-steel-fine"));
    EXPECT_EQ(Wire, materialRole("wire-steel"));
    EXPECT_EQ(PathCasing, materialRole("path-casing"));
    EXPECT_EQ(Path, materialRole("path-2"));
    EXPECT_EQ(Plain, materialRole("pathway"));
    EXPECT_TRUE(isStandable("grass-podium"));
    EXPECT_FALSE(isStandable("foliage"));
    EXPECT_FALSE(materialEmission("entrance", false));
    EXPECT_FLOAT_EQ(2.4f, materialEmission("entrance", true)->intensity);
    EXPECT_FLOAT_EQ(1, materialEmission("lamp-2", true)->intensity);
    const auto surfaces = defaultSurfaces(false);
    EXPECT_EQ(surfaces.grass, materialColor("grass-podium", {1, 0, 0}, surfaces));
    EXPECT_EQ((RGB{1, 0, 0}), materialColor("stone", {1, 0, 0}, surfaces));
}

TEST(Landmark, MatchesTheWebOnTheRenderTestModels) {
    const auto& models = webValues()["models"];
    ASSERT_GT(models.MemberCount(), 5u);
    for (const auto& entry : models.GetObject()) {
        const std::string file = entry.name.GetString();
        SCOPED_TRACE(file);
        const auto& web = entry.value;
        const auto glb = modelOf(file);
        for (int c = 0; c < 3; c++) {
            EXPECT_NEAR(web["min"][c].GetDouble(), glb.min[c], 1e-4);
            EXPECT_NEAR(web["max"][c].GetDouble(), glb.max[c], 1e-4);
        }
        ASSERT_EQ(web["primitives"].GetUint(), glb.primitives.size());
        for (std::size_t i = 0; i < glb.primitives.size(); i++) {
            EXPECT_EQ(web["nodes"][i].GetInt(), glb.primitives[i].node);
            EXPECT_EQ(web["roles"][i].GetInt(), materialRole(glb.primitives[i].material));
        }
        EXPECT_EQ(web["animated"].GetBool(), glb.animation.has_value());
        if (glb.animation) {
            const auto pose = objects::poseGlb(*glb.animation, 1.25);
            for (const auto& node : web["pose"].GetObject()) {
                const auto& matrix = pose.at(std::stoi(node.name.GetString()));
                for (int i = 0; i < 16; i++) EXPECT_NEAR(node.value[i].GetDouble(), matrix[i], 1e-4);
            }
        }

        std::map<int, std::array<float, 16>> rest;
        if (glb.animation) rest = objects::poseGlb(*glb.animation, 0);
        const auto coverage = planCoverage(glb, &rest);
        EXPECT_NEAR(web["coverage"]["cell"].GetDouble(), coverage.cell, 1e-5);
        EXPECT_EQ(web["coverage"]["cols"].GetInt(), coverage.cols);
        EXPECT_EQ(web["coverage"]["rows"].GetInt(), coverage.rows);
        EXPECT_EQ(web["coverage"]["covered"].GetInt(), coverage.sums.back());
        for (const auto& near : web["near"].GetArray()) {
            EXPECT_EQ(near[2].GetBool(), coveredNear(coverage, near[0].GetDouble(), near[1].GetDouble(), 1.5));
        }

        const Footprint footprint{glb.min[0], glb.max[0], glb.min[2], glb.max[2]};
        const auto contacts = groundContacts(glb.primitives, footprint);
        ASSERT_EQ(web["contacts"].Size(), contacts.size());
        for (std::size_t i = 0; i < contacts.size(); i++) {
            for (int c = 0; c < 3; c++) EXPECT_NEAR(web["contacts"][i][c].GetDouble(), contacts[i][c], 1e-5);
        }

        const auto batches = batchPrimitives(glb.primitives);
        ASSERT_EQ(web["batches"].Size(), batches.size());
        for (std::size_t i = 0; i < batches.size(); i++) {
            const auto& b = web["batches"][i];
            EXPECT_EQ(b["primitives"].GetUint(), batches[i].primitives.size());
            EXPECT_EQ(b["vertices"].GetUint(), batches[i].position.size() / 3);
            EXPECT_EQ(b["indices"].GetUint(), batches[i].index.size());
            EXPECT_NEAR(b["opacity"].GetDouble(), batches[i].opacity, 1e-6);
            EXPECT_EQ(b["floodlight"].GetBool(), !batches[i].floodlight.empty());
            EXPECT_EQ(b["uv"].GetBool(), !batches[i].uv.empty());
        }

        const auto surface = standingSurface(glb.primitives);
        for (const auto& sample : web["surface"].GetArray()) {
            const auto height = surface ? surfaceHeight(*surface, sample[0].GetDouble(), sample[1].GetDouble())
                                        : std::nullopt;
            if (sample[2].IsNull()) {
                EXPECT_FALSE(height);
            } else {
                ASSERT_TRUE(height);
                EXPECT_NEAR(sample[2].GetDouble(), *height, 1e-4);
            }
        }

        const auto halos = packHalos(neonHalos(glb.primitives));
        ASSERT_EQ(web["halos"].Size(), halos.size());
        for (std::size_t i = 0; i < halos.size(); i++) EXPECT_NEAR(web["halos"][i].GetDouble(), halos[i], 1e-3);

        const auto l = placed(file);
        EXPECT_EQ(web["inside"]["small"].GetBool(), insideFootprint(l, coverage, square(2)));
        EXPECT_EQ(web["inside"]["large"].GetBool(), insideFootprint(l, coverage, square(400)));
        const auto grid = groundGrid(l, footprint);
        for (int i = 0; i < 3; i++) {
            EXPECT_NEAR(web["grid"][i][0].GetDouble(), grid[i][0], 1e-8);
            EXPECT_NEAR(web["grid"][i][1].GetDouble(), grid[i][1], 1e-8);
        }
        EXPECT_EQ(std::string(web["key"].GetString()), placementKey(l));
    }
}

TEST(Landmark, GroundMatchesTheWeb) {
    for (const auto& c : webValues()["ground"].GetArray()) {
        SCOPED_TRACE(c["name"].GetString());
        std::vector<Contact> contacts;
        for (const auto& p : c["contacts"].GetArray()) contacts.push_back({p[0].GetDouble(), p[1].GetDouble(), p[2].GetDouble()});
        std::vector<double> raw;
        for (const auto& h : c["raw"].GetArray()) raw.push_back(h.GetDouble());
        const double scale = c["scale"].GetDouble();
        const auto ground = modelGround(contacts, raw, scale);
        EXPECT_EQ(c["model"]["follows"].GetBool(), ground.follows);
        if (ground.follows) EXPECT_NEAR(c["model"]["offset"].GetDouble(), ground.offset, 1e-9);
        std::vector<double> heights, bare;
        for (const auto& h : c["heights"].GetArray()) {
            heights.push_back(h.GetDouble());
            bare.push_back(h.GetDouble() / 1.5 - 0.2);
        }
        const auto grounded = groundModel(heights, 1.5, ground, scale, 0.3, bare, {});
        EXPECT_NEAR(c["grounded"]["lowest"].GetDouble(), grounded.lowest, 1e-6);
        EXPECT_NEAR(c["grounded"]["offset"].GetDouble(), grounded.offset, 1e-6);
        for (std::size_t i = 0; i < grounded.ground.size(); i++) {
            EXPECT_NEAR(c["grounded"]["ground"][i].GetDouble(), grounded.ground[i], 1e-4);
        }
    }
    for (const auto& e : webValues()["elevation"].GetArray()) {
        const auto g = elevationGround(e["e"].GetDouble(), e["s"].GetDouble(), e["t"].GetBool());
        EXPECT_NEAR(e["groundAt"].GetDouble(), g.groundAt, 1e-9);
        EXPECT_NEAR(e["floor"].GetDouble(), g.floor, 1e-9);
    }
}

TEST(Landmark, PrincipalAxesOfAStretchedRotatedCovariance) {
    // 9 along (1, 1, 0)/√2, 4 along (1, -1, 0)/√2, 1 along z
    const auto axes = principalAxes({{{6.5, 2.5, 0}, {2.5, 6.5, 0}, {0, 0, 1}}});
    std::vector<double> along;
    for (const auto& a : axes) along.push_back(std::abs(a[0] + a[1]) / std::sqrt(2.0));
    EXPECT_TRUE(std::ranges::any_of(along, [](double v) { return std::abs(v - 1) < 1e-9; }));
}
